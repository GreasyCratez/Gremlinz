// Gremlinz: what goes to the synth and what comes back. The rules, in short (docs/DESIGN.md section d):
//   * Loading sends nothing. A control goes out only after it was moved here, by automation, or reported by the synth
//     ("known"). A value equal to the one we already have never goes out, so the host may write our reports back at will.
//   * Inside mode sends nothing at all, and does not even open the port until another mode was chosen once.
//   * Picking a program marks its values as unknown to the synth, unless "Programs To Synth" is on.
//   * A new preset makes every control unknown: nothing says that the synth reports its values.
//   * Notes, pedal and clock first; controls at most one message per control in 5 ms and 500 a second in all.
// Everything here runs on the audio thread except the members that say otherwise. SPDX-License-Identifier: MIT
#pragma once
#include "gm_params.h"
#include "hw_link.h"

namespace gm {

// What the plugin does for us. All calls are made from process().
struct Panel
{
    virtual ~Panel() = default;
    virtual void put(int param, float v) = 0;        // set a value, tell nobody
    virtual void report(int param) = 0;              // and later tell the host, a few per block
    virtual void redraw() = 0;                       // texts changed without a value changing
};

class Sync
{
public:
    explicit Sync(Panel& p) : link(config()), panel_(p)
    {
        for (int& c : ccTo_) c = -1;
        for (int i = 0; i < kControls; ++i) { ccTo_[kControl[i].cc] = i; known_[i].store(false); lastSent_[i] = -1e9; }
        pump_.setRate(1500, 12);                     // 500 control changes a second, four in one block at most
    }
    static hw::Config config()
    {
        hw::Config c;
        c.clientName = "Gremlinz";
        c.usbNames = {"MiniFreak", "Mini Freak"};    // what the synth calls itself on USB; never shown
        return c;
    }

    hw::Link link;

    // ---- any thread ----
    bool known(int control) const { return known_[control].load(std::memory_order_relaxed); }
    bool presetChosen() const { return chosen_.load(std::memory_order_relaxed); }

    // ---- audio thread ----
    // Values that came with a project: ours, but only the flagged ones are to be brought to the synth.
    void adoptState(const float* p, const bool* known, bool chosen)
    {
        for (int i = 0; i < kControls; ++i) { seen_[i] = whole(p, kControl[i].param); setKnown(i, known[i]); want_[i] = false; }
        chosen_.store(chosen); preset_ = whole(p, PRESET); presetDue_ = -1;
        pump_.clear(); pump_.forget();
        recall_ = true;
    }
    void adoptProgram(const float* p)
    {
        const bool send = p[LK_PROGRAMS] > 0.5f && whole(p, SOUND) != INSIDE;
        for (int i = 0; i < kControls; ++i)
        {
            const int v = whole(p, kControl[i].param);
            if (v != seen_[i]) { setKnown(i, false); want_[i] = false; }
            seen_[i] = v;
        }
        if (send) everything(p);
    }
    void silence() { hush_ = true; }                 // stop, restart: let go of every held note at the next block

    // Top of the block, with the parameters as they are now.
    void begin(const float* p, const mpc::Transport& tr, int frames, double sr)
    {
        const double ms = frames * 1000.0 / sr;
        now_ += ms; blockSec_ = ms * 0.001; tick_ = (uint32_t)now_;
        settings(p);
        if (mode_ == INSIDE) { idle(p); return; }
        link.beginBlock();
        if (link.connection() != connection_)
        {
            connection_ = link.connection();
            pump_.forget(); pump_.clear();
            for (bool& w : want_) w = false;
            recall_ = true; pedalOut_ = -1;
            release();                                // notes that were held when the cable went
        }
        if (hush_) { hush_ = false; release(); }
        clock(tr, frames, sr);
        incoming(p);
        if (recall_ && link.up()) { recall_ = false; recall(p); }
        moved(p);
    }

    // One event of the MPC track. Returns the control it moved, or -1.
    int event(const float* p, const mpc::MidiEvent& e)
    {
        const uint8_t st = e.status();
        const bool out = mode_ != INSIDE;
        if (e.isController())
        {
            if (e.data[1] == 0) { hostBank_ = e.data[2] & 3; return -1; }
            const int c = ccTo_[e.data[1] & 127];
            if (c < 0) return -1;
            const int v = e.data[2];
            if (v != whole(p, kControl[c].param)) { panel_.put(kControl[c].param, (float)v); panel_.report(kControl[c].param); }
            move(p, c, v);
            return c;
        }
        if (e.isProgramChange())
        {
            const int n = hostBank_ * 128 + (e.data[1] & 127) + 1;
            if (n != whole(p, PRESET)) { panel_.put(PRESET, (float)n); panel_.report(PRESET); }
            if (out) { choose(n); presetDue_ = now_; }
            return -1;
        }
        if (!out || !notes_) return -1;
        const uint8_t ch = (uint8_t)channel_;
        if (e.isNoteOn())
        {
            wheels(true);
            const int n = e.note() & 127;
            if (now_ - synthKey_[n] < 20.0) twice_ = now_;
            hostKey_[n] = now_;
            if (link.up() && link.send((uint8_t)(0x90 | ch), (uint8_t)n, (uint8_t)e.velocity())) held_[n] = true;
        }
        else if (e.isNoteOff())
        {
            const int n = e.note() & 127;
            if (held_[n] && link.up()) { link.send((uint8_t)(0x80 | ch), (uint8_t)n, (uint8_t)(e.data[0] >> 4 == 8 ? e.data[2] : 0)); held_[n] = false; }
        }
        else if (st == 0xA0 && link.up()) link.send((uint8_t)(0xA0 | ch), e.data[1], e.data[2]);
        else if (e.isAftertouch()) press_ = e.data[1];
        else if (e.isPitchBend()) bend_ = e.data[1] | (e.data[2] << 7);
        return -1;
    }

    // Bottom of the block: the controls.
    void end(const float* p)
    {
        if (mode_ == INSIDE || !link.up()) return;
        wheels(false);
        if (panicAt_ >= 0)                            // sixteen note-offs a block, all 128
        {
            for (int k = 0; k < 16 && panicAt_ < 128; ++k, ++panicAt_) link.send((uint8_t)(0x80 | channel_), (uint8_t)panicAt_, 0);
            if (panicAt_ >= 128) panicAt_ = -1;
        }
        if (presetDue_ >= 0 && now_ >= presetDue_) sendPreset();
        if (presetDue_ >= 0 || now_ < gapUntil_) return;
        for (int i = 0; i < kControls; ++i)
            if (want_[i] && now_ - lastSent_[i] >= 5.0) { want_[i] = false; pump_.set(i, wire(p, i)); }
        pump_.pump(blockSec_, tick_, [this](int i, int v)
        {
            link.send((uint8_t)(0xB0 | channel_), (uint8_t)kControl[i].cc, (uint8_t)v);
            lastSent_[i] = now_;
            return 3;
        });
    }

    // Keys of the LINK page.
    void sendPresetNow(const float* p) { if (mode_ == INSIDE) return; choose(whole(p, PRESET)); presetDue_ = now_; }
    void sendAll(const float* p) { if (mode_ != INSIDE) everything(p); }
    void resend() { recall_ = true; }
    void panic()
    {
        if (mode_ == INSIDE || !link.up()) return;
        pedalOut_ = 1;                                // so that release() lifts the pedal, whatever we think of it
        release();
        panicAt_ = 0;
    }
    // Unload. The audio thread has stopped.
    void goodbye() { if (mode_ != INSIDE && link.up()) release(); }

    int lamp() const                                  // choices of the Link display
    {
        if (mode_ == INSIDE) return 0;
        if (link.up()) return now_ - twice_ < 5000.0 ? 4 : 2;
        const hw::State s = link.state();
        return s == hw::State::ConnectFailed || s == hw::State::NoAlsa ? 3 : 1;
    }

private:
    static int whole(const float* p, int i) { return (int)(p[i] + (p[i] < 0 ? -0.5f : 0.5f)); }
    void setKnown(int i, bool k) { if (known_[i].load(std::memory_order_relaxed) != k) { known_[i].store(k, std::memory_order_relaxed); stale_ = true; } }
    bool allowed(const float* p, int i) const
    {
        if (i == kC_FilterFm) return p[LK_KEYS] > 0.5f;                                      // only the 49-key model has it
        if (i == kC_Macro1 || i == kC_Macro2) return p[LK_TYPES] < 0.5f;                     // then they carry the types
        return true;
    }
    // The value on the wire. With "Type By Macro" the macros carry the place of the type in the synth's own list.
    static int wire(const float* p, int i)
    {
        if (p[LK_TYPES] > 0.5f && i == kC_Macro1) { const int t = whole(p, A_TYPE); return ((t < 14 ? t : t + 1) * 127 + 11) / 23; }
        if (p[LK_TYPES] > 0.5f && i == kC_Macro2) return (whole(p, B_TYPE) * 127 + 14) / 29;
        return whole(p, kControl[i].param);
    }

    void settings(const float* p)
    {
        const int mode = whole(p, SOUND), ch = whole(p, LK_CHANNEL) - 1, route = whole(p, LK_OUTPUT);
        const bool notes = p[LK_NOTES] > 0.5f;
        if (mode == mode_ && ch == channel_ && route == route_ && notes == notes_) return;
        if (mode_ != INSIDE && link.up()) release();                                         // on the old channel and port
        if (mode_ == INSIDE) type_[0] = type_[1] = -1;
        if (mode == INSIDE) { pump_.clear(); for (bool& w : want_) w = false; presetDue_ = -1; panicAt_ = -1; }
        if (route != route_) link.setRoute((hw::Route)route);
        if (mode != mode_) panel_.redraw();                                                  // plain numbers or units
        mode_ = mode; channel_ = ch; route_ = route; notes_ = notes;
    }
    void idle(const float* p)                         // Inside: the synth no longer has what we show
    {
        for (int i = 0; i < kControls; ++i) { const int v = whole(p, kControl[i].param); if (v != seen_[i]) { seen_[i] = v; setKnown(i, false); } }
        preset_ = whole(p, PRESET);
        hush_ = false; stale_ = false;
    }
    void moved(const float* p)
    {
        for (int i = 0; i < kControls; ++i) { const int v = whole(p, kControl[i].param); if (v != seen_[i]) move(p, i, v); }
        const int n = whole(p, PRESET);
        if (n != preset_) { choose(n); presetDue_ = now_ + 120.0; }                           // turning through presets: only where it rests
        if (p[LK_TYPES] > 0.5f)
        {
            const int t[2] = {whole(p, A_TYPE), whole(p, B_TYPE)}; const int c[2] = {kC_Macro1, kC_Macro2};
            for (int o = 0; o < 2; ++o) { if (type_[o] >= 0 && t[o] != type_[o]) want_[c[o]] = true; type_[o] = t[o]; }
        }
        else type_[0] = type_[1] = -1;
        if (stale_) { stale_ = false; if (mode_ == HARDWARE) panel_.redraw(); }
    }
    void move(const float* p, int i, int v)
    {
        if (v == seen_[i] && known(i)) return;
        const bool same = v == seen_[i];
        seen_[i] = v;
        if (mode_ == INSIDE) { if (!same) setKnown(i, false); return; }
        if (!allowed(p, i)) return;
        setKnown(i, true);
        if (i == kC_Pedal)                            // never waits
        {
            if (link.up() && v != pedalOut_) { link.send((uint8_t)(0xB0 | channel_), 64, (uint8_t)v); pedalOut_ = v; }
            return;
        }
        want_[i] = true;
    }
    void everything(const float* p)                   // 39 controls: all but wheel and pedal (40 with Filter FM on the 49)
    {
        pump_.forget(); pump_.clear();
        for (int i = 0; i < kControls; ++i)
        {
            if (i == kC_Wheel || i == kC_Pedal) continue;
            if (i == kC_FilterFm && !allowed(p, i)) continue;
            seen_[i] = whole(p, kControl[i].param); setKnown(i, true); want_[i] = true; lastSent_[i] = -1e9;
        }
    }
    void choose(int n)                                // what belonged to the old preset is void
    {
        preset_ = n; chosen_.store(true);
        for (int i = 0; i < kControls; ++i) { setKnown(i, false); want_[i] = false; }
        pump_.clear(); pump_.forget();
    }
    void sendPreset()
    {
        presetDue_ = -1;
        const int n = preset_ - 1;
        link.send((uint8_t)(0xB0 | channel_), 0, (uint8_t)(n >> 7));
        link.send((uint8_t)(0xC0 | channel_), (uint8_t)(n & 127));
        gapUntil_ = now_ + 100.0; presetSent_ = now_;
    }
    void recall(const float* p)
    {
        if (p[LK_RECALL] < 0.5f) { for (int i = 0; i < kControls; ++i) setKnown(i, false); return; }
        if (chosen_.load(std::memory_order_relaxed)) sendPreset();
        pump_.forget(); pump_.clear();
        for (int i = 0; i < kControls; ++i) if (known(i) && i != kC_Pedal) { want_[i] = true; lastSent_[i] = -1e9; }
    }
    void release()
    {
        if (!link.up()) return;
        for (int n = 0; n < 128; ++n) if (held_[n]) { link.send((uint8_t)(0x80 | channel_), (uint8_t)n, 0); held_[n] = false; }
        if (pedalOut_ > 0) { link.send((uint8_t)(0xB0 | channel_), 64, 0); pedalOut_ = 0; }
    }
    void wheels(bool now)                             // bend and pressure: the newest value, 200 a second, always before a note
    {
        if (!link.up() || !notes_) return;
        if (bend_ != bendOut_ && (now || now_ - bendAt_ >= 5.0))
        { link.send((uint8_t)(0xE0 | channel_), (uint8_t)(bend_ & 127), (uint8_t)(bend_ >> 7)); bendOut_ = bend_; bendAt_ = now_; }
        if (press_ != pressOut_ && (now || now_ - pressAt_ >= 5.0))
        { link.send((uint8_t)(0xD0 | channel_), (uint8_t)press_); pressOut_ = press_; pressAt_ = now_; }
    }

    void incoming(const float* p)
    {
        const bool follow = p[LK_FOLLOW] > 0.5f;
        hw::Msg m;
        for (int guard = 0; guard < 1024 && link.poll(m); ++guard)
        {
            if (m.d[0] >= 0xF0 || (m.d[0] & 15) != channel_) continue;
            const uint8_t st = m.d[0] & 0xF0;
            if (st == 0x90 && m.d[2] > 0)
            {
                const int n = m.d[1] & 127;
                if (now_ - hostKey_[n] < 20.0) twice_ = now_;                                 // its own keys play this track: every note sounds twice
                synthKey_[n] = now_;
            }
            else if (st == 0xB0 && m.d[1] == 0) synthBank_ = m.d[2] & 3;
            else if (st == 0xC0 && follow)
            {
                const int n = synthBank_ * 128 + (m.d[1] & 127) + 1;
                if (n == preset_ && now_ - presetSent_ < 150.0) continue;                     // our own, coming back
                choose(n); presetDue_ = -1;
                if (n != whole(p, PRESET)) { panel_.put(PRESET, (float)n); panel_.report(PRESET); }
            }
            else if (st == 0xB0 && follow)
            {
                const int i = ccTo_[m.d[1] & 127], v = m.d[2] & 127;
                if (i < 0 || want_[i]) continue;                                              // still moving here: this hand wins
                if ((i == kC_Macro1 || i == kC_Macro2) && p[LK_TYPES] > 0.5f) continue;
                if (i == kC_Pedal) pedalOut_ = v;
                else if (!pump_.incoming(i, v, tick_, 150)) { if (v == seen_[i]) setKnown(i, true); continue; }
                setKnown(i, true);
                if (v != seen_[i]) { seen_[i] = v; panel_.put(kControl[i].param, (float)v); panel_.report(kControl[i].param); }
            }
        }
    }

    void clock(const mpc::Transport& tr, int frames, double sr)
    {
        const int how = clockMode_;
        const bool play = tr.playing;
        if (how == 0) { rolling_ = play; phase_ = 0; return; }
        const bool pos = tr.ppqValid && play;
        if (play && !rolling_)
        {
            const double at = pos ? tr.ppqPos : 0;
            if (at < 0.02) one(0xFA);
            else
            {
                const int six = std::min(16383, (int)(at * 4.0 + 0.5));
                link.send((uint8_t)0xF2, (uint8_t)(six & 127), (uint8_t)(six >> 7));
                one(0xFB);
            }
            phase_ = 0;
        }
        else if (!play && rolling_) one(0xFC);
        rolling_ = play;
        if (!play && how != 2) return;
        phase_ += frames / sr * (tr.tempoValid ? tr.bpm : 120.0) / 60.0 * 24.0;
        for (int guard = 0; phase_ >= 1.0 && guard < 8; ++guard) { phase_ -= 1.0; one(0xF8); }
    }
    void one(uint8_t b) { link.send(&b, 1); }

public:
    void setClock(int how) { clockMode_ = how; }
private:
    Panel& panel_;
    hw::ParamPump<kControls> pump_;
    std::atomic<bool> known_[kControls], chosen_{false};
    int ccTo_[128], seen_[kControls] = {}, type_[2] = {-1, -1}, preset_ = 1;
    bool want_[kControls] = {}, held_[128] = {}, notes_ = true, recall_ = false, hush_ = false, stale_ = false, rolling_ = false;
    double lastSent_[kControls], now_ = 0, blockSec_ = 0, presetDue_ = -1, presetSent_ = -1e9, gapUntil_ = -1, twice_ = -1e9, bendAt_ = -1e9, pressAt_ = -1e9, phase_ = 0;
    double hostKey_[128] = {}, synthKey_[128] = {};
    int mode_ = INSIDE, channel_ = 0, route_ = 0, hostBank_ = 0, synthBank_ = 0, bend_ = 8192, bendOut_ = 8192, press_ = 0, pressOut_ = 0, pedalOut_ = -1, panicAt_ = -1, clockMode_ = 0;
    uint32_t connection_ = 0, tick_ = 0;
};

} // namespace gm
