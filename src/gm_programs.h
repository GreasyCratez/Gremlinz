// Gremlinz: thirty programs, Init first. Written from scratch; nothing is taken from a factory bank.
// SPDX-License-Identifier: MIT
#pragma once
#include "gm_params.h"
#include <utility>

namespace gm {

struct Setting { int param; float v; };
struct Prog { const char* name; std::vector<Setting> set; };
inline int cell(int src, int col) { return CELL + src * kColumns + col; }     // columns: 0 pitch, 1 wave, 2 timbre, 3 cutoff, 4..12 slots

inline std::vector<Prog> programs()
{
    enum { PITCH, WAVE, TIMB, CUT, S1, S2, S3 };
    return {
        {"Init", {{VOLUME, 78}}},
        {"Moss Bass", {{A_TYPE, 0}, {A_LEVEL, 118}, {A_WAVE, 30}, {A_TIMBRE, 52}, {A_SHAPE, 80}, {A_TUNE, 48}, {B_TYPE, 0}, {B_WAVE, 64}, {B_TUNE, 48}, {B_FINE, 9}, {B_LEVEL, 84},
            {CUTOFF, 52}, {RESO, 48}, {F_ENV, 84}, {V_FILTER, 60}, {DECAY, 58}, {SUSTAIN, 60}, {RELEASE, 24}, {V_MODE, 1}, {LEGATO, 1}, {GLIDE, 38}, {GLIDE_MODE, 3},
            {cell(SRC_KEY, CUT), 25}, {M1_TO, D_CUTOFF}, {M1_AMT, 45}, {M2_TO, D_ATIMBRE}, {M2_AMT, 60}, {VOLUME, 100}}},
        {"Swarm Pad", {{A_TYPE, 1}, {A_WAVE, 4}, {A_TIMBRE, 72}, {A_SHAPE, 104}, {A_LEVEL, 92}, {B_TYPE, 2}, {B_WAVE, 40}, {B_TIMBRE, 30}, {B_SHAPE, 80}, {B_LEVEL, 60}, {B_TUNE, 48},
            {CUTOFF, 74}, {RESO, 22}, {F_ENV, 74}, {ATTACK, 92}, {DECAY, 90}, {SUSTAIN, 104}, {RELEASE, 88}, {L1_RATE, 48}, {L1_WAVE, 1}, {cell(SRC_LFO1, CUT), 6},
            {SPREAD, 70}, {cell(SRC_PRESS, CUT), 20}, {M1_TO, D_CUTOFF}, {M1_AMT, 35}, {M2_TO, D_ATIMBRE}, {M2_AMT, 50}, {VOLUME, 74}}},
        {"Glass Keys", {{A_TYPE, 6}, {A_WAVE, 77}, {A_TIMBRE, 38}, {A_SHAPE, 0}, {B_TYPE, 2}, {B_WAVE, 18}, {B_LEVEL, 54}, {B_FINE, 5}, {CUTOFF, 104}, {RESO, 8}, {V_FILTER, 80},
            {DECAY, 84}, {SUSTAIN, 26}, {RELEASE, 66}, {V_LOUD, 80}, {SLOT_TO, D_BTIMBRE}, {cell(SRC_ENV, TIMB), 26}, {cell(SRC_ENV, S1), 30}, {SPREAD, 40},
            {M1_TO, D_ATIMBRE}, {M1_AMT, 50}, {M2_TO, D_AWAVE}, {M2_AMT, 40}, {VOLUME, 100}}},
        {"Chewed Lead", {{A_TYPE, 5}, {A_LEVEL, 116}, {A_WAVE, 40}, {A_TIMBRE, 58}, {A_SHAPE, 20}, {B_TYPE, 4}, {B_WAVE, 64}, {B_TIMBRE, 96}, {B_SHAPE, 90}, {B_LEVEL, 88}, {CUTOFF, 84}, {RESO, 40}, {F_ENV, 78},
            {ATTACK, 10}, {DECAY, 70}, {SUSTAIN, 100}, {RELEASE, 44}, {V_MODE, 1}, {LEGATO, 1}, {GLIDE, 46}, {VIB_DEPTH, 35},
            {SLOT_TO, D_BTIMBRE}, {cell(SRC_CYCLE, S1), 30}, {C_MODE, 2}, {RISE, 78}, {FALL, 72}, {M1_TO, D_ATIMBRE}, {M1_AMT, 60}, {M2_TO, D_BTIMBRE}, {M2_AMT, 30}, {VOLUME, 94}}},
        {"Hollow Pluck", {{A_TYPE, 0}, {A_WAVE, 4}, {A_TIMBRE, 40}, {A_SHAPE, 20}, {B_TYPE, 6}, {B_WAVE, 60}, {B_TIMBRE, 34}, {B_LEVEL, 48}, {CUTOFF, 46}, {RESO, 66}, {F_ENV, 96}, {V_FILTER, 70},
            {DECAY, 84}, {SUSTAIN, 0}, {RELEASE, 60}, {D_CURVE, 1}, {cell(SRC_KEY, CUT), 40}, {SPREAD, 60}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_DECAY}, {M2_AMT, 30}, {VOLUME, 100}}},
        {"Bog Crawl", {{A_TYPE, 4}, {A_WAVE, 70}, {A_TIMBRE, 30}, {A_SHAPE, 100}, {B_TYPE, 1}, {B_WAVE, 42}, {B_TIMBRE, 60}, {B_SHAPE, 90}, {B_LEVEL, 60}, {B_TUNE, 48}, {CUTOFF, 58}, {RESO, 72},
            {DECAY, 90}, {SUSTAIN, 110}, {RELEASE, 72}, {L1_WAVE, 8}, {L1_SYNC, 2}, {L1_RATE, 57}, {L1_RETRIG, 0}, {S1_LEN, 8},
            {S1_AMP, 60}, {S1_AMP + 1, -20}, {S1_AMP + 2, 30}, {S1_AMP + 3, 80}, {S1_AMP + 4, -40}, {S1_AMP + 5, 50}, {S1_AMP + 6, 0}, {S1_AMP + 7, 100}, {S1_SLOPE + 3, 2}, {S1_SLOPE + 7, 2},
            {cell(SRC_LFO1, CUT), 22}, {C_MODE, 1}, {RISE, 90}, {FALL, 80}, {cell(SRC_CYCLE, TIMB), 30}, {SPREAD, 50}, {M1_TO, D_L1AMT}, {M1_AMT, -100}, {M2_TO, D_RESO}, {M2_AMT, 30}, {VOLUME, 69}}},
        {"Six Eyes", {{A_TYPE, 0}, {A_WAVE, 96}, {A_TIMBRE, 44}, {B_TYPE, 0}, {B_WAVE, 40}, {B_TIMBRE, 64}, {B_LEVEL, 84}, {B_TUNE, 80}, {CUTOFF, 80}, {RESO, 30}, {F_ENV, 80}, {ATTACK, 20}, {DECAY, 76}, {SUSTAIN, 90},
            {RELEASE, 56}, {V_MODE, 2}, {UNI_COUNT, 3}, {UNI_SPREAD, 0.22f}, {SPREAD, 90}, {GLIDE, 30}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_USPREAD}, {M2_AMT, 100}, {VOLUME, 68}}},
        // ---- basses
        {"Sub Floor", {{A_TYPE, 2}, {A_WAVE, 0}, {A_TIMBRE, 0}, {A_TUNE, 48}, {A_LEVEL, 112}, {B_TYPE, 0}, {B_WAVE, 64}, {B_TIMBRE, 64}, {B_TUNE, 48}, {B_LEVEL, 34},
            {CUTOFF, 50}, {RESO, 6}, {DECAY, 60}, {SUSTAIN, 112}, {RELEASE, 28}, {V_MODE, 1}, {M1_TO, D_CUTOFF}, {M1_AMT, 50}, {M2_TO, D_BLEVEL}, {M2_AMT, 50}, {VOLUME, 100}}},
        {"Rubber Bass", {{A_TYPE, 6}, {A_WAVE, 8}, {A_TIMBRE, 46}, {A_TUNE, 48}, {B_TYPE, 0}, {B_WAVE, 0}, {B_TUNE, 48}, {B_LEVEL, 60}, {A_LEVEL, 120}, {CUTOFF, 62}, {RESO, 30}, {F_ENV, 90},
            {DECAY, 62}, {SUSTAIN, 60}, {RELEASE, 26}, {V_MODE, 1}, {cell(SRC_ENV, TIMB), 30}, {M1_TO, D_ATIMBRE}, {M1_AMT, 50}, {M2_TO, D_DECAY}, {M2_AMT, 40}, {VOLUME, 100}}},
        {"Acid Drip", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 10}, {A_TUNE, 48}, {A_LEVEL, 127}, {CUTOFF, 40}, {RESO, 100}, {F_ENV, 104}, {V_FILTER, 80}, {DECAY, 56}, {SUSTAIN, 40},
            {RELEASE, 22}, {D_CURVE, 1}, {V_MODE, 1}, {LEGATO, 1}, {GLIDE, 44}, {GLIDE_MODE, 3}, {M1_TO, D_CUTOFF}, {M1_AMT, 50}, {M2_TO, D_DECAY}, {M2_AMT, 45}, {VOLUME, 100}}},
        {"Twin Growl", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 64}, {A_TUNE, 48}, {A_FINE, -11}, {B_TYPE, 0}, {B_WAVE, 64}, {B_TIMBRE, 64}, {B_TUNE, 48}, {B_FINE, 12}, {B_LEVEL, 100},
            {CUTOFF, 58}, {RESO, 36}, {F_ENV, 72}, {SUSTAIN, 110}, {RELEASE, 34}, {V_MODE, 1}, {L1_RATE, 46}, {cell(SRC_LFO1, CUT), 7},
            {M1_TO, D_CUTOFF}, {M1_AMT, 45}, {M2_TO, D_RESO}, {M2_AMT, 40}, {VOLUME, 85}}},
        // ---- leads
        {"Bright Lead", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 50}, {B_TYPE, 0}, {B_WAVE, 20}, {B_TIMBRE, 64}, {B_TUNE, 80}, {B_LEVEL, 58}, {CUTOFF, 92}, {RESO, 24}, {F_ENV, 74},
            {DECAY, 66}, {SUSTAIN, 104}, {RELEASE, 38}, {V_MODE, 1}, {GLIDE, 24}, {VIB_DEPTH, 30}, {M1_TO, D_CUTOFF}, {M1_AMT, 35}, {M2_TO, D_BLEVEL}, {M2_AMT, 40}, {VOLUME, 98}}},
        {"Sync Snarl", {{A_TYPE, 4}, {A_WAVE, 64}, {A_TIMBRE, 82}, {A_SHAPE, 127}, {CUTOFF, 100}, {RESO, 18}, {DECAY, 82}, {SUSTAIN, 100}, {RELEASE, 36}, {V_MODE, 1}, {LEGATO, 1},
            {GLIDE, 32}, {cell(SRC_ENV, TIMB), 34}, {M1_TO, D_ATIMBRE}, {M1_AMT, 45}, {M2_TO, D_CUTOFF}, {M2_AMT, -45}, {VOLUME, 100}}},
        {"Reed Flute", {{A_TYPE, 2}, {A_WAVE, 18}, {A_TIMBRE, 8}, {B_TYPE, 5}, {B_WAVE, 20}, {B_LEVEL, 30}, {CUTOFF, 82}, {ATTACK, 46}, {DECAY, 60}, {SUSTAIN, 108}, {RELEASE, 40},
            {V_MODE, 1}, {LEGATO, 1}, {VIB_DEPTH, 25}, {L1_RATE, 72}, {cell(SRC_LFO1, PITCH), 3}, {M1_TO, D_CUTOFF}, {M1_AMT, 30}, {M2_TO, D_ATTACK}, {M2_AMT, 40}, {VOLUME, 100}}},
        {"Tin Whistler", {{A_TYPE, 0}, {A_WAVE, 0}, {A_TIMBRE, 64}, {A_TUNE, 80}, {CUTOFF, 96}, {RESO, 10}, {ATTACK, 18}, {SUSTAIN, 110}, {RELEASE, 32}, {V_MODE, 1}, {GLIDE, 52},
            {VIB_DEPTH, 40}, {M1_TO, D_ATIMBRE}, {M1_AMT, 40}, {M2_TO, D_CUTOFF}, {M2_AMT, -40}, {VOLUME, 86}}},
        // ---- strings, choir, brass
        {"Warm Strings", {{A_TYPE, 1}, {A_WAVE, 0}, {A_TIMBRE, 58}, {A_SHAPE, 110}, {B_TYPE, 1}, {B_WAVE, 0}, {B_TIMBRE, 48}, {B_SHAPE, 100}, {B_TUNE, 80}, {B_LEVEL, 52},
            {CUTOFF, 82}, {RESO, 6}, {ATTACK, 80}, {DECAY, 80}, {SUSTAIN, 112}, {RELEASE, 70}, {SPREAD, 80}, {M1_TO, D_CUTOFF}, {M1_AMT, 35}, {M2_TO, D_ATTACK}, {M2_AMT, -60}, {VOLUME, 80}}},
        {"Cave Choir", {{A_TYPE, 2}, {A_WAVE, 90}, {A_TIMBRE, 12}, {A_SHAPE, 112}, {B_TYPE, 2}, {B_WAVE, 72}, {B_SHAPE, 100}, {B_FINE, 8}, {B_LEVEL, 70}, {CUTOFF, 72}, {RESO, 30},
            {ATTACK, 86}, {SUSTAIN, 114}, {RELEASE, 84}, {L1_RATE, 40}, {cell(SRC_LFO1, WAVE), 8}, {SPREAD, 90}, {M1_TO, D_AWAVE}, {M1_AMT, 25}, {M2_TO, D_CUTOFF}, {M2_AMT, 35}, {VOLUME, 76}}},
        {"Brass Stab", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 30}, {B_TYPE, 0}, {B_WAVE, 64}, {B_TIMBRE, 64}, {B_FINE, 10}, {B_LEVEL, 92}, {CUTOFF, 56}, {RESO, 18}, {F_ENV, 96},
            {V_FILTER, 60}, {ATTACK, 30}, {DECAY, 62}, {SUSTAIN, 56}, {RELEASE, 30}, {SPREAD, 40}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_ATTACK}, {M2_AMT, 40}, {VOLUME, 88}}},
        {"Slow Horns", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 50}, {B_TYPE, 5}, {B_WAVE, 64}, {B_TIMBRE, 20}, {B_TUNE, 48}, {B_LEVEL, 60}, {CUTOFF, 52}, {RESO, 12}, {F_ENV, 92},
            {ATTACK, 70}, {DECAY, 78}, {SUSTAIN, 92}, {RELEASE, 46}, {SPREAD, 50}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_BTIMBRE}, {M2_AMT, 40}, {VOLUME, 88}}},
        // ---- keys and plucks
        {"Tine Piano", {{A_TYPE, 6}, {A_WAVE, 25}, {A_TIMBRE, 30}, {B_TYPE, 6}, {B_WAVE, 110}, {B_TIMBRE, 22}, {B_LEVEL, 24}, {CUTOFF, 100}, {V_FILTER, 50}, {DECAY, 86}, {SUSTAIN, 8},
            {RELEASE, 46}, {V_LOUD, 80}, {cell(SRC_ENV, TIMB), 18}, {SPREAD, 40}, {M1_TO, D_ATIMBRE}, {M1_AMT, 40}, {M2_TO, D_BLEVEL}, {M2_AMT, 40}, {VOLUME, 100}}},
        {"Pipe Organ", {{A_TYPE, 2}, {A_WAVE, 54}, {A_TIMBRE, 24}, {A_SHAPE, 60}, {B_TYPE, 2}, {B_WAVE, 18}, {B_TUNE, 80}, {B_LEVEL, 56}, {SUSTAIN, 127}, {RELEASE, 18}, {V_LOUD, 10},
            {SPREAD, 40}, {M1_TO, D_AWAVE}, {M1_AMT, 40}, {M2_TO, D_BLEVEL}, {M2_AMT, 40}, {VOLUME, 72}}},
        {"Bell Toll", {{A_TYPE, 6}, {A_WAVE, 68}, {A_TIMBRE, 52}, {B_TYPE, 2}, {B_WAVE, 0}, {B_TUNE, 80}, {B_LEVEL, 44}, {DECAY, 96}, {SUSTAIN, 0}, {RELEASE, 90}, {V_LOUD, 70},
            {cell(SRC_ENV, TIMB), 20}, {SPREAD, 60}, {M1_TO, D_ATIMBRE}, {M1_AMT, 40}, {M2_TO, D_DECAY}, {M2_AMT, 25}, {VOLUME, 90}}},
        {"Wire Pluck", {{A_TYPE, 4}, {A_WAVE, 68}, {A_TIMBRE, 20}, {A_SHAPE, 100}, {CUTOFF, 58}, {RESO, 30}, {F_ENV, 100}, {V_FILTER, 60}, {DECAY, 70}, {SUSTAIN, 0}, {RELEASE, 48},
            {D_CURVE, 1}, {cell(SRC_KEY, CUT), 30}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_DECAY}, {M2_AMT, 40}, {VOLUME, 100}}},
        {"Wood Knock", {{A_TYPE, 6}, {A_WAVE, 59}, {A_TIMBRE, 14}, {B_TYPE, 2}, {B_WAVE, 0}, {B_LEVEL, 70}, {CUTOFF, 92}, {DECAY, 68}, {SUSTAIN, 0}, {RELEASE, 54}, {D_CURVE, 1},
            {V_LOUD, 75}, {cell(SRC_ENV, TIMB), 34}, {M1_TO, D_ATIMBRE}, {M1_AMT, 35}, {M2_TO, D_DECAY}, {M2_AMT, 40}, {VOLUME, 100}}},
        // ---- chord, rhythm, effects
        {"Fifth Stab", {{A_TYPE, 1}, {A_WAVE, 0}, {A_TIMBRE, 40}, {A_SHAPE, 90}, {B_TYPE, 0}, {B_WAVE, 64}, {B_TIMBRE, 64}, {B_TUNE, 73}, {B_LEVEL, 86}, {CUTOFF, 64}, {RESO, 34},
            {F_ENV, 94}, {DECAY, 64}, {SUSTAIN, 20}, {RELEASE, 50}, {SPREAD, 60}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_DECAY}, {M2_AMT, 40}, {VOLUME, 90}}},
        {"Step Chomp", {{A_TYPE, 5}, {A_WAVE, 100}, {A_TIMBRE, 40}, {A_TUNE, 48}, {CUTOFF, 48}, {RESO, 62}, {SUSTAIN, 127}, {RELEASE, 30}, {L1_WAVE, 8}, {L1_SYNC, 2}, {L1_RATE, 71},
            {L1_RETRIG, 1}, {S1_LEN, 8}, {S1_AMP, 100}, {S1_AMP + 1, -40}, {S1_AMP + 2, 40}, {S1_AMP + 3, -40}, {S1_AMP + 4, 80}, {S1_AMP + 5, 0}, {S1_AMP + 6, 60}, {S1_AMP + 7, -20},
            {S1_SLOPE, 2}, {S1_SLOPE + 2, 2}, {S1_SLOPE + 4, 2}, {S1_SLOPE + 6, 2}, {cell(SRC_LFO1, CUT), 30}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_L1AMT}, {M2_AMT, -100}, {VOLUME, 64}}},
        {"Rising Murk", {{A_TYPE, 1}, {A_WAVE, 0}, {A_TIMBRE, 80}, {A_SHAPE, 110}, {B_TYPE, 5}, {B_WAVE, 40}, {B_TIMBRE, 50}, {B_TUNE, 48}, {B_LEVEL, 60}, {CUTOFF, 30}, {RESO, 70},
            {ATTACK, 60}, {SUSTAIN, 127}, {RELEASE, 80}, {C_MODE, 0}, {RISE, 96}, {HOLD, 127}, {cell(SRC_CYCLE, CUT), 55}, {cell(SRC_CYCLE, PITCH), 20}, {SPREAD, 80},
            {M1_TO, D_CUTOFF}, {M1_AMT, 35}, {M2_TO, D_RESO}, {M2_AMT, 30}, {VOLUME, 68}}},
        {"Night Gale", {{A_TYPE, 1}, {A_WAVE, 0}, {A_TIMBRE, 127}, {A_SHAPE, 127}, {F_TYPE, 1}, {CUTOFF, 76}, {RESO, 104}, {ATTACK, 78}, {SUSTAIN, 127}, {RELEASE, 86},
            {L1_WAVE, 5}, {L1_RATE, 62}, {cell(SRC_LFO1, CUT), 24}, {cell(SRC_LFO1, PITCH), 8}, {SPREAD, 100}, {M1_TO, D_CUTOFF}, {M1_AMT, 40}, {M2_TO, D_L1RATE}, {M2_AMT, 40}, {VOLUME, 58}}},
        {"Falling Zap", {{A_TYPE, 0}, {A_WAVE, 64}, {A_TIMBRE, 64}, {CUTOFF, 88}, {RESO, 56}, {DECAY, 68}, {SUSTAIN, 0}, {RELEASE, 50}, {cell(SRC_ENV, PITCH), 45},
            {cell(SRC_ENV, CUT), 20}, {M1_TO, D_DECAY}, {M1_AMT, 40}, {M2_TO, D_CUTOFF}, {M2_AMT, -40}, {VOLUME, 100}}},
    };
}

} // namespace gm
