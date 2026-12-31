// The link, byte for byte, on the fake port (docs/DESIGN.md section g). Channel 1 unless a test says otherwise.
#include "rig.h"
#include <random>

static void same(Rig& r, const char* what, const std::string& want) { const std::string got = r.take(); check(got == want, "%s: %s%s%s", what, got.empty() ? "(nothing)" : got.substr(0, 150).c_str(), got == want ? "" : "   wanted ", got == want ? "" : want.empty() ? "(nothing)" : want.c_str()); }
static int count(const std::vector<hw::Msg>& v, int status) { int n = 0; for (auto& m : v) n += (m.d[0] & 0xF0) == status; return n; }

int main()
{
    if (getenv("PRINT_MAP"))
    {
        for (const Control& c : kControl) std::printf("%s %d %d\n", c.key, c.cc, c.param);
        return 0;
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.run(20); same(r, "loading, then Hardware", "");
        r.set(CUTOFF, 100); r.run(10); same(r, "Cutoff to 100", "B0 4A 64");
        r.set(CUTOFF, 100); r.run(10); same(r, "the same again", "");
        r.set(A_TUNE, 80); r.run(10); r.set(A_TUNE, 64); r.run(10); same(r, "Tune A 80, 64", "B0 46 50 B0 46 40");
        r.midi({{0, 0xB0, 64, 127}}); r.run(4); r.midi({{0, 0xB0, 64, 0}}); r.run(4); same(r, "pedal down, up", "B0 40 7F B0 40 00");
        r.set(FX1 + 4, 5); r.run(10); same(r, "FX1 Amount 5", "B0 19 05");
        r.set(PRESET_SEND, 1); r.ms(200); same(r, "Send Preset on 1", "B0 00 00 C0 00");
        check(r.get(PRESET_SEND) == 0, "the key springs back");
        r.set(PRESET, 242); r.ms(400); same(r, "preset 242", "B0 00 01 C0 71");
        r.set(PRESET, 512); r.ms(400); same(r, "preset 512", "B0 00 03 C0 7F");
        for (int n = 1; n < 40; ++n) { r.set(PRESET, n); r.run(1); }
        r.ms(400); same(r, "turning through 39 presets sends the last", "B0 00 00 C0 26");
        r.midi({{0, 0xB0, 0, 2}, {0, 0xC0, 5, 0}}); r.ms(200); same(r, "bank and program change on the track", "B0 00 02 C0 05");
        check(r.get(PRESET) == 262, "and the knob follows: %d", (int)r.get(PRESET));
        r.set(F_FM, 90); r.run(10); same(r, "Filter FM with Keys = 37", "");
        r.set(LK_KEYS, 1); r.run(10); r.set(F_FM, 91); r.run(10); same(r, "Filter FM with Keys = 49", "B0 4F 5B");
        r.on(60, 99); r.run(2); r.off(60); r.run(2); same(r, "a note", "90 3C 63 80 3C 00");
        r.midi({{0, 0xE0, 0, 80}, {0, 0xA0, 60, 44}, {0, 0xD0, 33, 0}}); r.run(4); same(r, "bend, key pressure, pressure", "A0 3C 2C E0 00 50 D0 21");
        r.midi({{0, 0xB0, 74, 7}}); r.run(4); same(r, "CC 74 on the track", "B0 4A 07");
        check(r.get(CUTOFF) == 7, "goes through the knob");
    }
    {
        Rig r; r.set(SOUND, BOTH); r.write_back = true; r.ms(2300); r.reports.clear(); r.out.clear();
        r.p->syncForTests().link.feed(0xB0, 74, 32); r.ms(300);
        int n = 0; for (int i : r.reports) n += i == CUTOFF;
        check(r.get(CUTOFF) == 32 && n == 1, "B0 4A 20 comes in: Cutoff %d, %d report", (int)r.get(CUTOFF), n);
        same(r, "and nothing goes out, also after the write-back", "");
        r.set(RESO, 50); r.run(6); r.out.clear(); r.p->syncForTests().link.feed(0xB0, 71, 50); r.p->syncForTests().link.feed(0xB0, 71, 48); r.run(10);
        check(r.get(RESO) == 50, "an echo within 150 ms does not move the knob: %d", (int)r.get(RESO));
        r.ms(200); r.p->syncForTests().link.feed(0xB0, 71, 48); r.run(4); check(r.get(RESO) == 48, "a later value does"); same(r, "still nothing out", "");
        r.p->syncForTests().link.feed(0xC0, 9, 0); r.run(4); check(r.get(PRESET) == 10, "a preset picked on the synth: %d", (int)r.get(PRESET)); same(r, "is not sent back", "");
        r.set(SOUND, HARDWARE); r.run(4); check(r.text(CUTOFF) == "--", "after it Cutoff reads \"%s\"", r.text(CUTOFF).c_str());
        r.p->syncForTests().link.feed(0xB0, 74, 66); r.run(4); check(r.text(CUTOFF) == "66", "and \"%s\" once reported", r.text(CUTOFF).c_str());
        r.set(LK_FOLLOW, 0); r.run(2); r.p->syncForTests().link.feed(0xB0, 74, 11); r.run(4); check(r.get(CUTOFF) == 66, "Follow off: stays");
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.ms(2300); r.out.clear();
        for (int k = 1; k < 8; ++k) { r.d(effSetProgram, 0, k); r.ms(200); }
        same(r, "picking seven programs", ""); check(r.get(SOUND) == HARDWARE, "a pick leaves Sound alone");
        r.set(LK_PROGRAMS, 1); r.run(2); r.d(effSetProgram, 0, 2); r.ms(400);
        int seen[128] = {}; for (auto& m : r.out) if (m.d[0] == 0xB0) ++seen[m.d[1]];
        int once = 0, more = 0; for (int s : seen) { once += s == 1; more += s > 1; }
        check(r.out.size() == 39 && once == 39 && !more && !seen[1] && !seen[64], "Programs To Synth: %d messages, %d CCs once", (int)r.out.size(), once);
        r.out.clear(); r.set(LK_SENDALL, 1); r.ms(100); check(r.out.size() == 39, "Send All: %d messages within 100 ms", (int)r.out.size());
        bool exact = true; for (auto& m : r.out) for (const Control& c : kControl) if (c.cc == m.d[1]) exact &= m.d[2] == (int)r.get(c.param);
        check(exact, "each with the value of its knob");
    }
    {
        Rig r; std::mt19937 g(5); const int blocks = (int)(60 * 44100 / 128); r.set(LK_PROGRAMS, 1); r.set(LK_CLOCK, 2);
        for (int k = 0; k < blocks; ++k)
        {
            const int i = (int)(g() % COUNT); if (i != SOUND) r.set(i, r.p->param(i).toPlain((g() % 1000) / 999.0f));
            if (k % 7 == 0) r.midi({{(int)(g() % 128), (int)(0x80 + 16 * (g() % 7)), (int)(g() % 128), (int)(g() % 128)}});
            if (k % 11 == 0) r.p->syncForTests().link.feed((uint8_t)(0x80 + 16 * (g() % 7)), g() & 127, g() & 127);
            if (k % 501 == 0) r.d(effSetProgram, 0, (int)(g() % 8));
            r.run();
        }
        same(r, "Inside: 60 s of random input", "");
    }
    {
        Rig r; int bad = 0;
        for (const Control& c : kControl) for (int v = 0; v < 128; ++v) { r.set(c.param, (float)v); const float n = r.e->getParameter(r.e, c.param); r.e->setParameter(r.e, c.param, n); bad += (int)r.get(c.param) != v; }
        check(bad == 0, "128 values x 42 controls through 0..1 and back: %d wrong", bad);
    }
    for (int bs : {32, 128, 512})
    {
        Rig r(true, 44100, bs); r.set(SOUND, HARDWARE); r.run(30); r.out.clear(); int last = 0; double at = 0;
        for (int k = 1; k <= 1000; ++k) { last = 1 + (k * 37) % 127; r.set(CUTOFF, (float)last); while (at < k * 44.1) { r.run(); at += bs; } }
        const int n = (int)r.out.size(); r.run(20);
        check(n <= 200 && r.out.back().d[2] == last && r.out.back().d[1] == 74, "1000 moves in 1 s, blocks of %d: %d messages, last %d of %d", bs, n, r.out.back().d[2], last);
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.ms(300); int msgs = 0;
        for (int k = 0; k < 1000; ++k) { for (const Control& c : kControl) if (c.param != PEDAL) r.set(c.param, (float)((k * 13 + c.cc) % 128)); r.run(); }
        msgs = count(r.out, 0xB0); check(msgs <= 500 * 1000 * 128 / 44100 + 8, "all 41 moving at once: %.0f CCs a second", msgs * 44100.0 / 128000);
        r.out.clear(); r.on(50); r.run(1); check(!r.out.empty() && r.out[0].d[0] == 0x90, "a note still goes first");
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.run(5); r.set(PRESET, 200); r.ms(400); r.set(CUTOFF, 90); r.set(RESO, 12); r.run(10); r.on(60); r.on(64); r.run(5); r.take();
        r.p->syncForTests().link.useFake(nullptr); r.run(10); r.off(60); r.set(RESO, 20); r.run(10);
        r.p->syncForTests().link.useFake(&r.out); r.run(1); r.on(67); r.run(1); r.ms(300);
        same(r, "unplugged with two notes held, plugged in again", "80 3C 00 80 40 00 B0 00 01 C0 47 90 43 64 B0 4A 5A B0 47 14");
        r.set(LK_RECALL, 0); r.p->syncForTests().link.useFake(nullptr); r.off(67); r.run(10); r.p->syncForTests().link.useFake(&r.out); r.ms(300);
        same(r, "with Recall off only the note is let go", "80 43 00");
    }
    {
        std::vector<uint8_t> st;
        { Rig r; r.set(SOUND, HARDWARE); r.run(5); r.set(PRESET, 3); r.ms(400); r.set(CUTOFF, 33); r.set(MACRO2, 9); r.run(20); void* q = nullptr; const VstIntPtr n = r.d(effGetChunk, 0, 0, &q); st.assign((uint8_t*)q, (uint8_t*)q + n); }
        Rig r; r.run(3); r.d(effSetChunk, 0, (VstIntPtr)st.size(), st.data()); r.ms(400);
        same(r, "a project comes back: preset, then what was known", "B0 00 00 C0 02 B0 4A 21 B0 76 09");
        check(r.text(CUTOFF) == "33" && r.text(RESO) == "--", "known \"%s\", unknown \"%s\"", r.text(CUTOFF).c_str(), r.text(RESO).c_str());
        for (size_t cut = 0; cut < st.size(); cut += 97) { r.d(effSetChunk, 0, (VstIntPtr)cut, st.data()); r.run(1); }
        check(true, "cut states load without harm");
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.run(5); r.on(60); r.run(3); r.take();
        r.set(LK_CHANNEL, 5); r.run(3); same(r, "changing the channel lets the note go on the old one", "80 3C 00");
        r.on(61); r.run(2); same(r, "and plays on the new one", "94 3D 64");
        r.set(LK_OUTPUT, 1); r.run(2); same(r, "changing the output", "84 3D 00"); r.on(62); r.run(2); r.take(); r.set(SOUND, INSIDE); r.run(2); same(r, "back to Inside", "84 3E 00");
        r.set(SOUND, BOTH); r.on(63); r.run(2); r.take(); r.d(effMainsChanged, 0, 0); r.d(effMainsChanged, 0, 1); r.run(2); same(r, "stopped and started by the host", "84 3F 00");
        r.on(64); r.midi({{0, 0xB0, 64, 127}}); r.run(2); r.take(); r.set(LK_PANIC, 1); r.run(20); const std::string s = r.take();
        check(s.rfind("84 40 00 B4 40 00 84 00 00 84 01 00", 0) == 0 && s.size() == 130 * 9 - 1, "Panic: the held note, the pedal, then all 128: %s ... (%d bytes)", s.substr(0, 40).c_str(), (int)(s.size() + 1) / 3);
        r.on(70); r.run(2); r.take(); r.d(effMainsChanged, 0, 0); std::vector<hw::Msg>* o = &r.out; (void)o; r.p->syncForTests().goodbye(); same(r, "unloading lets go", "84 46 00");
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.set(LK_CLOCK, 1); r.run(5); same(r, "Clock Out = Playing, stopped", "");
        r.ti.flags |= kVstTransportPlaying; r.ti.ppqPos = 0; r.run((int)(2 * 44100 / 128)); r.ti.flags &= ~kVstTransportPlaying; r.run(2);
        int ticks = 0; for (auto& m : r.out) ticks += m.d[0] == 0xF8;
        check(r.out.front().d[0] == 0xFA && r.out.back().d[0] == 0xFC && std::abs(ticks - 96) <= 1, "2 s at 120: start, %d clocks, stop", ticks);
        r.out.clear(); r.ti.flags |= kVstTransportPlaying; r.ti.ppqPos = 8; r.run(1); check(r.hex().rfind("F2 20 00 FB", 0) == 0, "from bar 3: position and continue");
    }
    {
        Rig r; r.set(SOUND, HARDWARE); r.set(LK_TYPES, 1); r.run(5); same(r, "Type By Macro on", "");
        r.set(A_TYPE, 22); r.run(10); r.set(B_TYPE, 0); r.set(MACRO1, 50); r.run(10); same(r, "the last type of A; Macro 1 itself is then silent", "B0 75 7F");
        Rig q; q.set(SOUND, HARDWARE); q.run(3); q.p->syncForTests().link.feed(0x90, 60, 80); q.on(60); q.ms(1100); check(q.text(D_LINK) == "Keys Twice", "a key that sounds twice is pointed out: %s", q.text(D_LINK).c_str());
    }
    return finish("test_link");
}
