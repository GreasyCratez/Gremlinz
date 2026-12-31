// Gremlinz engine: six voices of  Osc A + Osc B > two-pole filter > loudness, with two envelopes, two LFOs, a 7 x 13 matrix
// and two macros. Levels and gains are ramped per sample, everything else is worked out once in 16 samples (a "tick").
// No allocation, locks, files or host calls in here. Not built yet (see README): the effects, the arp, the other oscillator types.
// SPDX-License-Identifier: MIT
#pragma once
#include "gm_osc.h"
#include <atomic>

namespace gm {

constexpr int kVoices = 6;

struct Adsr
{
    enum { IDLE, UP, DOWN, OFF, DUMP };
    int st = IDLE;
    float v = 0;
    void on(bool reset) { st = (reset && v > 0.001f) ? DUMP : UP; }
    void off() { if (st != IDLE) st = OFF; }
    // a, d, r: share of the way in one tick
    float step(float a, float d, float s, float r, bool snapD, bool snapR)
    {
        switch (st)
        {
        case DUMP: v -= 0.34f; if (v <= 0.0f) { v = 0; st = UP; } break;                             // "Reset": down in a millisecond, no click
        case UP: v += a * (1.3f - v); if (v >= 1.0f) { v = 1; st = DOWN; } break;
        case DOWN: v += std::min(1.0f, d * (snapD ? 0.6f + 2.4f * std::fabs(v - s) : 1.0f)) * (s - v); break;
        case OFF: v -= std::min(1.0f, r * (snapR ? 0.6f + 2.4f * v : 1.0f)) * v; if (v < 1e-4f) { v = 0; st = IDLE; } break;
        default: v = 0; break;
        }
        return v;
    }
};

struct Cycle                                                                                         // the cycling envelope, 0..1
{
    enum { IDLE, RISE, HOLD, FALL, STAY, LAST };
    int st = IDLE;
    float p = 0, from = 0, v = 0;
    void on() { from = v; p = 0; st = RISE; }
    void loopOn(int order) { from = v; p = 0; st = order == 2 ? HOLD : RISE; }
    void step(int mode, int order, float ri, float hi, float fi, float kr, float kf, float level, bool down)
    {
        if (st == IDLE) { v = 0; return; }
        if (mode == 0)                                                                               // Env: rise, fall to the Hold level, stay, fall to 0
        {
            if (!down && st != LAST) { st = LAST; p = 0; from = v; }
            switch (st)
            {
            case RISE: case HOLD: p += ri; v = p >= 1 ? 1.0f : from + (1 - from) * bend(p, kr); if (p >= 1) { st = FALL; p = 0; } break;
            case FALL: p += fi; v = p >= 1 ? level : level + (1 - level) * (1 - bend(p, kf)); if (p >= 1) st = STAY; break;
            case LAST: p += fi; v = p >= 1 ? 0.0f : from * (1 - bend(p, kf)); if (p >= 1) st = IDLE; break;
            default: v += 0.2f * (level - v); break;
            }
            return;
        }
        if (st == STAY || st == LAST) { st = FALL; }
        static const uint8_t next[3][4] = {{0, HOLD, FALL, RISE}, {0, FALL, RISE, HOLD}, {0, FALL, RISE, HOLD}};
        const float inc = st == RISE ? ri : st == HOLD ? hi : fi;
        p += inc;
        for (int guard = 0; p >= 1.0f && guard < 4; ++guard)
        {
            const float used = st == RISE ? ri : st == HOLD ? hi : fi;
            st = next[order][st]; from = 0;
            const float now = st == RISE ? ri : st == HOLD ? hi : fi;
            p = std::min((p - 1.0f) * now / used, 4.0f);
        }
        p = std::min(p, 1.0f);
        const float held = order == 0 ? 1.0f : 0.0f;
        v = st == RISE ? from + (1 - from) * bend(p, kr) : st == HOLD ? held : 1 - bend(p, kf);
    }
};

struct StepShape { int len = 16; float amp[16] = {}; uint8_t slope[16] = {}; };

struct Lfo
{
    float p = 0; uint32_t n = 0, seed = 1; bool done = false;
    bool go(float inc, bool once)                                                                    // true when a cycle ended
    {
        if (done) return false;
        p += inc;
        if (p < 1.0f) return false;
        if (once) { p = 0.99999f; done = true; return true; }
        const float w = std::floor(p); p -= w; n += (uint32_t)w;
        return true;
    }
    void restart() { p = 0; ++n; done = false; }
    float value(int wave, const StepShape& s) const
    {
        switch (wave)
        {
        case 0: return sin32((uint32_t)(p * 4294967040.0f));
        case 1: return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
        case 2: return 1 - 2 * p;
        case 3: return p < 0.5f ? 1.0f : -1.0f;
        case 4: return hashBi(seed + n * 2654435761u);
        case 5: return lerp(hashBi(seed + n * 2654435761u), hashBi(seed + (n + 1) * 2654435761u), p * p * (3 - 2 * p));
        case 6: return exp2f_(-7.0f * p);
        case 7: return exp2f_(-7.0f * (1 - p));
        default:
        {
            const float q = p * (float)s.len; const int i = std::min((int)q, s.len - 1); const float f = q - (float)i;
            switch (s.slope[i])
            {
            case 1: return s.amp[i] * f;
            case 2: return s.amp[i] * (1 - f);
            case 3: return s.amp[i] * (1 - std::fabs(2 * f - 1));
            case 4: return lerp(s.amp[i], s.amp[(i + 1) % s.len], f);
            default: return s.amp[i];
            }
        }
        }
    }
};

inline float knee(float x)                                                                            // straight to 0.5, then bends, level at 1
{
    const float e = std::fabs(x) - 0.5f;
    if (e <= 0) return x;
    const float t = clampf(2 * e, 0.0f, 1.5f);
    return std::copysign(0.5f + 0.5f * (t - (4.0f / 27.0f) * t * t * t), x);
}

struct Cell { uint8_t src, dest, id; float amt, now; };

// Everything the voices need from the parameters. Filled on the audio thread whenever a parameter has changed.
struct Patch
{
    float base[D_ALL] = {};                                                                          // 0..1 knobs by destination
    int eng[2] = {}, tune[2] = {}, quant[2] = {}; float fine[2] = {};
    int ftype = 0; float ffm = 0, veloFilter = 0, veloLoud = 0, veloTime = 0;
    bool quickA = false, snapD = false, snapR = false, reset = false;
    int cycMode = 0, cycOrder = 0, cycRetrig = 0; bool cycSync = false; float kr = 1, kf = 1;
    int lwave[2] = {}, lsync[2] = {}, lretrig[2] = {};
    StepShape steps[2];
    float vibHz = 5.5f, vibCents = 20;
    int mode = 0, uni = 4, uniKeys = 0, order = 0, steal = 0; bool legato = false, freeRun = true;
    float uniSpread = 0;
    int glideMode = 0; float bendRange = 2, spread = 0; int pressSrc = 1, keySrc = 0;
    float wheel = 0; bool pedal = false;
    Cell cells[kSources * kColumns]; int nCells = 0;
    Cell macros[8]; int nMacros = 0;
    struct Amount { float now = 0; uint8_t dest = 0; } amount[kSources * kColumns + 8];              // where each amount is on its way to its knob
    void glideAmounts(float slow)
    {
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < (pass ? nMacros : nCells); ++i)
        {
            Cell& c = pass ? macros[i] : cells[i];
            c.now += slow * (c.amt - c.now); if (std::fabs(c.amt - c.now) < 1e-4f) c.now = c.amt;
            amount[c.id].now = c.now;
        }
    }
    float from(int id, int dest) { Amount& a = amount[id]; if (a.dest != dest) { a.dest = (uint8_t)dest; a.now = 0; } return a.now; }

    void load(const float* p)
    {
        auto u = [p](int i) { return p[i] / 127.0f; };
        for (float& b : base) b = 0;
        base[D_GLIDE] = u(GLIDE);
        for (int o = 0; o < 2; ++o)
        {
            const int q = o ? B_TYPE : A_TYPE, d = o ? D_BWAVE : D_AWAVE;
            const int t = (int)p[q];
            base[d - 1] = (float)t;
            eng[o] = o ? kEngineB[std::min(std::max(t, 0), kTypesB - 1)] : kEngineA[std::min(std::max(t, 0), kTypesA - 1)];
            tune[o] = tuneSemis((int)p[q + 1]); fine[o] = p[q + 2] * 0.01f; quant[o] = (int)p[q + 3];
            for (int k = 0; k < 4; ++k) base[d + k] = u(q + 4 + k);
        }
        base[D_CUTOFF] = u(CUTOFF); base[D_RESO] = u(RESO); base[D_FENV] = bipolar(p[F_ENV]); base[D_LOUD] = 1;
        base[D_ATTACK] = u(ATTACK); base[D_DECAY] = u(DECAY); base[D_SUSTAIN] = u(SUSTAIN); base[D_RELEASE] = u(RELEASE);
        base[D_RISE] = u(RISE); base[D_FALL] = u(FALL); base[D_HOLD] = u(HOLD);
        base[D_L1RATE] = u(L1_RATE); base[D_L2RATE] = u(L2_RATE); base[D_MACRO1] = u(MACRO1); base[D_MACRO2] = u(MACRO2);
        ftype = (int)p[F_TYPE]; ffm = bipolar(p[F_FM]); veloFilter = u(V_FILTER); veloLoud = p[V_LOUD] * 0.01f; veloTime = p[V_TIME] * 0.01f;
        quickA = p[A_CURVE] > 0.5f; snapD = p[D_CURVE] > 0.5f; snapR = p[R_CURVE] > 0.5f; reset = p[E_RETRIG] < 0.5f;
        cycMode = (int)p[C_MODE]; cycOrder = (int)p[C_ORDER]; cycRetrig = (int)p[C_RETRIG]; cycSync = p[C_SYNC] > 0.5f;
        kr = bendK(u(RISE_SH)); kf = bendK(1 - u(FALL_SH));
        for (int o = 0; o < 2; ++o)
        {
            const int q = o ? L2_WAVE : L1_WAVE, z = o ? S2_LEN : S1_LEN;
            lwave[o] = (int)p[q]; lsync[o] = (int)p[q + 2]; lretrig[o] = (int)p[q + 3];
            steps[o].len = std::min(std::max((int)p[z], 1), 16);
            for (int i = 0; i < 16; ++i) { steps[o].amp[i] = p[z + 1 + i] * 0.01f; steps[o].slope[i] = (uint8_t)p[z + 17 + i]; }
        }
        vibHz = p[VIB_RATE]; vibCents = p[VIB_DEPTH];
        static const int counts[4] = {2, 3, 4, 6};
        mode = (int)p[V_MODE]; uni = counts[(int)p[UNI_COUNT] & 3]; uniKeys = (int)p[UNI_KEYS]; legato = p[LEGATO] > 0.5f;
        order = (int)p[ORDER]; steal = (int)p[STEAL]; freeRun = p[FREE_RUN] > 0.5f; uniSpread = p[UNI_SPREAD];
        glideMode = (int)p[GLIDE_MODE]; bendRange = p[BEND]; spread = p[SPREAD] * 0.01f; pressSrc = (int)p[PRESS_SRC]; keySrc = (int)p[KEY_SRC];
        wheel = u(WHEEL); pedal = p[PEDAL] >= 64;
        nCells = nMacros = 0;
        static const uint8_t fixed[4] = {D_PITCH, D_AWAVE, D_ATIMBRE, D_CUTOFF};
        for (int pass = 0; pass < 2; ++pass)                                                         // cells that turn whole rows come first
            for (int s = 0; s < kSources; ++s) for (int c = 0; c < kColumns; ++c)
            {
                const float a = p[CELL + s * kColumns + c] * 0.01f;
                const int d = c < 4 ? fixed[c] : (int)p[SLOT_TO + c - 4];
                if ((d >= D_ROW && d < D_COUNT) != (pass == 0)) continue;
                const int id = s * kColumns + c; const float now = from(id, d);
                if ((a != 0 || now != 0) && d != D_NONE) cells[nCells++] = {(uint8_t)s, (uint8_t)d, (uint8_t)id, a, now};
            }
        for (int m = 0; m < 2; ++m) for (int i = 0; i < 4; ++i)
        {
            const float a = p[(m ? M2_AMT : M1_AMT) + i] * 0.01f; const int d = (int)p[(m ? M2_TO : M1_TO) + i];
            const int id = kSources * kColumns + m * 4 + i; const float now = from(id, d);
            if ((a != 0 || now != 0) && d != D_NONE) macros[nMacros++] = {(uint8_t)m, (uint8_t)d, (uint8_t)id, a, now};
        }
    }
};

inline bool isGain(int d) { return d == D_CYCLE || d == D_L1AMT || d == D_L2AMT || (d >= D_ROW && d < D_COUNT); }
// Pitch amounts are finer near zero: 5 = 0.75, 10 = 3, 20 = 12 semitones, then 0.6 a step up to 60 at 100.
inline float pitchAmount(float a) { const float m = std::fabs(a); return std::copysign(m < 0.2f ? 300.0f * m * m : 60.0f * m, a); }

struct Mods                                                                                           // what matrix and macros add up to
{
    float add[D_ALL + 1], mul[D_ALL + 1], pitch[2];
    void clear() { for (float& a : add) a = 0; for (float& m : mul) m = 1; pitch[0] = pitch[1] = 0; }
    void put(int d, float a, float s, bool bip)
    {
        if (d == D_PITCH) { const float x = pitchAmount(a) * s; pitch[0] += x; pitch[1] += x; }
        else if (d == D_PITCHA || d == D_PITCHB) pitch[d - D_PITCHA] += pitchAmount(a) * s;
        else if (isGain(d))                                                                          // + : the source brings it in; - : it takes it away
        {
            const float u = bip ? 0.5f * s + 0.5f : s;
            mul[d] *= a >= 0 ? 1 - a + a * u : 1 + a * u;
        }
        else add[d] += a * s;
    }
};

inline float quantise(float semis, int scale)
{
    static const uint16_t m[11] = {0, 0xFFF, 0x001, 0x081, 0x5AD, 0xAB5, 0x5B3, 0x48D, 0x895, 0x4A9, 0x295};
    if (scale <= 0 || scale > 10) return semis;
    int n = (int)std::floor(semis + 0.5f);
    for (int k = 0; k < 12; ++k, --n) if (m[scale] >> (((n % 12) + 12) % 12) & 1) break;
    return (float)n;
}

struct Key
{
    int note = -1; bool down = false, pedal = false; unsigned stamp = 0;
    float vel = 0, pitch = 60, target = 60, slide = 0, rnd = 0;
    Adsr env; Ramp amp;
    bool on() const { return env.st != Adsr::IDLE; }
};

struct Voice
{
    int index = 0; bool alive = false, fresh = true;
    Key key[2]; Osc osc[2];
    Adsr master;                                                                                     // Para: the filter's envelope for the pair
    Cycle cyc; Lfo lfo[2]; Mods mod;
    float press = 0, detune = 0, panTo = 0;
    float s1 = 0, s2 = 0;
    bool silent[2] = {true, true};
    Ramp lev[2], g, k, amp, pan;
    bool sounding() const { return alive; }
};

class Engine
{
public:
    // Any thread, audio stopped or not: only flags.
    void prepare(double sr) { sr_.store((float)sr, std::memory_order_relaxed); setup_.store(true, std::memory_order_release); }
    void requestKill() { kill_.store(true, std::memory_order_release); }

    // ---- audio thread ----
    Patch patch;
    double bpm = 120, ppq = 0; bool playing = false;

    void beginBlock()
    {
        if (setup_.exchange(false, std::memory_order_acq_rel)) setup();
        if (kill_.exchange(false, std::memory_order_acq_rel)) killAll();
        const bool nowPlaying = playing;
        if (nowPlaying && !wasPlaying_) for (int o = 0; o < 2; ++o) if (patch.lretrig[o] == 7) { glfo_[o].restart(); }
        if (nowPlaying && !wasPlaying_ && patch.cycMode == 1) run_.loopOn(patch.cycOrder);
        wasPlaying_ = nowPlaying;
        const int shape = patch.mode * 100 + (patch.mode == 2 ? patch.uni * 10 + patch.uniKeys : 0);
        if (shape != shape_) { shape_ = shape; releaseAll(); stackN_ = 0; }
        if (!patch.pedal && pedalWas_) lift();
        pedalWas_ = patch.pedal;
    }

    void noteOn(int note, int velocity)
    {
        const float vel = (float)velocity / 127.0f;
        const bool others = stackN_ > 0;
        drop(note); if (stackN_ < 32) stack_[stackN_++] = (uint8_t)note;
        press_[note & 127] = 0;
        if (patch.cycRetrig == 1 || (patch.cycRetrig == 2 && !others)) cycAll_ = true;
        for (int o = 0; o < 2; ++o)
            if (patch.lretrig[o] == 2 || (patch.lretrig[o] == 3 && !others)) glfo_[o].restart();
        if (patch.mode == 3) { start(slotFor(note, 2 * kVoices, vel), note, vel, others, false); return; }
        if (mono())
        {
            const bool tie = patch.legato && others && voice_[0].key[0].on() && voice_[0].key[0].down;
            start(0, note, vel, others, tie);
            return;
        }
        start(slotFor(note, groups(), vel), note, vel, others, false);
    }
    void noteOff(int note)
    {
        const bool top = stackN_ > 0 && stack_[stackN_ - 1] == note;
        drop(note);
        if (patch.mode != 3 && mono())
        {
            if (top && stackN_ > 0) { start(0, stack_[stackN_ - 1], voice_[0].key[0].vel, true, true); return; }   // back to the note still held
            if (stackN_ > 0) return;
        }
        for (Voice& v : voice_) for (Key& k : v.key) if (k.note == note && k.down) let(k);
    }
    void allOff() { stackN_ = 0; releaseAll(); }
    void bend(float semisOfRange) { bend_ = semisOfRange; }                                           // -1..1
    void pressure(float p) { channelPress_ = p; }
    void polyPressure(int note, float p) { press_[note & 127] = p; }

    int sounding() const { int n = 0; for (const Voice& v : voice_) n += v.alive; return n; }
    float cyclePosition() const { return voice_[0].cyc.v; }

    // n samples, any n: the voices are made in whole ticks, which run through block borders, so the block size makes no difference.
    void render(float* L, float* R, int n)
    {
        while (n > 0)
        {
            if (left_ == 0)
            {
                tick(); left_ = TICK;
                for (int i = 0; i < TICK; ++i) out_[0][i] = out_[1][i] = 0;
                for (int i = 0; i < 4; ++i) mixW_[i].fill(wts_[i]);
                Voice* four[4]; int have = 0;
                for (Voice& v : voice_) if (v.alive) { four[have++] = &v; if (have == 4) { renderFour(four, have); have = 0; } }
                if (have) renderFour(four, have);
            }
            const int m = std::min(left_, n), from = TICK - left_;
            std::copy(out_[0] + from, out_[0] + from + m, L); std::copy(out_[1] + from, out_[1] + from + m, R);
            left_ -= m; n -= m; L += m; R += m;
        }
    }

private:
    bool mono() const { return patch.mode == 1 || (patch.mode == 2 && patch.uniKeys == 0); }
    int width() const { return patch.mode == 2 ? patch.uni : 1; }
    int groups() const { return kVoices / width(); }
    void drop(int note) { int k = 0; for (int i = 0; i < stackN_; ++i) if (stack_[i] != note) stack_[k++] = stack_[i]; stackN_ = k; }
    void let(Key& k) { k.down = false; if (patch.pedal) k.pedal = true; else { k.pedal = false; k.env.off(); } }
    void lift() { for (Voice& v : voice_) for (Key& k : v.key) if (k.pedal && !k.down) { k.pedal = false; k.env.off(); } }
    void releaseAll() { for (Voice& v : voice_) for (Key& k : v.key) { k.down = k.pedal = false; k.env.off(); } }
    void killAll() { for (Voice& v : voice_) { const int i = v.index; v = Voice(); v.index = i; } stackN_ = 0; cycAll_ = false; }
    void setup()
    {
        srNow_ = sr_.load(std::memory_order_relaxed);
        for (int i = 0; i < kTan; ++i)
        {
            const float hz = 440.0f * std::pow(2.0f, ((float)i * 0.5f - 24.0f - 69.0f) / 12.0f);
            tan_[i] = std::tan(3.14159265f * std::min(hz / srNow_, 0.47f));
        }
        for (int i = 0; i < kVoices; ++i) voice_[i].index = i;
        killAll(); left_ = 0; snap_ = true;
    }
    // Filter gain for a note number: a table with 24 points an octave (error under half a cent).
    float gain(float note) const
    {
        const float x = clampf((note + 24.0f) * 2.0f, 0.0f, (float)(kTan - 2)) ; const int i = (int)x;
        return lerp(tan_[i], tan_[i + 1], x - (float)i);
    }

    Key& slotKey(int s) { return patch.mode == 3 ? voice_[s % kVoices].key[s / kVoices] : voice_[s * width()].key[0]; }
    int slotFor(int note, int n, float vel)
    {
        (void)vel;
        if (patch.order == 1) for (int s = 0; s < n; ++s) if (slotKey(s).note == note && slotKey(s).on()) return s;
        for (int i = 0; i < n; ++i) { const int s = patch.order == 2 ? i : (last_ + 1 + i) % n; if (!slotKey(s).on()) return s; }
        int best = -1;                                                                               // none free: a released one first, the oldest
        for (int s = 0; s < n; ++s) if (!slotKey(s).down && !slotKey(s).pedal && (best < 0 || slotKey(s).stamp < slotKey(best).stamp)) best = s;
        if (best >= 0) return best;
        if (patch.steal == 2) return -1;
        best = 0;
        for (int s = 1; s < n; ++s)
        {
            const Key &a = slotKey(s), &b = slotKey(best);
            if (patch.steal == 1 ? (a.vel < b.vel || (a.vel == b.vel && a.stamp < b.stamp)) : a.stamp < b.stamp) best = s;
        }
        return best;
    }
    void start(int slot, int note, float vel, bool others, bool tie)
    {
        if (slot < 0) return;
        last_ = slot; ++stamp_;
        const bool para = patch.mode == 3;
        const int first = para ? slot % kVoices : slot * width(), count = para ? 1 : (patch.mode == 2 ? patch.uni : 1);
        for (int i = 0; i < count; ++i)
        {
            Voice& v = voice_[first + i];
            Key& k = v.key[para ? slot / kVoices : 0];
            const bool was = v.alive;
            k.note = note; k.down = true; k.pedal = false; k.stamp = stamp_;
            k.target = (float)note;
            glide(k, others);
            if (tie) continue;
            k.vel = vel; k.rnd = hashBi(stamp_ * 7919u);
            if (!was)
            {
                const uint32_t seed = hash32(stamp_ * 2246822519u + (uint32_t)(first + i) * 977u);
                v.osc[0].start(seed, patch.freeRun); v.osc[1].start(seed ^ 0x5bd1e995u, patch.freeRun);
                v.s1 = 1e-4f; v.s2 = 0;                                                              // enough for a singing filter to start by itself
                v.fresh = true; v.alive = true; v.press = 0; v.cyc = Cycle(); v.master = Adsr(); v.mod.clear();
                for (int o = 0; o < 2; ++o) { v.lfo[o] = Lfo(); v.lfo[o].seed = seed + (uint32_t)o * 31u; }
                Key& other = v.key[para ? 1 - slot / kVoices : 1];
                other = Key();
            }
            v.detune = count > 1 ? patch.uniSpread * ((float)i / (float)(count - 1) - 0.5f) * 2.0f : 0;
            v.panTo = count > 1 ? (float)i / (float)(count - 1) * 2.0f - 1.0f : ((first & 1) ? 1.0f : -1.0f) * (0.4f + 0.3f * (float)(first / 2));
            k.env.on(patch.reset);
            if (!para || !v.key[para ? 1 - slot / kVoices : 1].down) v.master.on(patch.reset);
            if (patch.cycRetrig == 0) startCycle(v);
            for (int o = 0; o < 2; ++o) if (patch.lretrig[o] == 1 || patch.lretrig[o] == 4) v.lfo[o].restart();
        }
        lastPitch_ = (float)note;
    }
    void startCycle(Voice& v)
    {
        if (patch.cycMode == 2) v.cyc.loopOn(patch.cycOrder); else v.cyc.on();
        for (int o = 0; o < 2; ++o) if (patch.lretrig[o] == 6) v.lfo[o].restart();
    }
    void glide(Key& k, bool others)
    {
        const float u = sat(patch.base[D_GLIDE] + glideMod_);
        const int how = patch.glideMode % 3;
        if (u <= 0 || lastPitch_ < 0 || (patch.glideMode >= 3 && !others)) { k.pitch = k.target; k.slide = 0; return; }
        if (!(k.on() && mono())) k.pitch = lastPitch_;
        const float way = std::fabs(k.target - k.pitch);
        float sec = how == 2 ? division(1, u).beats * 60.0f / (float)bpm : glideSec(u);
        if (how == 1) sec *= way / 12.0f;
        k.slide = way * dt_ / std::max(sec, dt_);
    }

    void tick()
    {
        dt_ = (float)TICK / srNow_;
        const float slow = snap_ ? 1.0f : 1.0f - exp2f_(-1.4427f * dt_ / 0.002f);                    // knobs arrive in about 6 ms
        static const uint8_t smooth[] = {D_AWAVE, D_ATIMBRE, D_ASHAPE, D_ALEVEL, D_BWAVE, D_BTIMBRE, D_BSHAPE, D_BLEVEL, D_CUTOFF, D_RESO, D_FENV, D_LOUD,
                                         D_MACRO1, D_MACRO2};
        float gliding[sizeof smooth]; int q = 0;
        for (uint8_t d : smooth) gliding[q++] = now_[d] + slow * (patch.base[d] - now_[d]);
        std::memcpy(now_, patch.base, sizeof now_); q = 0;
        for (uint8_t d : smooth) now_[d] = gliding[q++];
        patch.glideAmounts(slow);
        wheel_ += slow * (patch.wheel - wheel_); bendNow_ += slow * (bend_ - bendNow_); ffm_ += slow * (patch.ffm - ffm_); spread_ += slow * (patch.spread - spread_);
        for (int i = 0; i < 4; ++i) mixW_[i].to(i == patch.ftype ? 1.0f : 0.0f, snap_);
        dcCoef_ = 6.2832f * 4.0f / srNow_;

        gmod_.clear();                                                                                // macros on things that all voices share
        for (int i = 0; i < patch.nMacros; ++i) gmod_.put(patch.macros[i].dest, patch.macros[i].now, now_[patch.macros[i].src ? D_MACRO2 : D_MACRO1], false);
        glideMod_ = gmod_.add[D_GLIDE];

        for (int o = 0; o < 2; ++o)
        {
            const float u = sat(now_[o ? D_L2RATE : D_L1RATE] + gmod_.add[o ? D_L2RATE : D_L1RATE]);
            const int sy = patch.lsync[o];
            const float inc = sy == 0 ? lfoHz(u) * dt_ : dt_ * (float)bpm / (60.0f * division(sy, u).beats);
            if (sy != 0 && playing && (patch.lretrig[o] == 0 || patch.lretrig[o] == 7))              // in step with the song
            {
                const double x = ppq / (double)division(sy, u).beats, f = std::floor(x);
                const uint32_t n = (uint32_t)(int64_t)f;
                wrapped_[o] = n != glfo_[o].n; glfo_[o].n = n; glfo_[o].p = std::min((float)(x - f), 0.999999f);
            }
            else wrapped_[o] = glfo_[o].go(inc, false);
            linc_[o] = inc;
        }
        if (playing) ppq += (double)dt_ * bpm / 60.0;
        vibP_ += clampf(patch.vibHz + 12.0f * gmod_.add[D_VIBRATE], 0.1f, 20.0f) * dt_; vibP_ -= std::floor(vibP_);
        vib_ = sin32((uint32_t)(vibP_ * 4294967040.0f));
        stage(gmod_, rise_, hold_, fall_);
        if (patch.cycMode == 1)
        {
            if (run_.st == Cycle::IDLE) run_.loopOn(patch.cycOrder);
            run_.step(1, patch.cycOrder, rise_, hold_, fall_, patch.kr, patch.kf, 0, true);
        }
        for (Voice& v : voice_) if (v.alive) control(v);
        cycAll_ = false; snap_ = false;
    }
    // Shares per tick for the three stages of the cycling envelope.
    void stage(const Mods& m, float& r, float& h, float& f) const
    {
        const float a = sat(now_[D_RISE] + m.add[D_RISE]), b = sat(now_[D_HOLD] + m.add[D_HOLD]), c = sat(now_[D_FALL] + m.add[D_FALL]);
        if (patch.cycSync)
        {
            const float q = dt_ * (float)bpm / 60.0f;
            r = q / division(1, 1 - a).beats; f = q / division(1, 1 - c).beats; h = b <= 0 ? 1e6f : q / division(1, 1 - b).beats;
        }
        else { r = dt_ / attackSec(a); f = dt_ / fallSec(c); h = b <= 0 ? 1e6f : dt_ / fallSec(b); }
    }

    void control(Voice& v)
    {
        const bool snap = v.fresh, para = patch.mode == 3;
        Mods& old = v.mod;                                                                            // rates and amounts follow with one tick (0.4 ms) of delay
        // ---- envelopes
        const Key& lead = v.key[1].stamp > v.key[0].stamp ? v.key[1] : v.key[0];
        const float quicker = patch.veloTime > 0 ? exp2f_(3.0f * patch.veloTime * lead.vel) : 1.0f;
        const float at = attackSec(sat(now_[D_ATTACK] + old.add[D_ATTACK])) * (patch.quickA ? 0.35f : 1.0f);
        const float ka = 1 - exp2f_(-1.4427f * 1.466f * quicker * dt_ / at);
        const float kd = 1 - exp2f_(-1.4427f * 4.6f * quicker * dt_ / fallSec(sat(now_[D_DECAY] + old.add[D_DECAY])));
        const float kr = 1 - exp2f_(-1.4427f * 4.6f * quicker * dt_ / fallSec(sat(now_[D_RELEASE] + old.add[D_RELEASE])));
        const float su = sat(now_[D_SUSTAIN] + old.add[D_SUSTAIN]);
        for (Key& k : v.key) k.env.step(ka, kd, su, kr, patch.snapD, patch.snapR);
        const bool down = v.key[0].down || v.key[0].pedal || v.key[1].down || v.key[1].pedal;
        if (!down) v.master.off();
        if (para) v.master.step(ka, kd, su, kr, patch.snapD, patch.snapR); else v.master = v.key[0].env;
        // ---- cycling envelope and LFOs
        for (int o = 0; o < 2; ++o)
        {
            const float extra = old.add[o ? D_L2RATE : D_L1RATE] - gmod_.add[o ? D_L2RATE : D_L1RATE];
            const int how = patch.lretrig[o];
            const bool shared = how == 0 || how == 2 || how == 3 || how == 7;
            if (shared && std::fabs(extra) < 1e-5f) { v.lfo[o].p = glfo_[o].p; v.lfo[o].n = glfo_[o].n; v.lfo[o].seed = 11u + (uint32_t)o; v.lfo[o].done = false; wrap_[o] = wrapped_[o]; }
            else
            {
                float inc = linc_[o];
                if (std::fabs(extra) >= 1e-5f)
                {
                    const float u = sat(now_[o ? D_L2RATE : D_L1RATE] + old.add[o ? D_L2RATE : D_L1RATE]);
                    inc = patch.lsync[o] == 0 ? lfoHz(u) * dt_ : dt_ * (float)bpm / (60.0f * division(patch.lsync[o], u).beats);
                }
                wrap_[o] = v.lfo[o].go(inc, how == 4);
            }
        }
        for (int o = 0; o < 2; ++o) if (patch.lretrig[o] == 5 && wrap_[1 - o]) v.lfo[o].restart();
        if (cycAll_ || (patch.cycRetrig == 3 && wrap_[0]) || (patch.cycRetrig == 4 && wrap_[1])) startCycle(v);
        float cyc;
        if (patch.cycMode == 1) cyc = run_.v;
        else
        {
            float r = rise_, h = hold_, f = fall_;
            if (old.add[D_RISE] != gmod_.add[D_RISE] || old.add[D_FALL] != gmod_.add[D_FALL] || old.add[D_HOLD] != gmod_.add[D_HOLD]) stage(old, r, h, f);
            v.cyc.step(patch.cycMode, patch.cycOrder, r, h, f, patch.kr, patch.kf, sat(now_[D_HOLD] + old.add[D_HOLD]), down);
            cyc = v.cyc.v;
        }
        // ---- sources
        const float touch = std::max(channelPress_, lead.note >= 0 ? press_[lead.note & 127] : 0.0f);
        v.press += (snap ? 1.0f : 0.12f) * (touch - v.press);
        float s[kSources];
        s[SRC_CYCLE] = cyc * old.mul[D_CYCLE];
        s[SRC_ENV] = v.master.v;
        for (int o = 0; o < 2; ++o) s[SRC_LFO1 + o] = v.lfo[o].value(patch.lwave[o], patch.steps[o]) * old.mul[o ? D_L2AMT : D_L1AMT];
        s[SRC_PRESS] = patch.pressSrc == 0 ? lead.vel : patch.pressSrc == 1 ? v.press : sat(lead.vel + v.press);
        s[SRC_WHEEL] = wheel_;
        const float kx = clampf((lead.target - 60.0f) / 60.0f, -1, 1);
        s[SRC_KEY] = patch.keySrc == 0 ? kx : patch.keySrc == 1 ? kx * (1.5f - 0.5f * kx * kx) : patch.keySrc == 2 ? lead.rnd : (float)v.index * 0.4f - 1.0f;
        // ---- matrix and macros
        Mods m; m.clear();
        for (int i = 0; i < patch.nMacros; ++i)
            m.put(patch.macros[i].dest, patch.macros[i].now, sat(now_[patch.macros[i].src ? D_MACRO2 : D_MACRO1] + old.add[patch.macros[i].src ? D_MACRO2 : D_MACRO1]), false);
        for (int i = 0; i < patch.nCells; ++i)
        {
            const Cell& c = patch.cells[i];
            m.put(c.dest, c.now, s[c.src] * m.mul[D_ROW + c.src], c.src == SRC_LFO1 || c.src == SRC_LFO2 || c.src == SRC_KEY);
        }
        v.mod = m;
        auto val = [&](int d) { return sat(now_[d] + m.add[d]); };
        // ---- pitch and oscillators
        const float vib = vib_ * patch.vibCents * 0.01f * sat(wheel_ + m.add[D_VIBAMT]);
        const float wide = m.add[D_USPREAD] != 0 ? clampf(1.0f + m.add[D_USPREAD], 0, 2) : 1.0f;
        for (Key& k : v.key) if (k.pitch != k.target) { const float w = k.target - k.pitch; k.pitch = std::fabs(w) <= k.slide || k.slide <= 0 ? k.target : k.pitch + std::copysign(k.slide, w); }
        for (int o = 0; o < 2; ++o)
        {
            const int from = para ? 0 : o;                                                           // Para: both play Osc A's sound, a note each
            const Key& k = v.key[para ? o : 0];
            const int d = from ? D_BWAVE : D_AWAVE;
            int e = patch.eng[from];
            if (m.add[d - 1] != 0)
            {
                const int top = from ? kTypesB - 1 : kTypesA - 1;
                const int t = std::min(std::max((int)(now_[d - 1] + m.add[d - 1] * (float)top + 0.5f), 0), top);
                e = from ? kEngineB[t] : kEngineA[t];
            }
            const float note = k.pitch + bendNow_ * patch.bendRange + vib + v.detune * wide + quantise(m.pitch[from], patch.quant[from]) + (float)patch.tune[from] + patch.fine[from];
            const float step = exp2f_((note - 69.0f) * (1.0f / 12.0f)) * (440.0f * 4294967296.0f / srNow_);
            float g = levelGain(val(d + 3));
            if (para) g *= k.env.v * loud(k);
            v.lev[o].to(g, snap);
            v.silent[o] = g < 1e-6f && v.lev[o].v < 1e-6f;
            if (!v.silent[o]) v.osc[o].control(e, val(d), val(d + 1), val(d + 2), step, srNow_);
        }
        // ---- filter
        const float fe = clampf(now_[D_FENV] + m.add[D_FENV], -1, 1) * v.master.v * (1 - patch.veloFilter + patch.veloFilter * lead.vel);
        const float fnote = kCutLow + kCutSpan * now_[D_CUTOFF] + 120.0f * (fe + m.add[D_CUTOFF]);
        v.g.to(gain(clampf(fnote, 4.0f, 137.0f)), snap);
        v.k.to(damping(val(D_RESO)), snap);
        // ---- loudness and place
        const bool idle = !v.key[0].on() && !v.key[1].on();
        float a = idle ? 0.0f : (para ? 1.0f : v.key[0].env.v * loud(v.key[0]));
        a *= clampf(1.0f + m.add[D_LOUD], 0.0f, 2.0f);
        if (idle && v.amp.v < 1e-5f) { v.alive = false; return; }
        v.amp.to(a, false);
        v.pan.to(spread_ * v.panTo, snap);
        v.fresh = false;
    }
    float loud(const Key& k) const { return 1 - patch.veloLoud + patch.veloLoud * k.vel * std::sqrt(k.vel); }

    // Up to four voices: their oscillators one by one, then their filters side by side, because a filter has to go sample by
    // sample and four of them cost the same as one.
    void renderFour(Voice** vs, int count)
    {
        constexpr int F = 4;
        float in[TICK][F] = {}, g[TICK][F] = {}, r[TICK][F] = {}, inv[TICK][F] = {}, low[TICK][F], band[TICK][F], high[TICK][F], s1[F] = {}, s2[F] = {}, u[TICK], w[TICK];
        const bool fm = std::fabs(ffm_) > 0.002f;
        const float amt = ffm_ * ffm_ * 1.6f;
        for (int l = 0; l < count; ++l)
        {
            Voice& v = *vs[l];
            float a[TICK], b[TICK], t[TICK], q[TICK];
            if (!v.silent[0]) v.osc[0].render(a, dcCoef_); else std::fill(a, a + TICK, 0.0f);
            if (!v.silent[1]) v.osc[1].render(b, dcCoef_); else std::fill(b, b + TICK, 0.0f);
            v.lev[0].fill(u); v.lev[1].fill(w); v.g.fill(t); v.k.fill(q);
            if (fm) { const float* from = ffm_ < 0 ? a : b; for (int i = 0; i < TICK; ++i) t[i] *= clampf(1.0f + amt * from[i], 0.05f, 3.0f); }
            for (int i = 0; i < TICK; ++i) a[i] = knee(kIn * (a[i] * u[i] + b[i] * w[i]));
            // The one division, ahead of the filter. Where the damping is negative it counts with what "more" below settles at.
            for (int i = 0; i < TICK; ++i) { b[i] = 1.0f / (1.0f + t[i] * (t[i] + std::max(q[i], 0.0f))); q[i] += t[i]; }
            for (int i = 0; i < TICK; ++i) { in[i][l] = a[i]; g[i][l] = t[i]; r[i][l] = q[i]; inv[i][l] = b[i]; }
            s1[l] = v.s1; s2[l] = v.s2;
        }
        for (int i = 0; i < TICK; ++i) for (int l = 0; l < F; ++l)
        {
            // More damping above half scale, which holds the singing and rounds what is loud. s1 and s2 are a quarter turn apart
            // when the filter sings, so their energy stands still within a cycle: the tone stays a sine and in tune.
            const float more = 0.5f * clampf(s1[l] * s1[l] + s2[l] * s2[l] - 0.25f, 0.0f, 4.0f);
            const float hp = (in[i][l] - (r[i][l] + more) * s1[l] - s2[l]) * inv[i][l];
            const float t = g[i][l] * hp, bp = t + s1[l], z = g[i][l] * bp, lp = z + s2[l];
            s1[l] = bp + t; s2[l] = lp + z;
            low[i][l] = lp; band[i][l] = bp; high[i][l] = hp;
        }
        for (int l = 0; l < count; ++l)
        {
            Voice& v = *vs[l];
            if (!(std::fabs(s1[l]) + std::fabs(s2[l]) < 100.0f)) s1[l] = s2[l] = 0;                  // also catches NaN
            v.s1 = s1[l]; v.s2 = s2[l];
            v.amp.fill(u); v.pan.fill(w);
            for (int i = 0; i < TICK; ++i)
            {
                const float y = (wts_[0][i] * low[i][l] + wts_[1][i] * 1.4f * band[i][l] + wts_[2][i] * high[i][l] + wts_[3][i] * (low[i][l] + high[i][l])) * u[i];
                const float p = w[i] * 0.7071f;
                out_[0][i] += y * (1.0f - p); out_[1][i] += y * (1.0f + p);
            }
        }
    }

    static constexpr float kIn = 0.4f;
    static constexpr int kTan = 24 * 14;
    std::atomic<float> sr_{44100.0f}; std::atomic<bool> setup_{true}, kill_{false};
    float srNow_ = 44100, dt_ = 0, tan_[kTan] = {}, now_[D_ALL] = {}, dcCoef_ = 0;
    float wheel_ = 0, bend_ = 0, bendNow_ = 0, ffm_ = 0, spread_ = 0, channelPress_ = 0, press_[128] = {}, vibP_ = 0, vib_ = 0, glideMod_ = 0, lastPitch_ = -1;
    float linc_[2] = {}, rise_ = 0, hold_ = 0, fall_ = 0; bool wrapped_[2] = {}, wrap_[2] = {}, cycAll_ = false, wasPlaying_ = false, pedalWas_ = false, snap_ = true;
    Lfo glfo_[2]; Cycle run_; Mods gmod_;
    Ramp mixW_[4]; float wts_[4][TICK] = {}, out_[2][TICK] = {};
    Voice voice_[kVoices];
    uint8_t stack_[32] = {}; int stackN_ = 0, left_ = 0, last_ = -1, shape_ = -1; unsigned stamp_ = 0;
};

} // namespace gm
