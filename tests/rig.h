// A small host around the real plugin class: the same entry points the MPC uses, a transport we can set, and a list of what the
// plugin reported. write_back = true answers every report with a write of the same value, as the MPC does.
#pragma once
#define GC_PLUGIN_ENTRY(C)
#include "../src/Gremlinz.cpp"
#include <array>
#include <cstdarg>
#include <string>

static int g_fails = 0, g_checks = 0;
static void check(bool ok, const char* fmt, ...)
{
    ++g_checks; if (!ok) ++g_fails;
    char b[400]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a);
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", b);
}
static int finish(const char* name) { std::printf("%s: %d checks, %d failed\n", name, g_checks, g_fails); return g_fails ? 1 : 0; }

struct Rig
{
    typedef gc::PresetReporting<Gremlinz> P;
    AEffect* e; P* p; VstTimeInfo ti; std::vector<int> reports; bool write_back = false; int redraws = 0;
    std::vector<hw::Msg> out; int block = 128; double sr = 44100;
    std::vector<float> L, R, tailL, tailR; bool keep = false;
    static Rig*& me() { static Rig* r = nullptr; return r; }
    static VstIntPtr host(AEffect* ef, VstInt32 op, VstInt32 i, VstIntPtr, void*, float f)
    {
        Rig* r = me();
        if (op == audioMasterVersion) return 2400;
        if (op == audioMasterGetTime) return (VstIntPtr)&r->ti;
        if (op == audioMasterAutomate) { r->reports.push_back(i); if (r->write_back) ef->setParameter(ef, i, f); }
        if (op == audioMasterUpdateDisplay) ++r->redraws;
        return 0;
    }
    explicit Rig(bool fake = true, double rate = 44100, int bs = 128) : block(bs), sr(rate)
    {
        me() = this; std::memset(&ti, 0, sizeof ti); ti.flags = kVstTempoValid | kVstPpqPosValid; ti.tempo = 120; ti.sampleRate = sr;
        e = P::create(&host); p = static_cast<P*>(static_cast<mpc::Plugin*>(e->object));
        if (fake) p->syncForTests().link.useFake(&out);
        d(effOpen); d(effSetSampleRate, 0, 0, nullptr, (float)sr); d(effSetBlockSize, 0, 1024); d(effSetProgram, 0, 0); d(effMainsChanged, 0, 1);
        L.resize(4096); R.resize(4096);
    }
    ~Rig() { d(effMainsChanged, 0, 0); d(effClose); }
    VstIntPtr d(int op, int i = 0, VstIntPtr v = 0, void* ptr = nullptr, float f = 0) { return e->dispatcher(e, op, i, v, ptr, f); }
    void set(int i, float plain) { e->setParameter(e, i, p->param(i).toNormalised(plain)); }
    float get(int i) const { return p->get(i); }
    std::string text(int i) { char b[64] = ""; d(effGetParamDisplay, i, 0, b); return b; }
    void midi(std::vector<std::array<int, 4>> ev)          // offset, bytes
    {
        std::vector<VstMidiEvent> m(ev.size());
        std::vector<char> store(sizeof(VstEvents) + sizeof(void*) * (ev.size() + 1));
        VstEvents* v = (VstEvents*)store.data(); v->numEvents = (int)ev.size(); v->reserved = 0;
        for (size_t k = 0; k < ev.size(); ++k)
        {
            std::memset(&m[k], 0, sizeof m[k]); m[k].type = kVstMidiType; m[k].byteSize = sizeof(VstMidiEvent); m[k].deltaFrames = ev[k][0];
            for (int b = 0; b < 3; ++b) m[k].midiData[b] = (char)ev[k][(size_t)b + 1];
            VstEvent* pe = (VstEvent*)&m[k]; std::memcpy((char*)v->events + k * sizeof(void*), &pe, sizeof(void*));
        }
        d(effProcessEvents, 0, 0, v);
    }
    void on(int n, int vel = 100, int off = 0) { midi({{off, 0x90, n, vel}}); }
    void off(int n, int o = 0) { midi({{o, 0x80, n, 0}}); }
    void run(int blocks = 1, int frames = 0)
    {
        for (int k = 0; k < blocks; ++k)
        {
            const int n = frames ? frames : block; float* o[2] = {L.data(), R.data()};
            e->processReplacing(e, nullptr, o, n);
            if (ti.flags & kVstTransportPlaying) ti.ppqPos += n / sr * ti.tempo / 60;
            if (keep) { tailL.insert(tailL.end(), L.begin(), L.begin() + n); tailR.insert(tailR.end(), R.begin(), R.begin() + n); }
        }
    }
    void ms(double t) { run((int)(t * 0.001 * sr / block) + 1); }
    std::string hex() const { std::string s; char b[8]; for (const hw::Msg& m : out) for (int i = 0; i < m.n; ++i) { std::snprintf(b, sizeof b, "%s%02X", s.empty() ? "" : " ", m.d[i]); s += b; } return s; }
    std::string take() { std::string s = hex(); out.clear(); return s; }
};
