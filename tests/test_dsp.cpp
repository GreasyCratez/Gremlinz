// The engine as it is so far: finite, no DC, in tune, the filter's slope and singing pitch, aliasing, clicks, voices, state.
#include "rig.h"
#include <complex>
#include <random>
typedef std::vector<float> V;

static double rms(const V& x, size_t a = 0, size_t b = 0) { if (!b) b = x.size(); double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return std::sqrt(s / (double)(b - a)); }
static double peak(const V& x) { double m = 0; for (float v : x) m = std::max(m, (double)std::fabs(v)); return m; }
static double mean(const V& x, size_t a)                     // through a window, or a cut-off cycle at the end would count as DC
{
    double s = 0, w0 = 0; const size_t n = x.size() - a;
    for (size_t i = 0; i < n; ++i) { const double t = 6.283185307179586 * (double)i / (double)n, w = 0.42 - 0.5 * std::cos(t) + 0.08 * std::cos(2 * t); s += x[a + i] * w; w0 += w; }
    return s / w0;
}
static bool finite(const V& x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
static double db(double x) { return 20 * std::log10(std::max(x, 1e-12)); }
// Loudness of one frequency (Blackman-Harris window), as an amplitude.
static double tone(const V& x, double hz, double sr, size_t a, size_t n)
{
    std::complex<double> s = 0; double w0 = 0; const double pi = 3.14159265358979;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double)i / (double)n, w = 0.35875 - 0.48829 * std::cos(2 * pi * t) + 0.14128 * std::cos(4 * pi * t) - 0.01168 * std::cos(6 * pi * t);
        s += (double)x[a + i] * w * std::polar(1.0, -2 * pi * hz * (double)i / sr); w0 += w;
    }
    return 2 * std::abs(s) / w0;
}
// Pitch near a guess: from the phase of the tone in two places.
static double pitch(const V& x, double guess, double sr, size_t a)
{
    double f = guess;
    const size_t n = 16384;
    for (size_t gap : {1024, 8192, 32768})
    {
        auto ph = [&](size_t at) { std::complex<double> s = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(6.283185307179586 * (double)i / n); s += (double)x[at + i] * w * std::polar(1.0, -6.283185307179586 * f * (double)(at + i) / sr); } return std::arg(s); };
        double d = ph(a + gap) - ph(a); d -= 6.283185307179586 * std::round(d / 6.283185307179586);
        f += d / 6.283185307179586 * sr / (double)gap;
    }
    return f;
}
static double cents(double a, double b) { return 1200 * std::log2(a / b); }
static void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const std::complex<double> w = std::polar(1.0, -6.283185307179586 / (double)len); for (size_t i = 0; i < n; i += len) { std::complex<double> c = 1; for (size_t k = 0; k < len / 2; ++k) { auto u = a[i + k], v = a[i + k + len / 2] * c; a[i + k] = u + v; a[i + k + len / 2] = u - v; c *= w; } } }
}
// Strongest line that is a multiple of neither base, against the strongest line.
static double strange(const V& x, double base, double base2, double sr, size_t a)
{
    const size_t n = 32768; std::vector<std::complex<double>> z(n);
    for (size_t i = 0; i < n; ++i) { const double t = 6.283185307179586 * (double)i / n; z[i] = (double)x[a + i] * (0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t)); }
    fft(z); double top = 0, odd = 0;
    for (size_t k = 12; k < n / 2; ++k) { const double hz = (double)k * sr / n, h = hz / base, h2 = hz / base2, m = std::abs(z[k]); top = std::max(top, m); if (std::fabs(h - std::round(h)) * base > 6 * sr / n && std::fabs(h2 - std::round(h2)) * base2 > 6 * sr / n) odd = std::max(odd, m); }
    return db(odd / top);
}
static void open(Rig& r) { r.set(ATTACK, 0); r.set(DECAY, 127); r.set(SUSTAIN, 127); r.set(CUTOFF, 127); r.set(RESO, 0); r.set(V_LOUD, 0); r.set(VOLUME, 80); r.set(FREE_RUN, 0); }
static V play(Rig& r, int note, double ms) { r.tailL.clear(); r.tailR.clear(); r.keep = true; r.on(note); r.ms(ms); r.keep = false; r.off(note); return r.tailL; }
static double step(const V& x, size_t a, size_t b) { double m = 0; for (size_t i = std::max<size_t>(a, 2); i < b; ++i) m = std::max(m, (double)std::fabs(x[i] - 2 * x[i - 1] + x[i - 2])); return m; }

int main()
{
    const double sr = 44100;
    { // the display on page 1: meter and wave move while a note sounds, both at rest afterwards, never a flood of reports
        Rig r; open(r); r.write_back = true; r.ms(3000); r.reports.clear();
        r.on(48); int most = 0, wide = 0, moves = 0, last[24] = {};
        for (int k = 0; k < 30; ++k)
        {
            const size_t was = r.reports.size(); r.ms(66); most = std::max(most, (int)(r.reports.size() - was)); wide = std::max(wide, (int)r.get(D_LEVEL));
            for (int c = 0; c < 24; ++c) { const int v = (int)r.get(D_M + c); moves += v != last[c]; last[c] = v; }
        }
        r.off(48); r.ms(5000); int open_ = 0; for (int c = 0; c < 24; ++c) open_ += (int)r.get(D_M + c) != 8;
        r.reports.clear(); r.ms(1000);
        check(wide >= 6 && moves > 24, "the display: meter up to %d of 15, wave points moved %d times in 2 s", wide, moves);
        check(most <= 12, "the display: at most %d reports in 66 ms", most);
        int moved = 0; for (int i : r.reports) moved += i >= D_LEVEL;          // the Load read-out may still change
        check((int)r.get(D_LEVEL) == 0 && open_ == 0 && moved == 0, "the display: at rest 5 s later (meter %d, %d points off the line), then %d reports", (int)r.get(D_LEVEL), open_, moved);
    }
    { // every engine on both oscillators, 5 x 5 x 5 knob positions
        const int built[6] = {0, 1, 2, 4, 5, 6};
        for (int o = 0; o < 2; ++o) for (int t : built)
        {
            Rig r; open(r); r.set(o ? A_LEVEL : B_LEVEL, 0); r.set(o ? B_LEVEL : A_LEVEL, 100); r.set(o ? B_TYPE : A_TYPE, (float)t); r.set(B_FINE, 0); r.run(4);
            int bad = 0, quiet = 0, dc = 0; double lo = 1e9, hi = 0; const int q = o ? B_WAVE : A_WAVE;
            for (int w = 0; w < 5; ++w) for (int m = 0; m < 5; ++m) for (int s = 0; s < 5; ++s)
            {
                r.set(q, (float)(w * 127 / 4)); r.set(q + 1, (float)(m * 127 / 4)); r.set(q + 2, (float)(s * 127 / 4));
                const V x = play(r, 36 + 12 * ((w + m + s) % 5), 400); r.ms(60);
                const double l = rms(x, 8000); bad += !finite(x) || peak(x) > 1; quiet += l < 0.01; lo = std::min(lo, l); hi = std::max(hi, l); dc += std::fabs(mean(x, x.size() / 2)) > 0.02 * l + 1e-4;
            }
            check(!bad && !quiet && !dc, "Osc %c %-8s 125 positions: %d not finite or over 1, %d silent, %d with DC, level %.1f to %.1f dB", 'A' + o, typesA()[(size_t)t].c_str(), bad, quiet, dc, db(lo), db(hi));
        }
    }
    { // tuning
        double worst = 0; const int built[6] = {0, 1, 2, 4, 5, 6};
        for (int t : built) for (int n : {33, 57, 69, 84, 96})
        {
            Rig r; open(r); r.set(A_TYPE, (float)t); r.set(A_TIMBRE, t == 1 ? 0 : t == 4 ? 64 : 20); r.set(A_WAVE, t == 6 ? 25 : t == 4 ? 127 : 30); r.set(A_SHAPE, 0); r.run(4);
            const double f = 440 * std::pow(2, (n - 69) / 12.0); const V x = play(r, n, 1600);
            const double c = cents(pitch(x, f, sr, 6000), f); if (std::fabs(c) > std::fabs(worst)) worst = c;   // Twin: its second an octave or two away, out of the way
        }
        check(std::fabs(worst) < 2, "tuning, six engines, A1 to C7: worst %.2f cents", worst);
        Rig r; open(r); r.set(A_TUNE, 80); r.run(3); const V x = play(r, 57, 1600); check(std::fabs(cents(pitch(x, 440, sr, 6000), 440)) < 0.5, "Tune 80 is +12 st: %.2f cents off", cents(pitch(x, 440, sr, 6000), 440));
        r.set(A_TUNE, 64); r.set(BEND, 12); r.midi({{0, 0xE0, 0, 0}}); r.run(4); const V y = play(r, 81, 1600); check(std::fabs(cents(pitch(y, 440, sr, 9000), 440)) < 1, "bend fully down over 12 st: %.2f cents off", cents(pitch(y, 440, sr, 9000), 440));
    }
    { // filter: slope from the ratio of a saw's harmonics with the filter in the way and without
        auto line = [&](int type, int cut, int reso, double hz) { Rig r; open(r); r.set(F_TYPE, (float)type); r.set(CUTOFF, (float)cut); r.set(RESO, (float)reso); r.set(A_LEVEL, 60); r.run(4); const V x = play(r, 45, 1200); return db(tone(x, hz, sr, 12000, 32768)); };
        auto open_ = [&](double hz) { return line(0, 127, 0, hz); };
        const double fc = cutoffHz(64); const double a = 110 * std::round(4 * fc / 110), b = 2 * a, c = 110, d = 220;
        const double low = (line(0, 64, 0, b) - open_(b)) - (line(0, 64, 0, a) - open_(a)), high = (line(2, 95, 0, d) - open_(d)) - (line(2, 95, 0, c) - open_(c));
        const double bandHi = (line(1, 64, 0, b) - open_(b)) - (line(1, 64, 0, a) - open_(a));
        check(std::fabs(low + 12) < 1.5, "Low: %.1f dB per octave", low); check(std::fabs(high - 12) < 1.5, "High: %.1f dB per octave", high); check(std::fabs(bandHi + 6) < 1.5, "Band: %.1f dB per octave a side", bandHi);
        const double n1 = line(3, 58, 60, 110 * std::round(cutoffHz(58) / 110)) - open_(110 * std::round(cutoffHz(58) / 110)); check(n1 < -12, "Notch: %.1f dB at its centre", n1);
    }
    { // singing pitch and level
        double worst = 0, lo = 9, hi = 0;
        for (int v : {21, 32, 45, 58, 70, 82, 95, 108, 110})
        {
            Rig r; open(r); r.set(A_LEVEL, 0); r.set(RESO, 127); r.set(CUTOFF, (float)v); r.run(4); const V x = play(r, 60, 3000); const double f = cutoffHz((float)v), c = cents(pitch(x, f, sr, 80000), f);
            if (std::fabs(c) > std::fabs(worst)) worst = c;
            std::printf("     %.0f Hz: %.2f cents\n", f, c);
            const double l = rms(x, 80000); lo = std::min(lo, l); hi = std::max(hi, l);
        }
        check(std::fabs(worst) < 5, "self-oscillation 62 Hz to 8 kHz: worst %.2f cents", worst); check(lo > 0.02 && hi / lo < 1.5, "its level: %.1f to %.1f dB", db(lo), db(hi));
        double w2 = 0;
        for (int n : {48, 60, 72, 84}) { Rig r; open(r); r.set(A_LEVEL, 0); r.set(RESO, 127); r.set(CUTOFF, 58); r.set(CELL + SRC_KEY * kColumns + 3, 50); r.run(4); const V x = play(r, n, 3000); const double f = cutoffHz(58) * std::pow(2, (n - 60) / 12.0); w2 = std::max(w2, std::fabs(cents(pitch(x, f, sr, 80000), f))); }
        check(w2 < 5, "Key > Cutoff at 50 follows the keys: worst %.2f cents", w2);
        for (int v : {80, 105, 120, 127}) { Rig r; open(r); r.set(RESO, (float)v); r.set(CUTOFF, 60); r.set(A_LEVEL, 127); r.set(B_LEVEL, 127); r.run(4); const V x = play(r, 40, 800); check(finite(x) && peak(x) <= 1, "loud and resonant (%d): peak %.2f", v, peak(x)); }
    }
    { // aliasing: the strongest line that is no harmonic of the note
        const struct { int t, w, m, s; double limit; } c[] = {{0, 0, 64, 0, -60}, {0, 64, 64, 0, -60}, {0, 127, 30, 0, -60}, {2, 127, 0, 0, -60}, {2, 60, 127, 0, -55}, {4, 64, 64, 127, -60}, {4, 64, 100, 127, -40}, {5, 0, 127, 0, -45}, {5, 64, 90, 0, -45}, {5, 127, 60, 30, -40}, {6, 42, 80, 0, -50}, {6, 25, 127, 60, -40}};
        for (auto& k : c)
        {
            double worst = -200; int at = 0;
            for (int n : {47, 61, 74, 87}) { Rig r; open(r); r.set(A_TYPE, (float)k.t); r.set(A_WAVE, (float)k.w); r.set(A_TIMBRE, (float)k.m); r.set(A_SHAPE, (float)k.s); r.set(A_LEVEL, 60); r.run(4); const V x = play(r, n, 1000); const double f = 440 * std::pow(2, (n - 69) / 12.0), s = strange(x, k.t == 6 && k.w < 30 ? f / 4 : f, k.t == 4 ? f * std::exp2(0.0025) : f, sr, 8000); if (s > worst) worst = s, at = n; }
            check(worst < k.limit, "%-8s wave %3d timbre %3d shape %3d: strange lines at %.0f dB (note %d; limit %.0f)", typesA()[(size_t)k.t].c_str(), k.w, k.m, k.s, worst, at, k.limit);
        }
    }
    { // clicks: a jump of any knob under a held soft note must not make a corner much sharper than the sound has by itself
        for (int i : {CUTOFF, RESO, A_LEVEL, A_WAVE, A_TIMBRE, A_SHAPE, F_ENV, VOLUME, F_TYPE, A_TYPE, SPREAD, F_FM, M1_AMT, ALIGN, LK_NOTES})
        {
            Rig r; open(r); r.set(A_TYPE, 2); r.set(A_WAVE, 0); r.set(A_TIMBRE, 0); r.set(CUTOFF, 90); r.set(MACRO1, 127); r.set(M1_TO, D_CUTOFF); r.set(ATTACK, 60); r.run(4);
            r.tailL.clear(); r.keep = true; r.on(45); r.ms(500); const float mn = r.p->param(i).min, mx = i == A_TYPE ? 4.0f : r.p->param(i).max;
            double worst = 0, corner = 0; const size_t near = (size_t)(0.015 * sr), calm = (size_t)(0.02 * sr);
            for (int k = 0; k < 8; ++k)
            {
                const size_t a = r.tailL.size(); r.set(i, k & 1 ? mn : mx); r.ms(80); const size_t b = r.tailL.size();
                const double at = step(r.tailL, a, a + near), rest = std::max(step(r.tailL, a - calm, a), step(r.tailL, b - calm, b)) + 0.002; if (at / rest > worst) worst = at / rest, corner = at;
            }
            check(worst < 3, "jumps of %-14s sharpest corner %.4f, %.1f x the sound's own", r.p->param(i).name.c_str(), corner, worst);
        }
        Rig r; open(r); r.set(A_TYPE, 2); r.set(A_WAVE, 0); r.set(A_TIMBRE, 0); r.set(ATTACK, 30); r.set(RELEASE, 40); r.run(4); r.keep = true;
        for (int k = 0; k < 40; ++k) { r.on(40 + (k * 5) % 24); r.ms(37); if (k % 3 == 0) r.off(40 + (k * 5) % 24); }
        check(step(r.tailL, 0, r.tailL.size()) < 0.02, "40 notes over six voices, stealing: sharpest corner %.4f", step(r.tailL, 0, r.tailL.size()));
        for (int m = 0; m < 4; ++m)
        {
            Rig q; open(q); q.set(A_TYPE, 2); q.set(A_WAVE, 0); q.set(A_TIMBRE, 0); q.set(V_MODE, (float)m); q.set(ATTACK, 30); q.run(4); q.keep = true;
            for (int k = 0; k < 24; ++k) { q.on(48); q.ms(31); q.off(48); if (k & 1) q.ms(5); }
            check(step(q.tailL, 0, q.tailL.size()) < 0.02, "retriggers in %s: sharpest corner %.4f", q.text(V_MODE).c_str(), step(q.tailL, 0, q.tailL.size()));
        }
    }
    { // envelope times. Expected from DESIGN.md: attack 0.5 ms x 20000^(v/127) to full, falls 2 ms x 10000^(v/127) for 40 dB
        auto sine = [](Rig& r) { open(r); r.set(A_TYPE, 2); r.set(A_WAVE, 0); r.set(A_TIMBRE, 0); };
        auto fallMs = [&](const V& x, size_t from, double want) { const size_t w = 1024, gap = (size_t)(want * 0.5e-3 * sr), at = from + (size_t)(want * 0.05e-3 * sr);
            return gap / sr * 1000 * 40 / (db(rms(x, at, at + w)) - db(rms(x, at + gap, at + gap + w))); };
        for (int v : {50, 64, 90})
        {
            const double want = 2.0 * std::pow(10000.0, v / 127.0);
            { Rig r; sine(r); r.set(DECAY, (float)v); r.set(SUSTAIN, 0); r.run(4); r.keep = true; r.on(81); r.ms(want + 100); const double t = fallMs(r.tailL, 200, want); check(std::fabs(t / want - 1) < 0.06, "decay %d: %.0f ms for 40 dB, wanted %.0f", v, t, want); }
            { Rig r; sine(r); r.set(RELEASE, (float)v); r.run(4); r.on(81); r.ms(300); r.keep = true; r.off(81); r.ms(want + 100); const double t = fallMs(r.tailL, 200, want); check(std::fabs(t / want - 1) < 0.06, "release %d: %.0f ms for 40 dB, wanted %.0f", v, t, want); }
        }
        for (int v : {70, 90, 100})
        {
            const double want = 0.5 * std::pow(20000.0, v / 127.0);
            Rig r; sine(r); r.set(ATTACK, (float)v); r.run(4); r.keep = true; r.on(81); r.ms(want + 400); const V& x = r.tailL; const double full = peak(V(x.end() - 4410, x.end()));
            size_t i = 0; while (i < x.size() && std::fabs(x[i]) < 0.95 * full) ++i; const double t = i / sr * 1000, at95 = want * 0.915;   // 95 % of the way up a curve that aims at 1.30
            check(std::fabs(t - at95) < 0.06 * want + 3, "attack %d: 95 %% after %.0f ms, wanted %.0f", v, t, at95);
        }
    }
    { // voices
        for (int m = 0; m < 4; ++m)
        {
            Rig r; open(r); r.set(RELEASE, 20); r.set(V_MODE, (float)m); r.run(4); int most = 0;
            for (int n = 0; n < 14; ++n) { r.on(48 + n); r.run(6); most = std::max(most, r.p->engineForTests().sounding()); }
            for (int n = 0; n < 14; ++n) r.off(48 + n);
            r.ms(900); check(r.p->engineForTests().sounding() == 0, "%s: 14 notes on and off, at most %d voices, none left", r.text(V_MODE).c_str(), most);
        }
        Rig r; open(r); r.set(RELEASE, 10); r.run(2); r.midi({{0, 0xB0, 64, 127}}); r.on(60); r.run(4); r.off(60); r.ms(300); const int held = r.p->engineForTests().sounding(); r.midi({{0, 0xB0, 64, 0}}); r.ms(300);
        check(held == 1 && r.p->engineForTests().sounding() == 0, "pedal holds and lets go");
        // Para: two notes, two pitches
        Rig q; open(q); q.set(V_MODE, 3); q.run(3); q.keep = true; q.on(57); q.on(64); q.ms(1200); const double a = tone(q.tailL, 220, sr, 12000, 32768), b = tone(q.tailL, 329.628, sr, 12000, 32768); check(a > 0.02 && b > 0.02, "Para: both notes sound, %.1f and %.1f dB", db(a), db(b));
    }
    { // modulation reaches its goals; silence of an empty matrix
        auto level = [&](std::vector<std::pair<int, float>> s) { Rig r; open(r); r.set(CUTOFF, 60); for (auto& k : s) r.set(k.first, k.second); r.run(4); const V x = play(r, 48, 900); return rms(x, 10000); };
        const double plain = level({}), up = level({{MACRO1, 127}, {M1_TO, D_CUTOFF}, {M1_AMT, 50}}), env = level({{F_ENV, 110}}), wheel = level({{WHEEL, 127}, {CELL + SRC_WHEEL * kColumns + 3, 40}}), gate = level({{WHEEL, 0}, {CELL + SRC_WHEEL * kColumns + 4, 100}, {SLOT_TO, D_ROW + SRC_ENV}, {CELL + SRC_ENV * kColumns + 3, 40}});
        check(up > plain * 1.2 && env > plain * 1.2 && wheel > plain * 1.2, "macro, envelope and wheel open the filter: %.1f > %.1f %.1f %.1f dB", db(plain), db(up), db(env), db(wheel));
        check(std::fabs(gate - plain) < 0.02 * plain, "a row that the wheel brings in is out while the wheel is down");
        for (int w = 0; w < 9; ++w) { Rig r; open(r); r.set(L1_WAVE, (float)w); r.set(L1_RATE, 90); r.set(S1_AMP + 3, 100); r.set(CELL + SRC_LFO1 * kColumns, 40); r.set(CELL + SRC_LFO1 * kColumns + 3, -30); r.run(3); const V x = play(r, 60, 700); check(finite(x) && peak(x) < 1, "LFO wave %s", r.text(L1_WAVE).c_str()); }
        for (int m = 0; m < 3; ++m) for (int o = 0; o < 3; ++o) { Rig r; open(r); r.set(C_MODE, (float)m); r.set(C_ORDER, (float)o); r.set(RISE, 0); r.set(FALL, 0); r.set(CELL + 3, -60); r.run(3); float a = 1, b = 0; r.on(60); for (int k = 0; k < 400; ++k) { r.run(1, 37); a = std::min(a, r.p->engineForTests().cyclePosition()); b = std::max(b, r.p->engineForTests().cyclePosition()); } check(a >= -0.001f && b <= 1.001f, "cycle mode %d order %d at full speed stays in 0..1", m, o); }
    }
    { // stereo, block sizes, state
        for (int k = 0; k < 8; ++k)
        {
            Rig r; size_t at0 = 0; r.d(effSetProgram, 0, k); r.run(2); r.keep = true; for (int n : {48, 55, 60, 64}) r.on(n, 100); r.ms(2000); for (int n : {48, 55, 60, 64}) r.off(n); r.ms(1000);
            double l = 0, t = 0; for (size_t a = 0; a < 80000; a += 4410) { const double q = rms(r.tailL, a, a + 17640), w = rms(r.tailR, a, a + 17640); if (q + w > l + t) { l = q; t = w; at0 = a; } }   // the loudest 400 ms
            V m(r.tailL.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (r.tailL[i] + r.tailR[i]);
            check(finite(r.tailL) && std::fabs(db(std::sqrt((l * l + t * t) / 2)) + 17) < 1.5 && std::fabs(db(l / t)) < 1 && db(rms(m, at0, at0 + 17640) / std::max(l, t)) > -4 && std::fabs(mean(r.tailL, 60000)) < 0.003, "%-12s %.1f dB, peak %.2f, lean %+.2f dB, mono %.1f dB", r.p->programName(k), db(l), peak(r.tailL), db(l / t), db(rms(m, at0, at0 + 17640) / std::max(l, t)));
        }
        V first;
        for (int bs : {128, 32, 512, 77}) { Rig r(true, 44100, bs); open(r); r.set(L1_RATE, 80); r.set(CELL + SRC_LFO1 * kColumns + 3, -30); r.ms(100); V x; r.keep = true; r.tailL.clear(); r.on(50); while (r.tailL.size() < 20000) r.run(); x = r.tailL; x.resize(20000); if (first.empty()) first = x; else { check(std::fabs(db(rms(x) / rms(first))) < 0.1, "blocks of %d sound like blocks of 128 (%.3f dB)", bs, db(rms(x) / rms(first))); } }
        for (double s : {48000.0, 96000.0}) { Rig r(true, s, 256); open(r); r.run(4); const V x = play(r, 69, 1600); check(std::fabs(cents(pitch(x, 440, s, 9000), 440)) < 0.5, "in tune at %.0f Hz", s); }
        std::mt19937 g(9); Rig a; for (int i = 0; i < COUNT; ++i) if (i != LK_SENDALL && i != PRESET_SEND && i != LK_RESEND && i != LK_PANIC && i < W_SRC) a.e->setParameter(a.e, i, (g() % 1000) / 999.0f);
        a.run(8); void* q = nullptr; VstIntPtr n = a.d(effGetChunk, 0, 0, &q); std::vector<uint8_t> st((uint8_t*)q, (uint8_t*)q + n); Rig b; b.d(effSetChunk, 0, n, st.data()); b.run(8); int bad = 0; for (int i = 0; i < W_SRC; ++i) bad += a.e->getParameter(a.e, i) != b.e->getParameter(b.e, i);
        check(bad == 0, "state round trip: %d of %d parameters differ", bad, (int)W_SRC);
        // an older project: the same chunk cut down to its first 100 parameters, without our extra bytes
        std::vector<uint8_t> old(st.begin(), st.begin() + 12); size_t at = 12; for (int i = 0; i < 100; ++i) { const size_t z = 1u + st[at] + 8u; old.insert(old.end(), st.begin() + (long)at, st.begin() + (long)(at + z)); at += z; } old[8] = 100; old[9] = 0; for (int i = 0; i < 4; ++i) old.push_back(0);
        Rig c; c.d(effSetChunk, 0, (VstIntPtr)old.size(), old.data()); c.run(4); check(c.get(CUTOFF) == a.get(CUTOFF) && c.get(PRESET) == 1 && c.get(BEND) == 2, "a state with fewer parameters loads, the rest at defaults");
    }
    { // windows
        Rig r; r.ms(2200); r.set(W_SRC, SRC_ENV); r.run(2); r.set(W_CELL + 3, 44); r.run(2); check(r.get(CELL + SRC_ENV * kColumns + 3) == 44, "the matrix window writes its cell"); r.set(W_SRC, SRC_LFO1); r.run(2); check(r.get(W_CELL + 3) == 0, "and shows the other row"); r.set(CELL + SRC_LFO1 * kColumns + 3, -7); r.run(2); check(r.get(W_CELL + 3) == -7, "automation of the cell shows in the window");
        r.set(W_SLOT, 4); r.run(2); r.set(W_DEST, D_RESO); r.run(2); check(r.get(SLOT_TO + 3) == D_RESO, "slot 4 gets its goal"); r.set(W_LFO, 1); r.set(W_STEP, 9); r.run(2); r.set(W_AMP, -30); r.set(W_SLOPE, 2); r.run(2); check(r.get(S2_AMP + 8) == -30 && r.get(S2_SLOPE + 8) == 2, "step 9 of LFO 2");
        for (int s = 0; s < kSources; ++s) for (int c = 0; c < kColumns; ++c)      // every crosspoint: choose it, set it, read it back
        {
            const float v = (float)((s * 31 + c * 17) % 201 - 100); const int at = s * kColumns + c;
            r.set(W_POINT, (float)at); r.run(2); r.set(W_AMOUNT, v); r.run(2);
            if (r.get(CELL + at) != v || (int)r.get(W_SRC) != s || r.get(W_CELL + c) != v) check(false, "crosspoint %d: %g, row %g, row knob %g, wanted %g", at, (double)r.get(CELL + at), (double)r.get(W_SRC), (double)r.get(W_CELL + c), (double)v);
        }
        int off = 0; for (int s = 0; s < kSources; ++s) for (int c = 0; c < kColumns; ++c) off += r.get(CELL + s * kColumns + c) != (float)((s * 31 + c * 17) % 201 - 100);
        check(off == 0, "all 91 crosspoints keep their own amount: %d differ", off);
        r.set(W_SRC, SRC_ENV); r.run(2); check((int)r.get(W_POINT) == SRC_ENV * kColumns + 12, "another row keeps the column"); r.set(W_CELL + 3, 21); r.run(2);
        check((int)r.get(W_POINT) == SRC_ENV * kColumns + 3 && r.get(W_AMOUNT) == 21, "a row knob brings its crosspoint"); check(r.text(W_POINT) == "Env > Cutoff", "named %s", r.text(W_POINT).c_str());
        r.set(W_ZERO, 1); r.run(2); check(r.get(CELL + SRC_ENV * kColumns + 3) == 0 && r.get(W_AMOUNT) == 0 && r.get(W_ZERO) == 0 && r.get(W_CELL + 3) == 0, "zero");
        r.set(OPEN_LIST, 7); r.run(2); check(r.get(OPEN_LIST) == 15 && r.get(W_SLOT) == 7, "a tap on slot 7 opens the list"); r.set(W_DEST, D_BSHAPE); r.run(2);
        check(r.get(SLOT_TO + 6) == D_BSHAPE && r.get(OPEN_LIST) == 0 && r.get(SLOT_TO + 3) == D_RESO, "a goal sets slot 7 only and closes the list");
        r.set(OPEN_LIST, 4); r.run(2); r.set(OPEN_LIST, 0); r.run(2); check(r.get(SLOT_TO + 3) == D_RESO && r.get(OPEN_LIST) == 0, "close changes nothing");
        r.reports.clear(); r.ms(3000); check(r.reports.size() < 12, "an idle plugin reports little: %d in 3 s", (int)r.reports.size());
    }
    { // anything at all
        std::mt19937 g(3); Rig r; double top = 0; bool ok = true;
        for (int k = 0; k < 6000; ++k)
        {
            const int i = (int)(g() % COUNT); if (g() % 3) r.e->setParameter(r.e, i, (g() % 1001) / 1000.0f); if (i == SOUND) r.set(SOUND, (g() & 1) ? BOTH : INSIDE);
            if (k % 5 == 0) r.midi({{(int)(g() % 32), (int)(0x80 + 16 * (g() % 7)), (int)(g() % 128), (int)(g() % 128)}});
            if (k % 1500 == 0) { r.ti.flags ^= kVstTransportPlaying; r.ti.tempo = 40 + g() % 200; }
            if (k % 911 == 0) r.d(effSetProgram, 0, (int)(g() % 8));
            const int n = 32 + (int)(g() % 481); r.run(1, n); for (int j = 0; j < n; ++j) { ok &= std::isfinite(r.L[(size_t)j]) && std::isfinite(r.R[(size_t)j]); top = std::max(top, (double)std::fabs(r.L[(size_t)j])); }
        }
        check(ok && top <= 1.0, "fuzz: 6000 blocks of random everything, peak %.2f", top);
    }
    return finish("test_dsp");
}
