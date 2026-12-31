// Gremlinz oscillators. Six engines so far (phase 2): Morph, Swarm, Partials, Twin, Fold, Pair FM. Each has the same three
// macro knobs, Wave / Timbre / Shape (0..1), and renders blocks of 16 samples; whatever a knob moves is ramped across the
// block, so nothing steps. Fold and Pair FM run at twice the sample rate and come down through a half-band filter.
// SPDX-License-Identifier: MIT
#pragma once
#include "gm_curves.h"
#include "gm_params.h"
#include "gm_waves.h"
#include <algorithm>

namespace gm {

constexpr int TICK = 16;

inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
inline float hashBi(uint32_t x) { return (float)(hash32(x) >> 8) * (2.0f / 16777216.0f) - 1.0f; }

struct HalfBand                                                       // 2x down, 23 taps, about -60 dB above 0.6 of the band
{
    float even[11] = {}, odd[11] = {};
    void run(const float* in, float* out)                             // in: two ticks' worth of samples
    {
        static const float c[6] = {0.31463f, -0.09387f, 0.04379f, -0.02067f, 0.00851f, -0.00244f};
        float e[11 + TICK], o[11 + TICK];
        std::copy(even, even + 11, e); std::copy(odd, odd + 11, o);
        for (int i = 0; i < TICK; ++i) { e[11 + i] = in[2 * i]; o[11 + i] = in[2 * i + 1]; }
        for (int i = 0; i < TICK; ++i) out[i] = 0.5f * e[i + 6];      // the centre tap; the others sit between the even samples
        for (int k = 0; k < 6; ++k) for (int i = 0; i < TICK; ++i) out[i] += c[k] * (o[i + 6 + k] + o[i + 5 - k]);
        std::copy(e + TICK, e + TICK + 11, even); std::copy(o + TICK, o + TICK + 11, odd);
    }
};

// A mix of two waves at N places (phases): the same places serve both. mix may be null: only A. Straight lines between the
// points are enough: a table has 16 points or more per cycle of its top harmonic (8 in the lowest octaves), and harmonic h of
// a saw then leaves images of h / size^2, below -80 dB.
template <int N> inline void read(const float* A, const float* B, const float* mix, int shift, const uint32_t* at, float* out)
{
    const float scale = 1.0f / (float)(1u << shift); const uint32_t mask = (1u << shift) - 1u;
    float p[2][N];
    for (int i = 0; i < N; ++i) { const float* t = A + (at[i] >> shift); p[0][i] = t[0]; p[1][i] = t[1]; }
    if (mix)
    {
        float q[2][N];
        for (int i = 0; i < N; ++i) { const float* t = B + (at[i] >> shift); q[0][i] = t[0]; q[1][i] = t[1]; }
        for (int j = 0; j < 2; ++j) for (int i = 0; i < N; ++i) p[j][i] += mix[i] * (q[j][i] - p[j][i]);
    }
    for (int i = 0; i < N; ++i) out[i] = p[0][i] + (float)(int32_t)(at[i] & mask) * scale * (p[1][i] - p[0][i]);
}
// The next N phases of a counter.
template <int N> inline void run(uint32_t& ph, uint32_t inc, uint32_t* at)
{
    const uint32_t from = ph;
    for (int i = 0; i < N; ++i) at[i] = from + inc * (uint32_t)(i + 1);
    ph = from + inc * (uint32_t)N;
}

struct Ramp
{
    float v = 0, d = 0;
    void to(float t, bool snap) { if (snap) v = t; d = (t - v) * (1.0f / TICK); }
    float next() { v += d; return v; }
    void fill(float* o) { const float a = v; for (int i = 0; i < TICK; ++i) o[i] = a + d * (float)(i + 1); v = a + d * (float)TICK; }
    bool any(float least) const { return v > least || d != 0; }
};

struct Osc
{
    uint32_t ph[8] = {}, inc[8] = {}, sub = 0;
    int engine = -1, lv = 0, lv2 = 0, tabA = 0, tabB = 0;
    float fade = 1, mixB = 0, dc = 0, fb1 = 0, fb2 = 0;
    Ramp x[5], part[8], fd;
    bool cold = true;
    HalfBand half;

    void start(uint32_t seed, bool free)                              // only for a voice that is silent
    {
        for (int i = 0; i < 8; ++i) ph[i] = free ? hash32(seed + (uint32_t)i * 0x9e3779b9u) : 0;
        if (!free) for (int i = 1; i < 7; ++i) ph[i] = hash32(77u + (uint32_t)i);   // the swarm's copies always start apart
        sub = 0; dc = fb1 = fb2 = 0; cold = true; half = HalfBand();
    }

    // Once per 16 samples. step: phase per sample (2^32 = one cycle); sr for the limits that keep it free of aliasing.
    void control(int want, float w, float t, float s, float step, float sr)
    {
        if (engine < 0 || cold) { engine = want; fade = 1; fd.v = 1; }
        bool snap = cold;
        if (engine != want && fade <= 0.0f) { engine = want; snap = true; }
        fade = engine == want ? std::min(1.0f, fade + 0.34f) : std::max(0.0f, fade - 0.34f);
        fd.to(fade, false);
        cold = false;
        step = clampf(step, 1.0f, 1900000000.0f);
        inc[0] = (uint32_t)step;
        const float hz = step * (sr / 4294967296.0f);
        lv = Rom::levelFor(step);
        switch (engine)
        {
        case MORPH:                                                   // square > saw > double saw; width; a sine one octave down
            x[0].to(2.0f * w - 1.0f, snap); x[1].to(0.05f + 0.90f * t, snap); x[2].to(0.8f * s, snap);
            x[3].to(1.0f - 0.30f * std::fabs(2.0f * w - 1.0f), snap);
            break;
        case SWARM:                                                   // saw, square, triangle, sine; detune; loudness of the six copies
        {
            const float p = clampf(w * 3.0f, 0.0f, 2.999f);
            static const int order[4] = {W_SAW, W_SQR, W_TRI, W_SIN};
            const int a = (int)p;
            if (order[a] != tabA) mixB = -1;
            tabA = order[a]; tabB = order[a + 1];
            x[0].to(p - (float)a, snap || mixB < 0); mixB = 0;
            const float amt = t * t * (0.35f + 0.65f * t);
            static const float off[7] = {0, -0.110f, -0.0629f, -0.0195f, 0.0199f, 0.0622f, 0.1075f};
            for (int i = 1; i < 7; ++i) inc[i] = (uint32_t)std::min(step * (1.0f + off[i] * amt), 2100000000.0f);
            lv = Rom::levelFor(step * (1.0f + 0.11f * amt));
            const float side = s, mid = 1.0f, norm = 1.0f / std::sqrt(mid * mid + 6.0f * 0.45f * side * side);
            x[1].to(mid * norm, snap); x[2].to(0.67f * side * norm, snap);
            break;
        }
        case PARTIALS:                                                // eight harmonics; the recipe; sine to triangle; chorus
        {
            static const float mix[8][8] = {
                {1, 0, 0, 0, 0, 0, 0, 0}, {1, .5f, 0, .25f, 0, 0, 0, .12f}, {1, 0, .5f, 0, .3f, 0, .2f, 0}, {.8f, .8f, .6f, .4f, .2f, .1f, 0, 0},
                {.5f, 1, 0, .8f, 0, .5f, 0, .3f}, {.3f, 0, 1, 0, .2f, .9f, 0, .4f}, {.6f, 0, 0, .7f, .9f, 0, 0, .7f}, {.4f, .5f, .6f, .7f, .7f, .7f, .7f, .7f}};
            const float p = clampf(w * 7.0f, 0.0f, 6.999f);
            const int a = (int)p; const float f = p - (float)a;
            float e = 0, v[8];
            for (int h = 0; h < 8; ++h)
            {
                v[h] = lerp(mix[a][h], mix[a + 1][h], f) * sat((0.47f * sr - hz * (float)(h + 1)) * 0.001f);
                e += v[h] * v[h];
            }
            e = 0.85f / std::sqrt(e + 0.01f);
            for (int h = 0; h < 8; ++h) part[h].to(v[h] * e, snap);
            x[0].to(t * sat((0.45f * sr - hz * 24.0f) * 0.0003f), snap);   // third harmonic of every partial, only where it fits
            x[1].to(s, snap);
            inc[1] = (uint32_t)(step * exp2f_(0.011f * s + 0.0004f));
            break;
        }
        case TWIN:                                                    // detune of the second, width below / sync above, triangle > saw
        {
            const float b = 2.0f * w - 1.0f, semis = 24.0f * b * b * b;
            const float s2 = std::min(step * exp2f_(semis / 12.0f + 0.0025f), 1900000000.0f);
            inc[1] = (uint32_t)s2;
            const float ratio = 1.0f + 4.0f * sat(2.0f * t - 1.0f);
            x[0].to(s, snap); x[1].to(sat(1.0f - 2.0f * t), snap); x[2].to(ratio, snap); x[3].to(sat((t - 0.5f) * 16.0f), snap);
            lv = Rom::levelFor(step * ratio); lv2 = Rom::levelFor(s2 * ratio);
            break;
        }
        case FOLD:                                                    // sine > triangle > saw; folding; asymmetry
        {
            const float room = 1.0f + 15000.0f / (hz + 20.0f);
            const float g = std::min(1.0f + 9.0f * t * t, room);
            x[0].to(sat(2.0f * w), snap); x[1].to(sat(2.0f * w - 1.0f), snap); x[2].to(g * 0.42f, snap); x[3].to(0.5f * s, snap);
            lv = Rom::levelFor(step * std::max(0.5f, 0.5f * g));
            inc[1] = (uint32_t)(step * 0.5f);
            break;
        }
        default:                                                      // PAIR FM: ratio; depth; feedback
        {
            static const float r[16] = {.25f, .5f, .75f, 1, 1.5f, 2, 2.5f, 3, 3.5f, 4, 5, 6, 7, 9, 11, 14};
            float ratio = r[(int)(sat(w) * 15.0f + 0.5f)];
            while (ratio > 1.0f && ratio * hz > 0.4f * sr) ratio *= 0.5f;
            const float room = std::max(0.0f, (0.7f * sr - hz) / (hz * ratio + 20.0f) - 1.5f);
            const float back = s * s * 0.55f * sat((9000.0f - hz * ratio) * 0.0005f);
            const float index = std::min(t * t * 10.0f, room / (1.0f + 20.0f * back));
            x[0].to(index * 0.31831f, snap);                          // in units of pi
            x[1].to(back, snap);
            inc[0] = (uint32_t)(step * 0.5f); inc[1] = (uint32_t)(step * 0.5f * ratio);
            break;
        }
        }
    }

    // Sum of eight harmonics, each with some of its own third one, by Clenshaw's recurrence: one sine and one cosine a sample.
    void partials(uint32_t& phase, uint32_t by, const float* edge, float* out) const
    {
        uint32_t p[TICK]; run<TICK>(phase, by, p);
        float s[TICK], c[TICK], s3[TICK], c3[TICK], u1[TICK] = {}, u2[TICK] = {}, w1[TICK] = {}, w2[TICK] = {};
        for (int i = 0; i < TICK; ++i)
        {
            s[i] = cosine(p[i] - 0x40000000u); c[i] = 2.0f * cosine(p[i]);
            s3[i] = s[i] * (3.0f - 4.0f * s[i] * s[i]); c3[i] = c[i] * (c[i] * c[i] - 3.0f);     // 2 cos 3x from 2 cos x
        }
        for (int h = 7; h >= 0; --h)
        {
            const float a = part[h].v, d = part[h].d;
            for (int i = 0; i < TICK; ++i)
            {
                const float g = a + d * (float)(i + 1);
                const float u = g + c[i] * u1[i] - u2[i], w = g + c3[i] * w1[i] - w2[i];
                u2[i] = u1[i]; u1[i] = u; w2[i] = w1[i]; w1[i] = w;
            }
        }
        for (int i = 0; i < TICK; ++i) out[i] = s[i] * u1[i] + edge[i] * s3[i] * w1[i];
    }

    // One tick. Every loop below goes over the samples of the tick, so the compiler can do four at a time.
    void render(float* out, float dcCoef)
    {
        const Rom& R = rom();
        const int sh = R.shift[lv];
        uint32_t at[2 * TICK]; float y[2 * TICK], a[TICK], b[TICK], c[TICK], d[TICK];
        switch (engine)
        {
        case MORPH:
        {
            const float* T = R.at(W_SAW, lv);
            run<TICK>(ph[0], inc[0], at); read<TICK>(T, nullptr, nullptr, sh, at, out);
            x[0].fill(a); x[1].fill(b); x[2].fill(c); x[3].fill(d);
            for (int i = 0; i < TICK; ++i) at[i] += (uint32_t)(int32_t)(b[i] * 2147483520.0f) * 2u;
            read<TICK>(T, nullptr, nullptr, sh, at, y);
            for (int i = 0; i < TICK; ++i) out[i] = (out[i] + a[i] * y[i]) * d[i];
            run<TICK>(sub, inc[0] >> 1, at);
            for (int i = 0; i < TICK; ++i) out[i] += c[i] * sin32(at[i]);
            break;
        }
        case SWARM:
        {
            const float *A = R.at(tabA, lv), *B = R.at(tabB, lv);
            const bool two = x[0].any(0.002f);
            x[0].fill(a); x[1].fill(b); x[2].fill(c);
            for (int i = 0; i < TICK; ++i) d[i] = 0;
            for (int k = 1; k < 7; ++k)
            {
                run<TICK>(ph[k], inc[k], at); read<TICK>(A, B, two ? a : nullptr, sh, at, y);
                for (int i = 0; i < TICK; ++i) d[i] += y[i];
            }
            run<TICK>(ph[0], inc[0], at); read<TICK>(A, B, two ? a : nullptr, sh, at, y);
            for (int i = 0; i < TICK; ++i) out[i] = b[i] * y[i] + c[i] * d[i];
            break;
        }
        case PARTIALS:
        {
            const bool two = x[1].any(0.001f);
            x[0].fill(a); x[1].fill(b);
            for (int i = 0; i < TICK; ++i) a[i] *= -0.1111f;
            partials(ph[0], inc[0], a, out);
            if (two)
            {
                partials(ph[1], inc[1], a, y);
                for (int i = 0; i < TICK; ++i) out[i] = (out[i] + b[i] * y[i]) * (1.0f - 0.3f * b[i]);
            }
            else ph[1] += inc[1] * (uint32_t)TICK;
            for (Ramp& r : part) r.v += r.d * (float)TICK;
            break;
        }
        case TWIN:
        {
            // Half a cycle later than the saw's jump: every cycle begins at a zero crossing, so the synced copy can restart
            // there, and the window that ends each cycle at zero leaves no step behind.
            const bool hollow = x[1].any(0.0f), sync = x[3].any(0.0f), saw = x[0].any(0.0f);
            float ratio[TICK], tmp[TICK]; uint32_t q[TICK];
            x[0].fill(a); x[1].fill(b); x[2].fill(ratio); x[3].fill(d);
            for (int i = 0; i < TICK; ++i) out[i] = 0;
            for (int k = 0; k < 2; ++k)
            {
                const int l = k ? lv2 : lv, s2 = R.shift[l]; const float *S = R.at(W_SAW, l), *T = R.at(W_TRI, l);
                run<TICK>(ph[k], inc[k], at);
                for (int i = 0; i < TICK; ++i) q[i] = at[i] + 0x80000000u;
                read<TICK>(T, S, saw ? a : nullptr, s2, q, y);
                if (hollow)
                {
                    for (int i = 0; i < TICK; ++i) q[i] = at[i] + 0x80000000u + (uint32_t)(int32_t)((0.5f - 0.38f * b[i]) * 2147483520.0f) * 2u;
                    read<TICK>(T, S, saw ? a : nullptr, s2, q, tmp);
                    for (int i = 0; i < TICK; ++i) y[i] -= 0.8f * b[i] * tmp[i];
                }
                if (sync)
                {
                    for (int i = 0; i < TICK; ++i) q[i] = (uint32_t)((uint64_t)at[i] * (uint32_t)(ratio[i] * 65536.0f) >> 16) + 0x80000000u;
                    read<TICK>(T, S, saw ? a : nullptr, s2, q, tmp);
                    for (int i = 0; i < TICK; ++i)
                    {
                        const float left = (float)(int32_t)(~at[i] >> 8) * (1.0f / 16777216.0f);
                        y[i] += d[i] * (tmp[i] * std::min(1.0f, 5.0f * left) - y[i]);
                    }
                }
                for (int i = 0; i < TICK; ++i) out[i] += 0.62f * y[i];
            }
            break;
        }
        case FOLD:
        {
            const float *S = R.at(W_SAW, lv), *T = R.at(W_TRI, lv);
            const bool saw = x[1].any(0.0f);
            float t[2 * TICK];
            x[0].fill(a); x[1].fill(b); x[2].fill(c); x[3].fill(d);
            run<2 * TICK>(ph[0], inc[1], at); read<2 * TICK>(T, nullptr, nullptr, sh, at, t);
            for (int i = 0; i < 2 * TICK; ++i) { const float v = sin32(at[i]); y[i] = v + a[i >> 1] * (t[i] - v); }
            if (saw)                                                  // the saw upside down: rising, like the other two
            {
                for (int i = 0; i < 2 * TICK; ++i) at[i] += 0x80000000u;
                read<2 * TICK>(S, nullptr, nullptr, sh, at, t);
                for (int i = 0; i < 2 * TICK; ++i) y[i] -= b[i >> 1] * (t[i] + y[i]);
            }
            for (int i = 0; i < 2 * TICK; ++i) y[i] = 0.85f * sin32((uint32_t)(int32_t)((c[i >> 1] * y[i] + d[i >> 1]) * 268435456.0f) << 3);   // at most 4.8 half turns: fits
            half.run(y, out);
            break;
        }
        default:
        {
            const bool back = x[1].any(0.0f);
            float m[2 * TICK];
            x[0].fill(a); x[1].fill(b);
            run<2 * TICK>(ph[1], inc[1], at);
            if (back) for (int i = 0; i < TICK; ++i)                  // two at a time, from the mean of the four before them (or it would hunt)
            {
                const uint32_t f = (uint32_t)(int32_t)(b[i] * (fb1 + fb2) * 536870912.0f);
                m[2 * i] = sin32(at[2 * i] + f); m[2 * i + 1] = sin32(at[2 * i + 1] + f);
                fb2 = fb1; fb1 = m[2 * i] + m[2 * i + 1];
            }
            else
            {
                for (int i = 0; i < 2 * TICK; ++i) m[i] = sin32(at[i]);
                fb1 = m[2 * TICK - 1] + m[2 * TICK - 2]; fb2 = m[2 * TICK - 3] + m[2 * TICK - 4];
            }
            run<2 * TICK>(ph[0], inc[0], at);
            for (int i = 0; i < 2 * TICK; ++i) y[i] = 0.8f * sin32(at[i] + ((uint32_t)(int32_t)(a[i >> 1] * m[i] * 536870912.0f) << 2));   // at most 3.2 half turns: fits
            half.run(y, out);
            break;
        }
        }
        fd.fill(a);
        for (int i = 0; i < TICK; ++i) { const float v = out[i] - dc; dc += dcCoef * v; out[i] = v * a[i]; }
    }
};

} // namespace gm
