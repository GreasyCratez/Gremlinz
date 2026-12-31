// Gremlinz: a six-voice synthesizer that can also play and control the hardware synth it is modelled on.
//
// SOUND picks one of three ways to use the same panel:
//   Inside    our own engine (gm_engine.h); nothing is ever sent
//   Hardware  our engine is silent; notes and controls go to the synth over USB, a 5-pin port or a MIDI track (gm_sync.h)
//   Both      one touch plays and moves both
//
// Signal: Osc A + Osc B > two-pole filter > loudness, per voice > volume > soft limit > Inside Delay (lines us up with the synth).
// Files: gm_params.h the list, gm_curves.h every knob curve, gm_waves.h / gm_osc.h / gm_engine.h the sound, gm_sync.h the
// rules of the link, hw_link.h the port itself (family code, never edited here), gm_programs.h the programs.
//
// Parameter 0 is Volume: the MPC nudges it on every load, and it never sends anything.
// SPDX-License-Identifier: MIT
#include "gc_preset_report.h"
#include "gm_engine.h"
#include "gm_params.h"
#include "gm_programs.h"
#include "gm_sync.h"
#include <chrono>

using namespace mpc;
using namespace gm;

class Gremlinz : public Plugin, private Panel
{
public:
    Gremlinz() : Plugin(describe()), sync_(*this)
    {
        declareParams(*this);
        for (int i = 0; i < COUNT; ++i) { plain_[i].store(param(i).def, std::memory_order_relaxed); p_[i] = param(i).def; }
        (void)rom();                                                  // the waves: 1.6 MB, built once for all instances
        delay_.assign(2u * kDelay, 0.0f);
        std::vector<float> init(kProgramParams);
        for (int i = 0; i < kProgramParams; ++i) init[(size_t)i] = param(i).def;
        for (const Prog& pr : programs())
        {
            std::vector<float> v = init;
            for (const Setting& s : pr.set) v[(size_t)s.param] = s.v;
            addProgram(pr.name, v);
        }
    }
    ~Gremlinz() override { sync_.goodbye(); sync_.link.stop(); }

    // Both may come from the host's thread, reset() also when nothing but the block size changed: flags only.
    void prepare(double sr, int) override { engine_.prepare(sr); rate_.store((float)sr); }
    void reset() override
    {
        // A program holds SOUND, wheel and pedal too (the list's order is fixed), but a pick must not change them.
        if (bulkSeen_.load(std::memory_order_acquire) && !loaded_.load(std::memory_order_acquire))
        {
            const Program& pr = programs_[(size_t)currentProgram_];
            for (int k = 0; k < 3; ++k)                              // unless someone has written it again since the pick
                if (get(kKept[k]) == pr.plainValues[(size_t)kKept[k]]) set(kKept[k], kept_[k].load(std::memory_order_relaxed));
        }
        reset_.store(true, std::memory_order_release);
    }

    // Any thread. A whole program or project arrives as writes to 0, 1, 2, 3 ... in order: from the third on the audio thread
    // keeps the old values until reset() says that all have arrived, so a half-written program never reaches the synth.
    void parameterChanged(int i, float v) override
    {
        if (i < 0 || i >= COUNT) return;
        const int run = i == 0 ? 1 : (i == run_.load(std::memory_order_relaxed) ? i + 1 : 0);
        run_.store(run, std::memory_order_relaxed);
        if (run >= 3)
        {
            bulkTick_.fetch_add(1, std::memory_order_relaxed);
            bulk_.store(true, std::memory_order_relaxed); bulkSeen_.store(true, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_seq_cst);
        }
        plain_[i].store(v, std::memory_order_relaxed);
        if (i < D_LEVEL || i >= W_POINT) version_.fetch_add(1, std::memory_order_release);      // the display on page 1 changes no sound: nothing to read again
    }

    void saveExtraState(std::vector<uint8_t>& out) override           // which controls the synth has, and whether a preset was chosen
    {
        out.push_back('G'); out.push_back(1); out.push_back(sync_.presetChosen() ? 1 : 0); out.push_back((uint8_t)kControls);
        for (int i = 0; i < kControls; ++i) out.push_back(sync_.known(i) ? 1 : 0);
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        const bool ok = n >= 4 && d[0] == 'G' && d[1] == 1;
        loadChosen_.store(ok && d[2] == 1, std::memory_order_relaxed);
        for (int i = 0; i < kControls; ++i) loadKnown_[i].store(ok && i < (int)d[3] && 4 + (size_t)i < n && d[4 + i] == 1, std::memory_order_relaxed);
        loaded_.store(true, std::memory_order_release);
    }

    void process(ProcessContext& ctx) override
    {
        const auto t0 = std::chrono::steady_clock::now();
        const int N = ctx.numFrames;
        ms_ += N * 1000.0 / ctx.sampleRate;
        catchUp(N * 1000.0 / ctx.sampleRate);
        keys(); windows();
        sync_.setClock((int)p_[LK_CLOCK]);
        sync_.begin(p_, ctx.transport, N, ctx.sampleRate);
        if (dirty_) { dirty_ = false; engine_.patch.load(p_); }
        engine_.playing = ctx.transport.playing && ctx.transport.ppqValid;
        engine_.bpm = ctx.transport.tempoValid && ctx.transport.bpm > 1 ? clamp(ctx.transport.bpm, 20.0, 400.0) : 120.0;
        engine_.ppq = ctx.transport.ppqPos;
        engine_.beginBlock();

        const bool inside = p_[SOUND] != HARDWARE;
        const float sr = (float)ctx.sampleRate, a = 1.0f - std::exp(-1.0f / (0.004f * sr));
        const float v = p_[VOLUME] * 0.01f, goal = inside ? v * v * 0.69f : 0.0f;
        const int back = std::min((int)(p_[ALIGN] * 0.001f * sr + 0.5f), kDelay - 1);
        float *L = ctx.outputs[0], *R = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        int ev = 0, at = 0;
        while (at < N)
        {
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= at) midi(ctx.midi[ev++]);
            int n = std::min(N - at, TICK);
            if (ev < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[ev].sampleOffset - at));
            float l[TICK], r[TICK];
            if (gain_ > 1e-5f || goal > 0) engine_.render(l, r, n);
            else { if (!asleep_) { asleep_ = true; engine_.requestKill(); } for (int i = 0; i < n; ++i) l[i] = r[i] = 0; }
            if (goal > 0) asleep_ = false;
            for (int i = 0; i < n; ++i)
            {
                gain_ += a * (goal - gain_);
                float x = limit(l[i] * gain_), y = limit(r[i] * gain_);
                delay_[2 * (size_t)write_] = x; delay_[2 * (size_t)write_ + 1] = y;
                backNow_ += clamp((float)back - backNow_, -0.02f, 0.02f);                      // a slow slide: no click, a little pitch bend
                if (backNow_ > 0.0f)
                {
                    const int w = (int)backNow_; const float f = backNow_ - (float)w;
                    const size_t q = 2 * (size_t)((write_ + kDelay - w) % kDelay), z = 2 * (size_t)((write_ + 2 * kDelay - w - 1) % kDelay);
                    x = delay_[q] + f * (delay_[z] - delay_[q]); y = delay_[q + 1] + f * (delay_[z + 1] - delay_[q + 1]);
                }
                if (++write_ >= kDelay) write_ = 0;
                L[at + i] = R ? x : 0.5f * (x + y);
                look(0.5f * (x + y));
                if (R) R[at + i] = y;
            }
            at += n;
        }
        while (ev < ctx.numMidiEvents) midi(ctx.midi[ev++]);
        sync_.end(p_);
        for (int k = 0; k < 3; ++k) kept_[k].store(p_[kKept[k]], std::memory_order_relaxed);
        busy_ += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        span_ += N / ctx.sampleRate;
        show();
        scope();
        tell();
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        char b[48];
        const int n = (int)std::lround(v), c = i < kProgramParams ? controlOf(i) : -1, sound = (int)plain_[SOUND].load(std::memory_order_relaxed);
        const char* what = i >= A_WAVE && i <= A_SHAPE ? meaning(engine(0), i - A_WAVE, label(0)) : i >= B_WAVE && i <= B_SHAPE ? meaning(engine(1), i - B_WAVE, label(1)) : nullptr;
        if (c >= 0 && sound == HARDWARE)                              // the plain number the synth gets
        {
            if (!sync_.known(c)) std::snprintf(b, sizeof b, what ? "%s --" : "%s--", what ? what : "");
            else std::snprintf(b, sizeof b, what ? "%s %d" : "%s%d", what ? what : "", n);
            out = b; return true;
        }
        const float u = v / 127.0f;
        auto pct = [&](float x) { std::snprintf(b, sizeof b, "%d%%", (int)std::lround(x * 100)); };
        auto bip = [&](float x) { const int q = (int)std::lround(x * 100); std::snprintf(b, sizeof b, q > 0 ? "+%d%%" : "%d%%", q); };
        auto sec = [&](float s) { if (s < 0.01f) std::snprintf(b, sizeof b, "%.1f ms", (double)(s * 1000)); else if (s < 1) std::snprintf(b, sizeof b, "%d ms", (int)std::lround(s * 1000)); else std::snprintf(b, sizeof b, "%.1f s", (double)s); };
        if (what) { std::snprintf(b, sizeof b, "%s %d%%", what, (int)std::lround(u * 100)); out = b; return true; }
        if (i >= CELL && i < FX1) { cellText(b, sizeof b, (i - CELL) % kColumns, n); out = b; return true; }
        if (i == W_AMOUNT) { cellText(b, sizeof b, (int)plain_[W_POINT].load(std::memory_order_relaxed) % kColumns, n); out = b; return true; }
        if (i == W_POINT)                                             // "LFO 1 > Cutoff"
        {
            static const char* from[kSources] = {"Cycle", "Env", "LFO 1", "LFO 2", "Press", "Wheel", "Key"};
            static const char* to[4] = {"Pitch", "Wave A", "Timbre A", "Cutoff"};
            const int at = clamp(n, 0, kSources * kColumns - 1), c2 = at % kColumns;
            const int goal = c2 < 4 ? 0 : clamp((int)plain_[SLOT_TO + c2 - 4].load(std::memory_order_relaxed), 0, kDests - 1);
            if (c2 >= 4 && goal == D_NONE) std::snprintf(b, sizeof b, "%s > Slot %d (None)", from[at / kColumns], c2 - 3);
            else std::snprintf(b, sizeof b, "%s > %s", from[at / kColumns], c2 < 4 ? to[c2] : dests()[(size_t)goal].c_str());
            out = b; return true;
        }
        if (i >= W_CELL && i < W_SLOT) { cellText(b, sizeof b, i - W_CELL, n); out = b; return true; }
        if ((i >= M1_AMT && i < MACRO2) || (i >= M2_AMT && i < SLOT_TO)) { bip(v * 0.01f); out = b; return true; }
        switch (i)
        {
        case VOLUME: case V_LOUD: case V_TIME: case SPREAD: case D_LOAD: pct(v * 0.01f); break;
        case W_AMP: bip(v * 0.01f); break;
        case A_TYPE: case B_TYPE:                                     // a type that is not built yet says which one plays for it
        {
            const std::string& nm = (i == A_TYPE ? typesA() : typesB())[(size_t)clamp(n, 0, (i == A_TYPE ? kTypesA : kTypesB) - 1)];
            const char* e = engineName((i == A_TYPE ? kEngineA : kEngineB)[clamp(n, 0, (i == A_TYPE ? kTypesA : kTypesB) - 1)]);
            if (sound == HARDWARE || nm == e) return false;
            std::snprintf(b, sizeof b, "%s (%s)", nm.c_str(), e); break;
        }
        case A_TUNE: case B_TUNE: std::snprintf(b, sizeof b, "%+d st", tuneSemis(n)); break;
        case A_FINE: case B_FINE: std::snprintf(b, sizeof b, "%+d ct", n); break;
        case VIB_DEPTH: std::snprintf(b, sizeof b, "%d ct", n); break;
        case VIB_RATE: std::snprintf(b, sizeof b, "%.1f Hz", (double)v); break;
        case UNI_SPREAD: std::snprintf(b, sizeof b, v < 1 ? "%.1f ct" : "%.2f st", v < 1 ? (double)(v * 100) : (double)v); break;
        case BEND: std::snprintf(b, sizeof b, "%d st", n); break;
        case CUTOFF: { const float hz = cutoffHz(v); std::snprintf(b, sizeof b, hz < 1000 ? "%.0f Hz" : "%.1f kHz", (double)(hz < 1000 ? hz : hz / 1000)); break; }
        case F_ENV: case F_FM: bip(bipolar(v)); break;
        case ATTACK: sec(attackSec(u)); break;
        case DECAY: case RELEASE: sec(fallSec(u)); break;
        case RISE: case FALL: case HOLD:
            if (plain_[C_SYNC].load(std::memory_order_relaxed) > 0.5f && !(i == HOLD && plain_[C_MODE].load(std::memory_order_relaxed) < 0.5f))
                std::snprintf(b, sizeof b, "%s", i == HOLD && n == 0 ? "Off" : division(1, 1 - u).name);
            else if (i == HOLD && plain_[C_MODE].load(std::memory_order_relaxed) < 0.5f) pct(u);      // Env mode: the level it stays at
            else if (i == HOLD && n == 0) std::snprintf(b, sizeof b, "Off");
            else sec(i == RISE ? attackSec(u) : fallSec(u));
            break;
        case L1_RATE: case L2_RATE:
        {
            const int sy = (int)plain_[i + 1].load(std::memory_order_relaxed);
            if (sy > 0) std::snprintf(b, sizeof b, "%s", division(sy, u).name);
            else { const float hz = lfoHz(u); std::snprintf(b, sizeof b, hz < 1 ? "%.3f Hz" : "%.1f Hz", (double)hz); }
            break;
        }
        case GLIDE: if (n == 0) std::snprintf(b, sizeof b, "Off"); else if ((int)plain_[GLIDE_MODE].load(std::memory_order_relaxed) % 3 == 2) std::snprintf(b, sizeof b, "%s", division(1, u).name); else sec(glideSec(u)); break;
        case PEDAL: std::snprintf(b, sizeof b, n >= 64 ? "On" : "Off"); break;
        case ALIGN: std::snprintf(b, sizeof b, "%.1f ms", (double)v); break;
        default: if (c >= 0) { pct(u); break; } return false;
        }
        out = b;
        return true;
    }

    Sync& syncForTests() { return sync_; }
    Engine& engineForTests() { return engine_; }

private:
    static PluginInfo describe()
    {
        PluginInfo i;
        i.name = "Gremlinz"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('G', 'm', 'l', 'z');
        i.version = 3010; i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;   // 3010 = 0.3.1
        return i;
    }
    static constexpr int kListOpen = 15, kDelay = 192 * 31, kKept[3] = {SOUND, WHEEL, PEDAL};

    int engine(int o) const { const int t = (int)plain_[o ? B_TYPE : A_TYPE].load(std::memory_order_relaxed); return o ? kEngineB[clamp(t, 0, kTypesB - 1)] : kEngineA[clamp(t, 0, kTypesA - 1)]; }
    // In Hardware the name of the knob is only certain when the type is one we have built; otherwise the plain number stands alone.
    bool label(int o) const
    {
        if ((int)plain_[SOUND].load(std::memory_order_relaxed) != HARDWARE) return true;
        const int t = (int)plain_[o ? B_TYPE : A_TYPE].load(std::memory_order_relaxed);
        return (o ? typesB()[(size_t)clamp(t, 0, kTypesB - 1)] : typesA()[(size_t)clamp(t, 0, kTypesA - 1)]) == engineName(engine(o));
    }
    static const char* meaning(int e, int knob, bool on)
    {
        static const char* n[kEngines][3] = {{"Form", "Width", "Sub"}, {"Form", "Detune", "Copies"}, {"Mix", "Edge", "Chorus"},
                                             {"Detune", "Pw/Sync", "Edge"}, {"Form", "Fold", "Bias"}, {"Ratio", "Depth", "Feedbk"}};
        return on ? n[e][knob] : nullptr;
    }
    static void cellText(char* b, size_t z, int column, int n)
    {
        if (column == 0) { const float s = pitchAmount(n * 0.01f); std::snprintf(b, z, std::fabs(s) < 10 ? "%+.2f st" : "%+.1f st", (double)s); if (n == 0) std::snprintf(b, z, "0"); }
        else std::snprintf(b, z, n > 0 ? "+%d%%" : "%d%%", n);
    }
    static float limit(float x)                                       // straight to 0.7, never past 1
    {
        const float e = std::fabs(x) - 0.7f;
        if (e <= 0) return x;
        return std::copysign(0.7f + 0.3f * e / (e + 0.3f), x);
    }

    // ---- values from the host
    void catchUp(double ms)
    {
        if (reset_.exchange(false, std::memory_order_acq_rel))
        {
            bulk_.store(false); run_.store(0);
            const bool project = loaded_.exchange(false, std::memory_order_acq_rel), pick = bulkSeen_.exchange(false, std::memory_order_acq_rel);
            if (pick && !project) engine_.allOff(); else engine_.requestKill();                       // a pick lets the old notes ring out
            sync_.silence();
            copy();
            for (int i : {PRESET_SEND, LK_SENDALL, LK_RESEND, LK_PANIC, DICE, IMP_LOAD, W_ZERO, OPEN_LIST}) if (p_[i] > 0.5f) put(i, 0);   // a stored "pressed" is no press
            if (project)
            {
                bool k[kControls];
                for (int i = 0; i < kControls; ++i) k[i] = loadKnown_[i].load(std::memory_order_relaxed);
                sync_.adoptState(p_, k, loadChosen_.load(std::memory_order_relaxed));
                quiet_ = ms_ + 2000; for (bool& w : told_) w = false;
                started_ = true;
            }
            else if (pick && started_) sync_.adoptProgram(p_);
            window_ = step_ = slot_ = spot_ = -1;
        }
        else if (bulk_.load(std::memory_order_acquire))               // still arriving; or only the host writing a report back
        {
            const uint32_t t = bulkTick_.load(std::memory_order_relaxed);
            if (t != bulkLast_) { bulkLast_ = t; bulkWait_ = 0; }
            else if ((bulkWait_ += ms) > 60) { bulk_.store(false); bulkSeen_.store(false); }
        }
        else if (version_.load(std::memory_order_acquire) != copied_) copy();
        if (!started_) { started_ = true; copy(); const bool none[kControls] = {}; sync_.adoptState(p_, none, false); }
    }
    void copy()
    {
        copied_ = version_.load(std::memory_order_acquire);
        float next[COUNT];
        for (int i = 0; i < COUNT; ++i) next[i] = plain_[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (bulk_.load(std::memory_order_relaxed)) { --copied_; return; }                       // a program began to arrive while we read
        std::memcpy(p_, next, sizeof p_);
        dirty_ = true;
    }
    // ---- Panel (audio thread)
    void put(int i, float v) override { set(i, v); p_[i] = get(i); dirty_ = true; }
    void report(int i) override { told_[i] = true; pending_ = true; }
    void redraw() override { redraw_ = true; }
    void tell()                                                       // the host hears about what we changed, a few a block, never while it loads
    {
        if (ms_ < quiet_) return;
        if (pending_)
        {
            int n = 0;
            for (int k = 0; k < COUNT && n < 8; ++k) { const int i = tellAt_; tellAt_ = (tellAt_ + 1) % COUNT; if (told_[i]) { told_[i] = false; ++n; notifyHostParameterChanged(i); } }
            pending_ = n >= 8;
            if (!pending_) for (bool w : told_) if (w) { pending_ = true; break; }
        }
        if (redraw_ && !pending_ && ms_ - drawn_ > 150) { redraw_ = false; drawn_ = ms_; requestDisplayUpdate(); }
    }
    void keys()
    {
        auto hit = [this](int i) { if (p_[i] < 0.5f) return false; put(i, 0); report(i); return true; };
        if (hit(PRESET_SEND)) sync_.sendPresetNow(p_);
        if (hit(LK_SENDALL)) sync_.sendAll(p_);
        if (hit(LK_RESEND)) sync_.resend();
        if (hit(LK_PANIC)) { sync_.panic(); if (p_[PEDAL] != 0) { put(PEDAL, 0); report(PEDAL); } engine_.allOff(); }
        const int look = (int)p_[A_TYPE] * 1000 + (int)p_[B_TYPE] * 10 + (int)p_[L1_SYNC] + (int)p_[L2_SYNC] * 100000 + (int)p_[C_SYNC] * 1000000 + (int)p_[C_MODE] * 2000000 + ((int)p_[GLIDE_MODE] % 3) * 10000000;
        if (look != look_) { if (look_ != -1) redraw_ = true; look_ = look; }                   // these change what other knobs say
    }
    // The edit windows of MATRIX and STEPS: the same few knobs show whichever row, slot or step is chosen.
    void windows()
    {
        // The grid: a chosen crosspoint brings its row to the row knobs, and a row knob or another row moves the crosspoint.
        int src = clamp((int)p_[W_SRC], 0, kSources - 1), pt = clamp((int)p_[W_POINT], 0, kSources * kColumns - 1);
        if (window_ >= 0 && pt != spot_ && src != pt / kColumns) { src = pt / kColumns; put(W_SRC, (float)src); report(W_SRC); }
        else if (src != pt / kColumns) pt = src * kColumns + pt % kColumns;
        if (src == window_) for (int c = 0; c < kColumns; ++c) if (p_[W_CELL + c] != shown_[c]) pt = src * kColumns + c;
        if (pt != (int)p_[W_POINT]) { put(W_POINT, (float)pt); report(W_POINT); }
        if (p_[W_ZERO] > 0.5f) { put(W_ZERO, 0); report(W_ZERO); if (p_[CELL + pt] != 0) { put(CELL + pt, 0); report(CELL + pt); } }
        for (int c = 0; c < kColumns; ++c) mirror(W_CELL + c, CELL + src * kColumns + c, shown_[c], src != window_);
        window_ = src;
        const bool newPoint = pt != spot_;
        mirror(W_AMOUNT, CELL + pt, shown_[16], newPoint);
        if (newPoint)                                                 // the same number reads differently in the pitch column
        {
            report(W_AMOUNT);
            if (spot_ >= 0 && (pt % kColumns == 0) != (spot_ % kColumns == 0) && p_[W_AMOUNT] != 0) redraw_ = true;
            spot_ = pt;
        }
        // A tap on the name of a slot writes 1..9 to Open List: choose that slot and show the list of goals. Any new goal closes it.
        const int asked = (int)p_[OPEN_LIST];
        if (asked >= 1 && asked <= kSlots)
        {
            if ((int)p_[W_SLOT] != asked) { put(W_SLOT, (float)asked); report(W_SLOT); }
            put(OPEN_LIST, kListOpen); report(OPEN_LIST);
            goal_ = p_[SLOT_TO + asked - 1];
        }
        const int sl = clamp((int)p_[W_SLOT] - 1, 0, kSlots - 1);
        mirror(W_DEST, SLOT_TO + sl, shown_[13], sl != slot_); slot_ = sl;
        if ((int)p_[OPEN_LIST] == kListOpen && p_[SLOT_TO + sl] != goal_)
        {
            put(OPEN_LIST, 0); report(OPEN_LIST);
        }
        const int st = clamp((int)p_[W_STEP] - 1, 0, 15) + 16 * ((int)p_[W_LFO] & 1), base = st >= 16 ? S2_AMP : S1_AMP;
        mirror(W_AMP, base + (st & 15), shown_[14], st != step_); mirror(W_SLOPE, base + 16 + (st & 15), shown_[15], st != step_); step_ = st;
    }
    void mirror(int window, int target, float& shown, bool moved)
    {
        if (!moved && p_[window] != shown) { shown = p_[window]; if (p_[target] != shown) { put(target, shown); report(target); } }
        else if (p_[target] != p_[window]) { put(window, p_[target]); report(window); shown = p_[window]; }
        else shown = p_[window];
    }
    void show()
    {
        if (ms_ - showed_ < 1000) return;
        showed_ = ms_;
        const float load = (float)clamp((int)std::lround(100.0 * busy_ / std::max(span_, 1e-9)), 0, 100), lamp = (float)sync_.lamp();
        busy_ = span_ = 0;
        if (load != p_[D_LOAD]) { put(D_LOAD, load); report(D_LOAD); }
        if (lamp != p_[D_LINK]) { put(D_LINK, lamp); report(D_LINK); }
    }

    // ---- the display on page 1: a level meter (D_LEVEL) and 24 points of the wave (D_M ...)
    static constexpr int kPoints = 24;
    void look(float x)                                                // waits for a rising zero crossing, then keeps 24 points
    {
        peak_ = std::max(peak_, std::fabs(x));
        if (point_ < 0) { if (before_ < 0 && x >= 0) { point_ = 0; skip_ = 0; } before_ = x; }
        if (point_ < 0 || point_ >= kPoints) return;
        if (skip_-- == 0) { skip_ = (int)(rate_.load(std::memory_order_relaxed) * 0.0005f); wave_[point_++] = x; }
    }
    void scope()                                                       // at most six reports, 15 times a second
    {
        if (ms_ < quiet_ || ms_ - drew_ < 66) return;
        drew_ = ms_;
        glow_ = std::max(peak_, glow_ * 0.82f);
        int left = 6;
        const auto move = [&](int i, float v) { if (v != p_[i] && left > 0) { --left; set(i, v); p_[i] = v; report(i); } };
        move(D_LEVEL, (float)clamp((int)std::lround(15.0f * std::sqrt(std::min(glow_ * 1.6f, 1.0f))), 0, 15));
        const bool rest = glow_ < 0.004f;
        for (int k = 0; k < kPoints; ++k)                              // where the last round stopped
        {
            const int c = (next_ + k) % kPoints;
            const float y = rest || point_ < kPoints ? 0.0f : clamp(wave_[c] / std::max(glow_, 0.02f), -1.0f, 1.0f);
            if (!rest && point_ < kPoints) break;
            const int before = left;
            move(D_M + c, (float)(8 + (int)std::lround(8.0f * y)));
            if (before == 0) { next_ = c; break; }
            if (k == kPoints - 1) { next_ = 0; point_ = -1; before_ = 1; }        // the whole wave is out: listen again
        }
        peak_ = 0;
    }

    void midi(const MidiEvent& e)
    {
        if (e.isNoteOn() && p_[SOUND] == HARDWARE) peak_ = std::max(peak_, (float)e.velocity() / 254.0f);    // no sound of ours: the meter still moves
        const int moved = sync_.event(p_, e);
        if (moved >= 0) { if (dirty_) { dirty_ = false; engine_.patch.load(p_); engine_.beginBlock(); } return; }
        if (e.isNoteOn()) engine_.noteOn(e.note(), e.velocity());
        else if (e.isNoteOff()) engine_.noteOff(e.note());
        else if (e.isPitchBend()) engine_.bend((float)e.pitchBend() / 8192.0f);
        else if (e.isAftertouch()) engine_.pressure((float)e.data[1] / 127.0f);
        else if (e.status() == 0xA0) engine_.polyPressure(e.data[1], (float)e.data[2] / 127.0f);
        else if (e.isAllNotesOff()) { engine_.allOff(); sync_.silence(); }
    }

    Sync sync_;
    Engine engine_;
    std::vector<float> delay_;
    float p_[COUNT] = {}, shown_[17] = {}, goal_ = 0, gain_ = 0, backNow_ = 0;
    std::atomic<float> plain_[COUNT], kept_[3] = {{0.0f}, {0.0f}, {0.0f}}, rate_{44100.0f};
    std::atomic<uint32_t> version_{1}, bulkTick_{0};
    std::atomic<int> run_{0};
    std::atomic<bool> reset_{false}, bulk_{false}, bulkSeen_{false}, loaded_{false}, loadChosen_{false}, loadKnown_[kControls] = {};
    uint32_t copied_ = 0, bulkLast_ = 0;
    float wave_[kPoints] = {}, peak_ = 0, glow_ = 0, before_ = 1;
    int point_ = -1, skip_ = 0, next_ = 0;
    double drew_ = 0;
    double ms_ = 0, quiet_ = 2000, drawn_ = 0, showed_ = 0, bulkWait_ = 0, busy_ = 0, span_ = 0;
    bool started_ = false, dirty_ = true, told_[COUNT] = {}, pending_ = false, redraw_ = false, asleep_ = false;
    int tellAt_ = 0, window_ = -1, slot_ = -1, step_ = -1, spot_ = -1, write_ = 0, look_ = -1;
};

GC_PLUGIN_ENTRY(Gremlinz)
