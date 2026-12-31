// Gremlinz: every curve from a knob (0..127) to a value, in one place, so that a calibration against recordings of the real
// synth changes one file. Documented by the maker: the ranges of cutoff (about 20 Hz to 20 kHz), LFO rate (0.015 to 100 Hz)
// and tune (-48 to +48 semitones). Everything else, and the course of every curve, is our estimate until measured.
// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace gm {

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }   // NaN comes out as hi
inline float sat(float x) { return clampf(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + t * (b - a); }

// 2^x within 0.03 cent for -30 < x < 30
inline float exp2f_(float x)
{
    x = clampf(x, -30.0f, 30.0f);
    const float fl = std::floor(x), f = x - fl;
    const float m = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.00015403f)))));
    union { uint32_t i; float f; } u;
    u.i = (uint32_t)((int)fl + 127) << 23;
    return u.f * m;
}

inline float bipolar(float v) { return v < 64.0f ? (v - 64.0f) / 64.0f : (v - 64.0f) / 63.0f; }      // 0 = -1, 64 = 0, 127 = +1
inline int tuneSemis(int v) { return v >= 127 ? 48 : (int)std::floor((float)v * 96.0f / 128.0f - 48.0f + 0.5f); }
constexpr float kCutLow = 15.4868f, kCutSpan = 119.5894f;                                            // 20 Hz as a note; x1000 in semitones
inline float cutoffHz(float v) { return 20.0f * std::pow(1000.0f, v / 127.0f); }
inline float lfoHz(float u) { return 0.015f * exp2f_(12.7028f * u); }                                // u = v / 127
inline float attackSec(float u) { return 0.0005f * exp2f_(14.2877f * u); }                           // 0.5 ms to 10 s
inline float fallSec(float u) { return 0.002f * exp2f_(13.2877f * u); }                              // 2 ms to 20 s
inline float glideSec(float u) { return u <= 0.0f ? 0.0f : 0.005f * exp2f_(9.9658f * u); }           // 5 ms to 5 s
inline float levelGain(float u) { u = u * 1.27f; return u * u; }                                     // 100 = 1, 127 = 1.6 (into the filter's knee)
inline float damping(float u)                                                                        // 2 = none ... 0 rings ... below 0 sings
{
    const float r = 1.0f - u, soft = r * std::sqrt(r), top = u > 0.88f ? (u - 0.88f) / 0.12f : 0.0f;
    return 2.0f * soft - 0.12f * top;
}
// A stage of the cycling envelope: s = 0.5 is straight, below bends early, above bends late.
inline float bendK(float s) { return exp2f_((s - 0.5f) * 9.0f); }
inline float bend(float p, float k) { return p / (p + k * (1.0f - p) + 1e-9f); }

// ---- divisions, in quarter notes, slowest first
struct Division { float beats; const char* name; };
struct Divisions { const Division* d; int n; };
inline Divisions divisions(int kind)                                                                 // 1 all, 2 straight, 3 triplet, 4 dotted
{
    static const Division S[] = {{48, "12 bars"}, {32, "8 bars"}, {16, "4 bars"}, {8, "2 bars"}, {4, "1 bar"}, {2, "1/2"}, {1, "1/4"}, {.5f, "1/8"}, {.25f, "1/16"}, {.125f, "1/32"}};
    static const Division T[] = {{8 / 3.f, "1/1T"}, {4 / 3.f, "1/2T"}, {2 / 3.f, "1/4T"}, {1 / 3.f, "1/8T"}, {1 / 6.f, "1/16T"}, {1 / 12.f, "1/32T"}};
    static const Division D[] = {{6, "1/1D"}, {3, "1/2D"}, {1.5f, "1/4D"}, {.75f, "1/8D"}, {.375f, "1/16D"}, {.1875f, "1/32D"}};
    static const Division A[] = {{48, "12 bars"}, {32, "8 bars"}, {16, "4 bars"}, {8, "2 bars"}, {6, "1/1D"}, {4, "1 bar"}, {3, "1/2D"}, {8 / 3.f, "1/1T"}, {2, "1/2"},
        {1.5f, "1/4D"}, {4 / 3.f, "1/2T"}, {1, "1/4"}, {.75f, "1/8D"}, {2 / 3.f, "1/4T"}, {.5f, "1/8"}, {.375f, "1/16D"}, {1 / 3.f, "1/8T"}, {.25f, "1/16"},
        {.1875f, "1/32D"}, {1 / 6.f, "1/16T"}, {.125f, "1/32"}, {1 / 12.f, "1/32T"}};
    switch (kind) { case 2: return {S, 10}; case 3: return {T, 6}; case 4: return {D, 6}; default: return {A, 22}; }
}
inline const Division& division(int kind, float u)
{
    const Divisions l = divisions(kind);
    int i = (int)(sat(u) * (float)(l.n - 1) + 0.5f);
    return l.d[i < l.n ? i : l.n - 1];
}

} // namespace gm
