// Share of one core of this computer at 44.1 kHz, 128 frames a block: time of processReplacing alone, the best of 100
// pieces of 1/8 s each (the others are disturbed by the rest of the computer). Built with the compiler and flags of the product.
#include "rig.h"
#include <chrono>
static double share(Rig& r)
{
    double best = 1e9; float* o[2] = {r.L.data(), r.R.data()}; const int blocks = 43;                       // an eighth of a second
    for (int k = 0; k < 25; ++k)
    {
        const auto a = std::chrono::steady_clock::now(); for (int b = 0; b < blocks; ++b) r.e->processReplacing(r.e, nullptr, o, 128);
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count() / (blocks * 128 / 44100.0));
    }
    return best * 100;
}
struct Case { std::string name; std::vector<std::pair<int, float>> set; int program; int notes; double best = 1e9; int voices = 0; };
int main()
{
    std::vector<Case> cs; const int built[6] = {0, 1, 2, 4, 5, 6};
    cs.push_back({"Init, no notes", {}, 0, 0}); cs.push_back({"Hardware mode, no sound inside", {{SOUND, HARDWARE}}, 0, 1});
    { Rig r; for (int k = 0; k < 8; ++k) for (int n : {6, 1}) cs.push_back({std::string(r.p->programName(k)) + (n == 1 ? ", one note" : ""), {{DECAY, 127}, {SUSTAIN, 127}}, k, n}); }
    const size_t pairs = cs.size();
    for (int a : built) for (int b : built) if (b >= a)
    {
        Case c{typesA()[(size_t)a] + " + " + typesA()[(size_t)b], {{A_TYPE, (float)a}, {B_TYPE, (float)b}, {A_LEVEL, 100}, {B_LEVEL, 100}, {SUSTAIN, 127}, {CUTOFF, 70}, {RESO, 100}, {F_FM, 100},
               {L1_RATE, 90}, {L2_RATE, 100}, {SPREAD, 50}, {A_SHAPE, 64}, {B_SHAPE, 64}}, 0, 6};
        for (int s = 0; s < 7; ++s) for (int k = 0; k < 4; ++k) c.set.push_back({CELL + s * kColumns + k, 10.0f});
        for (int s = 0; s < 9; ++s) { c.set.push_back({SLOT_TO + s, (float)(D_CUTOFF + s % 3)}); c.set.push_back({CELL + SRC_LFO1 * kColumns + 4 + s, 10.0f}); }
        cs.push_back(c);
    }
    for (int round = 0; round < 4; ++round) for (Case& c : cs)                               // four rounds, so a busy moment spoils one of them only
    {
        Rig r; r.d(effSetProgram, 0, c.program); r.run(1); for (auto& s : c.set) r.set(s.first, s.second);
        r.run(2); const int n[6] = {40, 47, 52, 56, 59, 64}; for (int k = 0; k < c.notes; ++k) r.on(n[k]);
        r.ms(200); c.voices = r.p->engineForTests().sounding(); c.best = std::min(c.best, share(r));
    }
    size_t top = 2, pair = pairs;
    for (size_t k = 0; k < cs.size(); ++k)
    {
        if (k < pairs) std::printf("%-32s %d voices  %.2f %%\n", cs[k].name.c_str(), cs[k].voices, cs[k].best);
        if (k >= 2 && k < pairs && cs[k].best > cs[top].best) top = k;
        if (k >= pairs && cs[k].best > cs[pair].best) pair = k;
    }
    const double most = std::max(cs[top].best, cs[pair].best);
    std::printf("heaviest program: %s, %.2f %% with six notes, %.2f %% with one: %.2f %% a voice\n", cs[top].name.c_str(), cs[top].best, cs[top + 1].best, (cs[top].best - cs[top + 1].best) / std::max(1, cs[top].voices - cs[top + 1].voices));
    std::printf("heaviest pair of types, every matrix source busy: %s, %.2f %%\n", cs[pair].name.c_str(), cs[pair].best);
    std::printf("bench_cpu: %s (rule of DESIGN.md: six voices on every MPC if the heaviest stays at or under 2.0 %%)\n", most <= 2.0 ? "under the budget" : "OVER THE BUDGET");
    return most <= 2.0 ? 0 : 1;
}
