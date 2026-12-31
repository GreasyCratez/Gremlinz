// Gremlinz: the parameter list. Order and ids are the ones of docs/DESIGN.md section (b); tests/check_map.py compares the two.
// "Shared" controls hold 0..127, exactly what the synth receives; the engine maps from them (gm_curves.h).
// SPDX-License-Identifier: MIT
#pragma once
#include "mpc_plugin.h"
#include <cstdint>
#include <string>
#include <vector>

namespace gm {

constexpr int kSources = 7, kColumns = 13, kSlots = 9, kDests = 53, kTypesA = 23, kTypesB = 21;

enum Id : int {
    VOLUME, SOUND,
    A_TYPE, A_TUNE, A_FINE, A_QUANT, A_WAVE, A_TIMBRE, A_SHAPE, A_LEVEL,
    B_TYPE, B_TUNE, B_FINE, B_QUANT, B_WAVE, B_TIMBRE, B_SHAPE, B_LEVEL,
    TABLE, SAMPLE,
    F_TYPE, CUTOFF, RESO, F_ENV, V_FILTER, F_FM,
    ATTACK, DECAY, SUSTAIN, RELEASE, A_CURVE, D_CURVE, R_CURVE, V_LOUD, V_TIME, E_RETRIG,
    C_MODE, RISE, FALL, HOLD, RISE_SH, FALL_SH, C_ORDER, C_RETRIG, C_SYNC,
    L1_WAVE, L1_RATE, L1_SYNC, L1_RETRIG, L2_WAVE, L2_RATE, L2_SYNC, L2_RETRIG,
    S1_LEN, S1_AMP, S1_SLOPE = S1_AMP + 16,
    S2_LEN = S1_SLOPE + 16, S2_AMP, S2_SLOPE = S2_AMP + 16,
    VIB_RATE = S2_SLOPE + 16, VIB_DEPTH,
    V_MODE, UNI_COUNT, UNI_SPREAD, UNI_KEYS, LEGATO, ORDER, STEAL, FREE_RUN,
    GLIDE, GLIDE_MODE, BEND, SPREAD, PRESS_SRC, KEY_SRC,
    WHEEL, PEDAL,
    MACRO1, M1_TO, M1_AMT = M1_TO + 4, MACRO2 = M1_AMT + 4, M2_TO, M2_AMT = M2_TO + 4,
    SLOT_TO = M2_AMT + 4, CELL = SLOT_TO + kSlots,
    FX1 = CELL + kSources * kColumns, FX2 = FX1 + 5, FX3 = FX2 + 5, FX_ROUTE = FX3 + 5,
    ARP_ON, ARP_MODE, ARP_OCT, ARP_RATE, GATE, SWING, SPICE, DICE,
    PRESET, PRESET_SEND, LK_KEYS, LK_CHANNEL, LK_OUTPUT, LK_NOTES, LK_FOLLOW, LK_RECALL, LK_CLOCK, LK_PROGRAMS, LK_TYPES,
    LK_SENDALL, LK_RESEND, LK_PANIC, ALIGN,
    W_SRC, W_CELL, W_SLOT = W_CELL + kColumns, W_DEST, W_LFO, W_STEP, W_AMP, W_SLOPE, W_PENX, W_PENY,
    OPEN_LIST, IMP_FILE, IMP_LOAD,
    D_LINK, D_LOAD, D_LEVEL, D_POS, D_A, D_B = D_A + 24, D_M = D_B + 24,
    W_POINT = D_M + 24, W_AMOUNT, W_ZERO, COUNT            // 0.3.0: the crosspoint chosen on MATRIX, its amount, back to zero
};
static_assert(COUNT == 398 && W_POINT == 395 && PRESET == 279 && D_LINK == 319 && CELL == 164, "the list of DESIGN.md (b)");
constexpr int kProgramParams = PRESET;               // built-in programs hold everything before the link settings
inline int fx(int slot, int what) { return FX1 + slot * 5 + what; }   // what: 0 type, 1 mode, 2 time, 3 intensity, 4 amount

// ---- the 42 shared controls and their CC numbers (docs/midi-map.json; checked by tests/check_map.py)
struct Control { int param; int cc; const char* key; };
constexpr int kControls = 42;
constexpr Control kControl[kControls] = {
    {A_TUNE, 70, "osc1_tune"}, {A_WAVE, 14, "osc1_wave"}, {A_TIMBRE, 15, "osc1_timbre"}, {A_SHAPE, 16, "osc1_shape"}, {A_LEVEL, 17, "osc1_volume"},
    {B_TUNE, 73, "osc2_tune"}, {B_WAVE, 18, "osc2_wave"}, {B_TIMBRE, 19, "osc2_timbre"}, {B_SHAPE, 20, "osc2_shape"}, {B_LEVEL, 21, "osc2_volume"},
    {CUTOFF, 74, "cutoff"}, {RESO, 71, "resonance"}, {F_ENV, 24, "vcf_env"}, {V_FILTER, 94, "velo_vcf"}, {F_FM, 79, "filter_fm"},
    {ATTACK, 80, "env_attack"}, {DECAY, 81, "env_decay"}, {SUSTAIN, 82, "env_sustain"}, {RELEASE, 83, "env_release"},
    {RISE, 76, "cyc_rise"}, {FALL, 77, "cyc_fall"}, {HOLD, 78, "cyc_hold"}, {RISE_SH, 68, "cyc_rise_shape"}, {FALL_SH, 69, "cyc_fall_shape"},
    {L1_RATE, 85, "lfo1_rate"}, {L2_RATE, 87, "lfo2_rate"}, {GLIDE, 5, "glide"},
    {WHEEL, 1, "mod_wheel"}, {PEDAL, 64, "sustain"}, {MACRO1, 117, "macro1"}, {MACRO2, 118, "macro2"},
    {FX1 + 2, 22, "fx1_time"}, {FX1 + 3, 23, "fx1_intensity"}, {FX1 + 4, 25, "fx1_amount"},
    {FX2 + 2, 26, "fx2_time"}, {FX2 + 3, 27, "fx2_intensity"}, {FX2 + 4, 28, "fx2_amount"},
    {FX3 + 2, 29, "fx3_time"}, {FX3 + 3, 30, "fx3_intensity"}, {FX3 + 4, 31, "fx3_amount"},
    {GATE, 115, "seq_gate"}, {SPICE, 116, "seq_spice"},
};
constexpr int controlOf(int param)
{
    for (int i = 0; i < kControls; ++i) if (kControl[i].param == param) return i;
    return -1;
}
constexpr int kC_FilterFm = controlOf(F_FM), kC_Wheel = controlOf(WHEEL), kC_Pedal = controlOf(PEDAL),
              kC_Macro1 = controlOf(MACRO1), kC_Macro2 = controlOf(MACRO2);

// ---- lists
enum Sound { INSIDE, HARDWARE, BOTH };
inline const std::vector<std::string>& typesA()
{
    static const std::vector<std::string> v = {"Morph", "Swarm", "Partials", "String", "Twin", "Fold", "Pair FM", "Vowel", "Talk", "Struck",
        "Dust", "Growl", "Rough Saw", "Bent", "Tables", "Tape", "Cloud", "Hits", "Still", "Scan", "Motes", "Lick", "Chop"};
    return v;
}
inline const std::vector<std::string>& typesB()
{
    static const std::vector<std::string> v = {"Morph", "Swarm", "Partials", "String", "Twin", "Fold", "Pair FM", "Vowel", "Chord", "Talk",
        "Struck", "Dust", "Growl", "Rough Saw", "Bent", "Cross", "Multi", "Surgeon", "Comb", "Phase", "Wreck"};
    return v;
}
// The engines built so far, and which one plays for each name. An own engine is marked by its name matching the engine's.
enum OscKind { MORPH, SWARM, PARTIALS, TWIN, FOLD, PAIR, kEngines };
inline const char* engineName(int e) { static const char* n[kEngines] = {"Morph", "Swarm", "Partials", "Twin", "Fold", "Pair FM"}; return n[e]; }
constexpr uint8_t kEngineA[kTypesA] = {MORPH, SWARM, PARTIALS, PARTIALS, TWIN, FOLD, PAIR, PARTIALS, FOLD, PAIR, SWARM, FOLD, SWARM, TWIN,
                                       MORPH, MORPH, SWARM, PAIR, PARTIALS, MORPH, SWARM, TWIN, MORPH};
constexpr uint8_t kEngineB[kTypesB] = {MORPH, SWARM, PARTIALS, PARTIALS, TWIN, FOLD, PAIR, PARTIALS, SWARM, FOLD, PAIR, SWARM, FOLD, SWARM, TWIN,
                                       PAIR, MORPH, TWIN, SWARM, PARTIALS, FOLD};

enum Dest { D_NONE, D_GLIDE, D_ATYPE, D_AWAVE, D_ATIMBRE, D_ASHAPE, D_ALEVEL, D_BTYPE, D_BWAVE, D_BTIMBRE, D_BSHAPE, D_BLEVEL,
            D_PITCHA, D_PITCHB, D_CUTOFF, D_RESO, D_FENV, D_LOUD, D_FX, D_ATTACK = D_FX + 9, D_DECAY, D_SUSTAIN, D_RELEASE,
            D_RISE, D_FALL, D_HOLD, D_CYCLE, D_L1RATE, D_L1WAVE, D_L1AMT, D_L2RATE, D_L2WAVE, D_L2AMT, D_MACRO1, D_MACRO2,
            D_USPREAD, D_VIBRATE, D_VIBAMT, D_ROW, D_COUNT = D_ROW + kSources, D_PITCH = D_COUNT /* both; the fixed column */, D_ALL };
static_assert(D_COUNT == kDests, "53 destinations");
inline const std::vector<std::string>& dests()
{
    static const std::vector<std::string> v = {"None", "Glide", "A Type", "A Wave", "A Timbre", "A Shape", "A Level", "B Type", "B Wave", "B Timbre",
        "B Shape", "B Level", "Pitch A", "Pitch B", "Cutoff", "Resonance", "Filter Env", "Loudness", "FX1 Time", "FX1 Intens", "FX1 Amount",
        "FX2 Time", "FX2 Intens", "FX2 Amount", "FX3 Time", "FX3 Intens", "FX3 Amount", "Attack", "Decay", "Sustain", "Release", "Rise", "Fall", "Hold",
        "Cycle Amt", "LFO1 Rate", "LFO1 Wave", "LFO1 Amt", "LFO2 Rate", "LFO2 Wave", "LFO2 Amt", "Macro 1", "Macro 2", "Uni Spread",
        "Vib Rate", "Vib Amount", "Cycle Row", "Env Row", "LFO1 Row", "LFO2 Row", "Press Row", "Wheel Row", "Key Row"};
    return v;
}
enum Source { SRC_CYCLE, SRC_ENV, SRC_LFO1, SRC_LFO2, SRC_PRESS, SRC_WHEEL, SRC_KEY };

inline void declareParams(mpc::Plugin& pl)
{
    using namespace mpc;
    typedef std::vector<std::string> L;
    auto add = [&](const Param& p) { pl.addParam(p); };
    auto knob = [&](const char* id, const char* n, int def) { add(intParam(id, n, 0, 127, def)); };
    auto pct = [&](const std::string& id, const std::string& n, int lo, int def) { add(intParam(id.c_str(), n.c_str(), lo, 100, def)); };
    auto hide = [&](Param p) { p.automatable = false; add(p); };
    const L offOn = {"Off", "On"};

    add(floatParam("volume", "Volume", 0, 100, 80, "", 0));
    add(choiceParam("sound", "Sound", {"Inside", "Hardware", "Both"}, 0));
    const L scales = {"Off", "Chromatic", "Octaves", "Fifths", "Minor", "Major", "Phryg Dom", "Minor 9", "Major 9", "Min Penta", "Maj Penta"};
    for (int o = 1; o <= 2; ++o)
    {
        const std::string i = "osc" + std::to_string(o) + "_", n = o == 1 ? "Osc A " : "Osc B ";
        auto k = [&](const char* a, const char* b, int def) { knob((i + a).c_str(), (n + b).c_str(), def); };
        add(choiceParam((i + "type").c_str(), (n + "Type").c_str(), o == 1 ? typesA() : typesB(), 0));
        k("tune", "Tune", 64);
        add(intParam((i + "fine").c_str(), (n + "Fine").c_str(), -50, 50, o == 1 ? 0 : 4));
        add(choiceParam((i + "quant").c_str(), (n + "Steps").c_str(), scales, 0));
        k("wave", "Wave", 64); k("timbre", "Timbre", o == 1 ? 64 : 0); k("shape", "Shape", 0); k("volume", "Level", o == 1 ? 100 : 0);
    }
    add(intParam("wt_select", "Table", 1, 48, 1));
    add(intParam("smp_select", "Sample", 1, 48, 1));
    add(choiceParam("flt_type", "Filter Type", {"Low", "Band", "High", "Notch"}, 0));
    knob("cutoff", "Cutoff", 127); knob("resonance", "Resonance", 0); knob("vcf_env", "Filter Env", 64); knob("velo_vcf", "Velo > Filter", 0); knob("filter_fm", "Filter FM", 64);
    knob("env_attack", "Attack", 0); knob("env_decay", "Decay", 64); knob("env_sustain", "Sustain Level", 100); knob("env_release", "Release", 40);
    add(choiceParam("env_acurve", "Attack Curve", {"Normal", "Quick"}, 0));
    add(choiceParam("env_dcurve", "Decay Curve", {"Normal", "Snap"}, 0));
    add(choiceParam("env_rcurve", "Release Curve", {"Normal", "Snap"}, 0));
    pct("velo_vca", "Velo > Loud", 0, 60); pct("velo_time", "Velo > Time", 0, 0);
    add(choiceParam("env_retrig", "Env Retrig", {"Reset", "Continue"}, 1));
    add(choiceParam("cyc_mode", "Cycle Mode", {"Env", "Run", "Loop"}, 0));
    knob("cyc_rise", "Rise", 30); knob("cyc_fall", "Fall", 64); knob("cyc_hold", "Hold", 0); knob("cyc_rise_shape", "Rise Shape", 64); knob("cyc_fall_shape", "Fall Shape", 64);
    add(choiceParam("cyc_order", "Stage Order", {"R-H-F", "R-F-H", "H-R-F"}, 0));
    add(choiceParam("cyc_retrig", "Cycle Retrig", {"Poly", "Mono", "Legato", "LFO 1", "LFO 2"}, 0));
    add(choiceParam("cyc_sync", "Cycle Sync", offOn, 0));
    const L waves = {"Sine", "Triangle", "Saw", "Square", "Random", "Slew", "Exp Saw", "Exp Ramp", "Steps"};
    for (int o = 1; o <= 2; ++o)
    {
        const std::string i = "lfo" + std::to_string(o) + "_", n = "LFO " + std::to_string(o) + " ";
        add(choiceParam((i + "wave").c_str(), (n + "Wave").c_str(), waves, o - 1));
        knob((i + "rate").c_str(), (n + "Rate").c_str(), 64);
        add(choiceParam((i + "sync").c_str(), (n + "Sync").c_str(), {"Free", "All", "Straight", "Triplet", "Dotted"}, 0));
        add(choiceParam((i + "retrig").c_str(), (n + "Retrig").c_str(), {"Free", "Poly", "Mono", "Legato", "One Shot", "Other LFO", "Cycle", "Start"}, 0));
    }
    const L slopes = {"Hold", "Rise", "Fall", "Tri", "Join"};
    for (int o = 1; o <= 2; ++o)
    {
        const std::string q = std::to_string(o);
        add(intParam(("stp" + q + "_len").c_str(), ("Steps " + q + " Length").c_str(), 1, 16, 16));
        for (int i = 1; i <= 16; ++i) pct("stp" + q + "_a" + std::to_string(i), "St" + q + " Amp " + std::to_string(i), -100, 0);
        for (int i = 1; i <= 16; ++i) add(choiceParam(("stp" + q + "_s" + std::to_string(i)).c_str(), ("St" + q + " Slope " + std::to_string(i)).c_str(), slopes, 0));
    }
    add(floatParam("vib_rate", "Vibrato Rate", 0.5f, 12, 5.5f, "", 1));
    add(intParam("vib_depth", "Vibrato Depth", 0, 100, 20));
    add(choiceParam("voice_mode", "Voice Mode", {"Poly", "Mono", "Unison", "Para"}, 0));
    add(choiceParam("uni_count", "Unison Voices", {"2", "3", "4", "6"}, 2));
    add(logParam("uni_spread", "Unison Spread", 0.001f, 12, 0.15f, "", 3));
    add(choiceParam("uni_mode", "Unison Keys", {"Mono", "Poly", "Para"}, 0));
    add(choiceParam("legato", "Legato", offOn, 0));
    add(choiceParam("alloc", "Voice Order", {"Cycle", "Reassign", "Reset"}, 0));
    add(choiceParam("steal", "Voice Steal", {"Oldest", "Softest", "None"}, 0));
    add(choiceParam("osc_free", "Osc Free Run", offOn, 1));
    knob("glide", "Glide", 0);
    add(choiceParam("glide_mode", "Glide Mode", {"Time", "Rate", "Sync", "Time Leg", "Rate Leg", "Sync Leg"}, 0));
    add(intParam("bend", "Bend Range", 1, 12, 2));
    pct("spread", "Stereo Spread", 0, 0);
    add(choiceParam("at_src", "Press Source", {"Velocity", "Pressure", "Both"}, 1));
    add(choiceParam("kbd_src", "Key Source", {"Linear", "S Curve", "Random", "Voices"}, 0));
    knob("mod_wheel", "Mod Wheel", 0); knob("sustain", "Pedal", 0);
    for (int o = 1; o <= 2; ++o)
    {
        const std::string q = std::to_string(o);
        knob(("macro" + q).c_str(), ("Macro " + q).c_str(), 0);
        for (int i = 1; i <= 4; ++i) add(choiceParam(("mac" + q + "_d" + std::to_string(i)).c_str(), ("M" + q + " To " + std::to_string(i)).c_str(), dests(), 0));
        for (int i = 1; i <= 4; ++i) pct("mac" + q + "_a" + std::to_string(i), "M" + q + " Amt " + std::to_string(i), -100, 0);
    }
    for (int i = 1; i <= kSlots; ++i) add(choiceParam(("mx_to" + std::to_string(i)).c_str(), ("Slot " + std::to_string(i) + " To").c_str(), dests(), 0));
    const char* rows[kSources][2] = {{"cycle", "Cycle"}, {"env", "Env"}, {"lfo1", "LFO1"}, {"lfo2", "LFO2"}, {"press", "Press"}, {"wheel", "Wheel"}, {"key", "Key"}};
    const char* cols[4][2] = {{"pitch", "Pitch"}, {"wave", "Wave"}, {"timb", "Timb"}, {"cut", "Cut"}};
    for (auto& r : rows) for (int c = 0; c < kColumns; ++c)
        pct(std::string("mx_") + r[0] + "_" + (c < 4 ? std::string(cols[c][0]) : "s" + std::to_string(c - 3)),
            std::string(r[1]) + ">" + (c < 4 ? std::string(cols[c][1]) : "S" + std::to_string(c - 3)), -100, 0);
    const L fxs = {"Off", "Chorus", "Phaser", "Flanger", "Reverb", "Delay", "Drive", "Crush", "3 Bands", "Peak", "Squeeze", "Unison", "Vocoder"};
    for (int f = 1; f <= 3; ++f)
    {
        const std::string i = "fx" + std::to_string(f) + "_", n = "FX" + std::to_string(f) + " ";
        add(choiceParam((i + "type").c_str(), (n + "Type").c_str(), fxs, 0));
        add(intParam((i + "mode").c_str(), (n + "Mode").c_str(), 1, 12, 1));
        knob((i + "time").c_str(), (n + "Time").c_str(), 64); knob((i + "intensity").c_str(), (n + "Intensity").c_str(), 64); knob((i + "amount").c_str(), (n + "Amount").c_str(), 40);
    }
    add(choiceParam("fx_route", "FX Route", {"Both Send", "Delay Line", "Reverb Line", "Both Line"}, 0));
    add(choiceParam("arp_on", "Arp", offOn, 0));
    add(choiceParam("arp_mode", "Arp Mode", {"Up", "Down", "Up-Down", "Random", "Order", "Walk", "Chord"}, 0));
    add(intParam("arp_oct", "Arp Octaves", 1, 4, 1));
    add(choiceParam("arp_rate", "Arp Rate", {"1/2D", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16D", "1/16", "1/16T", "1/32D", "1/32", "1/32T"}, 10));
    knob("arp_gate", "Gate", 64);
    add(intParam("arp_swing", "Swing", 50, 75, 50));
    knob("arp_spice", "Spice", 0);
    add(boolParam("arp_dice", "Dice", false));

    add(intParam("preset", "Preset", 1, 512, 1));
    add(boolParam("preset_send", "Send Preset", false));
    add(choiceParam("lk_model", "Keys", {"37", "49"}, 0));
    add(intParam("lk_channel", "Channel", 1, 16, 1));
    add(choiceParam("lk_output", "Output", {"USB", "5-pin A", "5-pin B", "MPC Port"}, 0));
    add(boolParam("lk_notes", "Notes To Synth", true));
    add(boolParam("lk_sync", "Follow Knobs", true));
    add(boolParam("lk_recall", "Recall", true));
    add(choiceParam("lk_clock", "Clock Out", {"Off", "Playing", "Always"}, 0));
    add(boolParam("lk_programs", "Programs To Synth", false));
    add(boolParam("lk_types", "Type By Macro", false));
    add(boolParam("lk_sendall", "Send All", false));
    add(boolParam("lk_resend", "Resend", false));
    add(boolParam("lk_panic", "Panic", false));
    add(floatParam("align", "Inside Delay", 0, 30, 0, "", 1));

    hide(choiceParam("w_src", "Edit Source", {"Cycle", "Env", "LFO 1", "LFO 2", "Press", "Wheel", "Key"}, SRC_LFO1));
    const char* wins[4][2] = {{"w_pitch", "W Pitch"}, {"w_wave", "W Wave"}, {"w_timbre", "W Timbre"}, {"w_cutoff", "W Cutoff"}};
    for (int c = 0; c < kColumns; ++c)
        hide(c < 4 ? intParam(wins[c][0], wins[c][1], -100, 100, 0)
                   : intParam(("w_slot" + std::to_string(c - 3)).c_str(), ("W Slot " + std::to_string(c - 3)).c_str(), -100, 100, 0));
    hide(intParam("w_slot", "Edit Slot", 1, kSlots, 1));
    hide(choiceParam("w_dest", "Slot Goes To", dests(), 0));
    hide(choiceParam("w_lfo", "Edit Steps Of", {"LFO 1", "LFO 2"}, 0));
    hide(intParam("w_step", "Edit Step", 1, 16, 1));
    hide(intParam("w_amp", "Step Amp", -100, 100, 0));
    hide(choiceParam("w_slope", "Step Slope", slopes, 0));
    hide(floatParam("w_penx", "Pen X", 0, 1, 0)); hide(floatParam("w_peny", "Pen Y", 0, 1, 0.5f));
    hide(intParam("open_list", "Open List", 0, 15, 0));
    hide(intParam("imp_file", "File", 1, 128, 1));
    hide(boolParam("imp_load", "Load File", false));
    hide(choiceParam("d_link", "Link", {"Off", "Searching", "Connected", "Blocked", "Keys Twice"}, 0));
    hide(intParam("d_load", "Load", 0, 100, 0));
    hide(intParam("d_level", "Level", 0, 15, 0)); hide(intParam("d_pos", "Dot", 0, 63, 0));
    for (const char* g : {"a", "b", "m"}) for (int i = 1; i <= 24; ++i)
        hide(intParam((std::string("d_") + g + std::to_string(i)).c_str(), (std::string("Pic ") + (char)(g[0] - 32) + std::to_string(i)).c_str(), 0, 16, 0));
    hide(intParam("w_point", "Point", 0, kSources * kColumns - 1, SRC_LFO1 * kColumns));
    hide(intParam("w_amount", "Point Amount", -100, 100, 0));
    hide(boolParam("w_zero", "Zero Point", false));
}

} // namespace gm
