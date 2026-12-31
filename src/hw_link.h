// hw_link.h: talk to a hardware synth from an MPC plugin (GreasyCratez, MIT).
//
// The MPC throws a plugin's VST MIDI output away, so the plugin opens its own ALSA sequencer client, the way
// an earlier controller of ours did (confirmed on hardware). libasound is loaded with dlopen(),
// so the same library still loads on a PC, where the link just reports "not available".
//
// Routes:  Usb     the synth's own USB port, found by client name (hot plug, both directions)
//          DinA/B  the MPC's 5-pin ports, found as a kernel client's port called "MIDI Port A" / "B"
//          ViaMpc  a public port the MPC lists as a MIDI input, for the player to route with a MIDI track
//
// Threads:
//   audio   send(), poll(), beginBlock(). Never blocks, never allocates. Short messages are written straight to the sequencer
//           (a non-blocking write, as proven on the device); while a long SysEx is going out they wait in a small queue.
//   worker  opens, scans, connects, receives, sends SysEx, and calls the Listener. NEVER call the host from a Listener.
//   other   setRoute(), statusText(), queueSysex().
// The worker does nothing until the first beginBlock(): the MPC's scan instances never open a client.
//
// Master copy: GreasyCratez-Handbook/shared/hwlink. Never edit a copy in src/.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#define HW_LINK_ALSA 1
#include <dlfcn.h>
#include <poll.h>
#include <strings.h>
#else
#define HW_LINK_ALSA 0
#endif

namespace hw {

enum class Route { Usb = 0, DinA = 1, DinB = 2, ViaMpc = 3 };
enum class State { Idle = 0, NoAlsa, Searching, ConnectFailed, Connected };

struct Msg { uint8_t d[3]; uint8_t n; };

// Single producer, single consumer. N must be a power of two.
template <typename T, uint32_t N> class Ring
{
    static_assert((N & (N - 1)) == 0, "power of two");
public:
    bool push(const T& v)
    {
        const uint32_t w = w_.load(std::memory_order_relaxed);
        if (w - r_.load(std::memory_order_acquire) >= N) return false;
        q_[w & (N - 1)] = v;
        w_.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& v)
    {
        const uint32_t r = r_.load(std::memory_order_relaxed);
        if (r == w_.load(std::memory_order_acquire)) return false;
        v = q_[r & (N - 1)];
        r_.store(r + 1, std::memory_order_release);
        return true;
    }
    bool peek(T& v) const                     // consumer side
    {
        const uint32_t r = r_.load(std::memory_order_relaxed);
        if (r == w_.load(std::memory_order_acquire)) return false;
        v = q_[r & (N - 1)];
        return true;
    }
    bool empty() const { return r_.load(std::memory_order_acquire) == w_.load(std::memory_order_acquire); }
private:
    T q_[N];
    std::atomic<uint32_t> w_{0}, r_{0};
};

// Called on the worker thread only. Keep it a separate object from the plugin class: the worker may run while the plugin's most
// derived class is still being built (engineering.md, GC_PLUGIN_ENTRY trap).
struct Listener
{
    virtual ~Listener() = default;
    virtual void hwConnected() {}                                  // a new connection: the synth's values are unknown
    virtual void hwLost() {}
    virtual void hwClosing() {}                                    // still connected, the plugin is going away: queueSysex() a goodbye
    virtual void hwSysex(const uint8_t* /*F0..F7*/, int /*len*/) {}
    virtual void hwTick(uint32_t /*nowMs*/) {}                      // about every 20 ms: time-outs, handshakes, queueSysex()
};

struct Config
{
    const char* clientName = "Plugin";                             // shown in the MPC's MIDI lists; keep it unique
    std::vector<std::string> usbNames;                             // any of these inside the ALSA client name, any case
    int sysexChunk = 256;                                          // bytes per ALSA event
    int usbBytesPerSec = 20000, dinBytesPerSec = 2800;             // SysEx pacing (a DIN cable carries 3125)
    int maxSysexIn = 65536;
};

inline uint32_t nowMs()
{
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

#if HW_LINK_ALSA
namespace alsa {
// The kernel's struct snd_seq_event (a stable ABI), declared here so the build needs no ALSA headers.
struct Ev
{
    uint8_t type, flags, tag, queue;
    union { uint32_t tick; struct { int32_t sec, nsec; } real; } time;
    struct { uint8_t client, port; } source, dest;
    union
    {
        struct { uint8_t channel, note, velocity, offVelocity; uint32_t duration; } note;
        struct { uint8_t channel, unused[3]; uint32_t param; int32_t value; } ctl;
        struct __attribute__((packed)) { uint32_t len; void* ptr; } ext;
        uint8_t raw8[12];
    } data;
};
static_assert(sizeof(Ev) == 28, "snd_seq_event_t is 28 bytes");

enum : int
{
    kDuplex = 3, kNonblock = 1, kKernelClient = 2,
    kRead = 1 << 0, kWrite = 1 << 1, kSubsRead = 1 << 5, kSubsWrite = 1 << 6, kNoExport = 1 << 7,
    kGeneric = 1 << 1, kApplication = 1 << 20, kSubscribers = 254, kUnknown = 253, kDirect = 253, kVariable = 1 << 2,
    tNoteOn = 6, tNoteOff = 7, tKeyPress = 8, tCtl = 10, tPgm = 11, tChanPress = 12, tBend = 13, tSongPos = 20, tSongSel = 21,
    tStart = 30, tContinue = 31, tStop = 32, tClock = 36, tSensing = 42, tSysex = 130
};

struct Api
{
    bool ok = false;
    int (*open)(void**, const char*, int, int); int (*close)(void*); int (*setName)(void*, const char*); int (*clientId)(void*);
    int (*createPort)(void*, const char*, unsigned, unsigned); int (*output)(void*, Ev*); int (*input)(void*, Ev**);
    int (*connectTo)(void*, int, int, int); int (*connectFrom)(void*, int, int, int);
    int (*disconnectTo)(void*, int, int, int); int (*disconnectFrom)(void*, int, int, int);
    int (*pollCount)(void*, short); int (*pollFds)(void*, struct pollfd*, unsigned, short);
    int (*ciMalloc)(void**); void (*ciFree)(void*); void (*ciSetClient)(void*, int); int (*ciGetClient)(const void*);
    const char* (*ciGetName)(void*); int (*ciGetType)(const void*); int (*nextClient)(void*, void*); int (*anyClient)(void*, int, void*);
    int (*piMalloc)(void**); void (*piFree)(void*); void (*piSetClient)(void*, int); void (*piSetPort)(void*, int);
    int (*piGetPort)(const void*); const char* (*piGetName)(const void*); unsigned (*piGetCap)(const void*); int (*nextPort)(void*, void*);

    static const Api& get() { static const Api a = load(); return a; }
private:
    template <typename F> static bool sym(void* h, F& f, const char* name)
    {
        void* p = dlsym(h, name);
        std::memcpy(&f, &p, sizeof p);
        return p != nullptr;
    }
    static Api load()
    {
        Api a{};
        void* h = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (h == nullptr) return a;
        bool k = true;
        k &= sym(h, a.open, "snd_seq_open");                     k &= sym(h, a.close, "snd_seq_close");
        k &= sym(h, a.setName, "snd_seq_set_client_name");       k &= sym(h, a.clientId, "snd_seq_client_id");
        k &= sym(h, a.createPort, "snd_seq_create_simple_port"); k &= sym(h, a.output, "snd_seq_event_output_direct");
        k &= sym(h, a.input, "snd_seq_event_input");
        k &= sym(h, a.connectTo, "snd_seq_connect_to");          k &= sym(h, a.connectFrom, "snd_seq_connect_from");
        k &= sym(h, a.disconnectTo, "snd_seq_disconnect_to");    k &= sym(h, a.disconnectFrom, "snd_seq_disconnect_from");
        k &= sym(h, a.pollCount, "snd_seq_poll_descriptors_count"); k &= sym(h, a.pollFds, "snd_seq_poll_descriptors");
        k &= sym(h, a.ciMalloc, "snd_seq_client_info_malloc");   k &= sym(h, a.ciFree, "snd_seq_client_info_free");
        k &= sym(h, a.ciSetClient, "snd_seq_client_info_set_client"); k &= sym(h, a.ciGetClient, "snd_seq_client_info_get_client");
        k &= sym(h, a.ciGetName, "snd_seq_client_info_get_name"); k &= sym(h, a.ciGetType, "snd_seq_client_info_get_type");
        k &= sym(h, a.nextClient, "snd_seq_query_next_client");  k &= sym(h, a.anyClient, "snd_seq_get_any_client_info");
        k &= sym(h, a.piMalloc, "snd_seq_port_info_malloc");     k &= sym(h, a.piFree, "snd_seq_port_info_free");
        k &= sym(h, a.piSetClient, "snd_seq_port_info_set_client"); k &= sym(h, a.piSetPort, "snd_seq_port_info_set_port");
        k &= sym(h, a.piGetPort, "snd_seq_port_info_get_port");  k &= sym(h, a.piGetName, "snd_seq_port_info_get_name");
        k &= sym(h, a.piGetCap, "snd_seq_port_info_get_capability"); k &= sym(h, a.nextPort, "snd_seq_query_next_port");
        a.ok = k;
        return a;
    }
};

inline bool encode(const uint8_t* m, int n, Ev& e)
{
    std::memset(&e, 0, sizeof e);
    if (n < 1) return false;
    const uint8_t st = m[0] & 0xF0, ch = m[0] & 0x0F, a = n > 1 ? m[1] & 127 : 0, b = n > 2 ? m[2] & 127 : 0;
    auto note = [&](int t) { e.type = (uint8_t)t; e.data.note.channel = ch; e.data.note.note = a; e.data.note.velocity = b; };
    auto ctl = [&](int t, uint32_t p, int v) { e.type = (uint8_t)t; e.data.ctl.channel = ch; e.data.ctl.param = p; e.data.ctl.value = v; };
    switch (st)
    {
        case 0x80: if (n < 3) return false; note(tNoteOff); return true;
        case 0x90: if (n < 3) return false; note(tNoteOn); return true;
        case 0xA0: if (n < 3) return false; note(tKeyPress); return true;
        case 0xB0: if (n < 3) return false; ctl(tCtl, a, b); return true;
        case 0xC0: if (n < 2) return false; ctl(tPgm, 0, a); return true;
        case 0xD0: if (n < 2) return false; ctl(tChanPress, 0, a); return true;
        case 0xE0: if (n < 3) return false; ctl(tBend, 0, (a | (b << 7)) - 8192); return true;
        default: break;
    }
    switch (m[0])
    {
        case 0xF2: if (n < 3) return false; ctl(tSongPos, 0, a | (b << 7)); e.data.ctl.channel = 0; return true;
        case 0xF8: e.type = tClock; return true;
        case 0xFA: e.type = tStart; return true;
        case 0xFB: e.type = tContinue; return true;
        case 0xFC: e.type = tStop; return true;
        default: return false;
    }
}

inline bool decode(const Ev& e, Msg& m)
{
    auto three = [&](int st, int a, int b) { m.d[0] = (uint8_t)st; m.d[1] = (uint8_t)(a & 127); m.d[2] = (uint8_t)(b & 127); m.n = 3; return true; };
    auto two = [&](int st, int a) { m.d[0] = (uint8_t)st; m.d[1] = (uint8_t)(a & 127); m.d[2] = 0; m.n = 2; return true; };
    auto one = [&](int st) { m.d[0] = (uint8_t)st; m.d[1] = m.d[2] = 0; m.n = 1; return true; };
    const auto& n = e.data.note; const auto& c = e.data.ctl;
    switch (e.type)
    {
        case tNoteOn:    return three(0x90 | (n.channel & 15), n.note, n.velocity);
        case tNoteOff:   return three(0x80 | (n.channel & 15), n.note, n.velocity);
        case tKeyPress:  return three(0xA0 | (n.channel & 15), n.note, n.velocity);
        case tCtl:       return c.param < 128 ? three(0xB0 | (c.channel & 15), (int)c.param, c.value) : false;
        case tPgm:       return two(0xC0 | (c.channel & 15), c.value);
        case tChanPress: return two(0xD0 | (c.channel & 15), c.value);
        case tBend:      { const int v = c.value + 8192; return three(0xE0 | (c.channel & 15), v & 127, (v >> 7) & 127); }
        case tSongPos:   return three(0xF2, c.value & 127, (c.value >> 7) & 127);
        case tClock:     return one(0xF8);
        case tStart:     return one(0xFA);
        case tContinue:  return one(0xFB);
        case tStop:      return one(0xFC);
        default:         return false;
    }
}
} // namespace alsa
#endif

class Link
{
public:
    explicit Link(const Config& c, Listener* l = nullptr) : cfg_(c), listener_(l)
    {
        std::memset(name_, 0, sizeof name_);
#if HW_LINK_ALSA
        worker_ = std::thread([this] { work(); });
#else
        (void)listener_;
#endif
    }
    ~Link() { stop(); }
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    // Join the worker. Call it first in the plugin's destructor, before anything the Listener touches goes away.
    void stop()
    {
        run_.store(false);
        if (worker_.joinable()) worker_.join();
#if HW_LINK_ALSA
        if (seq_ != nullptr) { ready_.store(false); alsa::Api::get().close(seq_); seq_ = nullptr; }
#endif
    }

    // ---- audio thread ----
    void beginBlock()                          // once at the top of process()
    {
        if (!active_.load(std::memory_order_relaxed)) active_.store(true);
        drainHeld();
    }
    bool up() const { return fake_ != nullptr || state_.load(std::memory_order_acquire) == (int)State::Connected; }
    // Goes up by one with every new connection: compare with your last value and resend what should be recalled.
    uint32_t connection() const { return connection_.load(std::memory_order_acquire); }
    bool send(const uint8_t* m, int n)
    {
        if (n < 1 || n > 3) return false;
        Msg x{{m[0], n > 1 ? m[1] : (uint8_t)0, n > 2 ? m[2] : (uint8_t)0}, (uint8_t)n};
        if (fake_ != nullptr) { fake_->push_back(x); return true; }
        if (!up()) return false;
        drainHeld();
        if (!held_.empty() || !sendNow(x))
        {
            if (!held_.push(x)) { errors_.fetch_add(1, std::memory_order_relaxed); return false; }
        }
        return true;
    }
    bool send(uint8_t a, uint8_t b, uint8_t c) { const uint8_t m[3] = {a, b, c}; return send(m, 3); }
    bool send(uint8_t a, uint8_t b) { const uint8_t m[2] = {a, b}; return send(m, 2); }
    bool poll(Msg& m) { return in_.pop(m); }   // the next short message from the synth

    // ---- any thread but the audio thread ----
    void setRoute(Route r) { route_.store((int)r); }              // a plain store: also fine on the audio thread
    Route route() const { return (Route)route_.load(); }
    bool queueSysex(const uint8_t* d, size_t n)
    {
        if (n < 2 || d[0] != 0xF0 || d[n - 1] != 0xF7) return false;
        std::lock_guard<std::mutex> g(outLock_);
        if (outQ_.size() >= 256) return false;
        outQ_.emplace_back(d, d + n);
        return true;
    }
    void clearSysex() { std::lock_guard<std::mutex> g(outLock_); outQ_.clear(); }
    size_t sysexWaiting() { std::lock_guard<std::mutex> g(outLock_); return outQ_.size(); }

    State state() const { return (State)state_.load(std::memory_order_acquire); }
    int sent() const { return sent_.load(); }
    int received() const { return received_.load(); }
    int errors() const { return errors_.load(); }
    int lastError() const { return lastError_.load(); }
    // Lock-free, no allocation: safe wherever the host asks for a value's text.
    void statusText(char* b, size_t n) const
    {
        const char* nm = name_[nameIdx_.load(std::memory_order_acquire)];
        switch (state())
        {
            case State::Idle:          std::snprintf(b, n, "Starting"); break;
            case State::NoAlsa:        std::snprintf(b, n, "MPC only"); break;
            case State::Searching:     std::snprintf(b, n, route() == Route::Usb ? "Plug in by USB" : "Port not found"); break;
            case State::ConnectFailed: std::snprintf(b, n, "Failed (%d)", lastError()); break;
            case State::Connected:     std::snprintf(b, n, "%s", nm); break;
        }
    }

    // ---- tests ----
    void useFake(std::vector<Msg>* capture) { fake_ = capture; if (capture) connection_.fetch_add(1); }
    bool feed(uint8_t a, uint8_t b, uint8_t c) { return in_.push(Msg{{a, b, c}, 3}); }

private:
    void setState(State s) { state_.store((int)s, std::memory_order_release); }
    void setName(const char* s)
    {
        const int i = 1 - nameIdx_.load(std::memory_order_relaxed);
        std::snprintf(name_[i], sizeof name_[i], "%s", s);
        nameIdx_.store(i, std::memory_order_release);
    }

    void drainHeld()
    {
        Msg x;
        if (!up()) { while (held_.pop(x)) {} return; }
        while (held_.peek(x) && sendNow(x)) held_.pop(x);          // taken off only once it is out: order kept, nothing lost
    }

    // False only while a long SysEx owns the wire. A failed write is counted and dropped: retrying would delay every later note.
    bool sendNow(const Msg& x)
    {
#if HW_LINK_ALSA
        inSend_.store(true, std::memory_order_seq_cst);
        if (sysexBusy_.load(std::memory_order_seq_cst) || !ready_.load(std::memory_order_acquire))
        {
            inSend_.store(false, std::memory_order_seq_cst);
            return false;
        }
        alsa::Ev e;
        if (alsa::encode(x.d, x.n, e))
        {
            address(e);
            const int r = alsa::Api::get().output(seq_, &e);
            if (r < 0) { errors_.fetch_add(1, std::memory_order_relaxed); lastError_.store(r, std::memory_order_relaxed); }
            else sent_.fetch_add(1, std::memory_order_relaxed);
        }
        inSend_.store(false, std::memory_order_seq_cst);
        return true;
#else
        (void)x;
        return true;
#endif
    }

#if HW_LINK_ALSA
    void address(alsa::Ev& e) const
    {
        e.source.port = (uint8_t)(route_.load(std::memory_order_relaxed) == (int)Route::ViaMpc ? portPublic_ : portOut_);
        e.dest.client = alsa::kSubscribers;
        e.dest.port = alsa::kUnknown;
        e.queue = alsa::kDirect;
    }
    static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

    bool openClient()
    {
        const alsa::Api& A = alsa::Api::get();
        if (!A.ok || A.open(&seq_, "default", alsa::kDuplex, alsa::kNonblock) < 0) { seq_ = nullptr; return false; }
        void* ci = nullptr;
        char nm[64];
        std::snprintf(nm, sizeof nm, "%.50s", cfg_.clientName);
        if (A.ciMalloc(&ci) >= 0)                                  // one client name per instance
        {
            for (int k = 2; k < 10; ++k)
            {
                bool taken = false;
                A.ciSetClient(ci, -1);
                while (A.nextClient(seq_, ci) >= 0) if (!std::strcmp(A.ciGetName(ci), nm)) { taken = true; break; }
                if (!taken) break;
                std::snprintf(nm, sizeof nm, "%.50s %d", cfg_.clientName, k);
            }
            A.ciFree(ci);
        }
        A.setName(seq_, nm);
        std::snprintf(client_, sizeof client_, "%s", nm);
        self_ = A.clientId(seq_);
        const unsigned type = alsa::kGeneric | alsa::kApplication;
        // The first two are private: the MPC cannot subscribe, so nothing loops back into a track.
        portOut_ = A.createPort(seq_, "To Synth", alsa::kRead | alsa::kNoExport, type);
        portIn_ = A.createPort(seq_, "From Synth", alsa::kWrite | alsa::kNoExport, type);
        portPublic_ = A.createPort(seq_, "MIDI Out", alsa::kRead | alsa::kSubsRead, type);
        if (portOut_ < 0 || portIn_ < 0 || portPublic_ < 0) { A.close(seq_); seq_ = nullptr; return false; }
        ready_.store(true, std::memory_order_release);
        return true;
    }

    bool find(Route r, int& client, int& pw, int& pr, char* nm, size_t nn)
    {
        const alsa::Api& A = alsa::Api::get();
        void *ci = nullptr, *pi = nullptr;
        if (A.ciMalloc(&ci) < 0) return false;
        if (A.piMalloc(&pi) < 0) { A.ciFree(ci); return false; }
        bool found = false;
        A.ciSetClient(ci, -1);
        while (!found && A.nextClient(seq_, ci) >= 0)
        {
            const int c = A.ciGetClient(ci);
            // Kernel clients are real hardware; the MPC's own client mirrors every port under the same name.
            if (c == self_ || A.ciGetType(ci) != alsa::kKernelClient) continue;
            const char* cn = A.ciGetName(ci);
            bool match = r != Route::Usb;
            if (r == Route::Usb) for (const std::string& s : cfg_.usbNames) if (strcasestr(cn, s.c_str()) != nullptr) match = true;
            if (!match) continue;
            int w = -1, rd = -1;
            A.piSetClient(pi, c);
            A.piSetPort(pi, -1);
            while (A.nextPort(seq_, pi) >= 0)
            {
                const unsigned cap = A.piGetCap(pi);
                if (r != Route::Usb && strcasestr(A.piGetName(pi), r == Route::DinA ? "MIDI Port A" : "MIDI Port B") == nullptr) continue;
                if (w < 0 && (cap & alsa::kWrite) && (cap & alsa::kSubsWrite)) { w = A.piGetPort(pi); std::snprintf(nm, nn, "%s", r == Route::Usb ? cn : A.piGetName(pi)); }
                if (rd < 0 && (cap & alsa::kRead) && (cap & alsa::kSubsRead)) rd = A.piGetPort(pi);
            }
            if (w >= 0) { client = c; pw = w; pr = rd; found = true; }
        }
        A.piFree(pi);
        A.ciFree(ci);
        return found;
    }

    bool alive()
    {
        const alsa::Api& A = alsa::Api::get();
        void* ci = nullptr;
        if (A.ciMalloc(&ci) < 0) return true;
        const bool ok = A.anyClient(seq_, dev_, ci) >= 0 && A.ciGetType(ci) == alsa::kKernelClient && !std::strcmp(A.ciGetName(ci), devClientName_);
        A.ciFree(ci);
        return ok;
    }
    void rememberClientName()
    {
        const alsa::Api& A = alsa::Api::get();
        void* ci = nullptr;
        devClientName_[0] = 0;
        if (A.ciMalloc(&ci) < 0) return;
        if (A.anyClient(seq_, dev_, ci) >= 0) std::snprintf(devClientName_, sizeof devClientName_, "%s", A.ciGetName(ci));
        A.ciFree(ci);
    }

    void drop(bool disconnect)
    {
        const alsa::Api& A = alsa::Api::get();
        const bool was = state() == State::Connected;
        setState(State::Searching);
        if (disconnect && dev_ >= 0)
        {
            A.disconnectTo(seq_, portOut_, dev_, devW_);
            if (devR_ >= 0) A.disconnectFrom(seq_, portIn_, dev_, devR_);
        }
        dev_ = -1;
        sysexIn_.clear();
        if (was && listener_ != nullptr) listener_->hwLost();
    }
    void connected(const char* nm)
    {
        setName(nm);
        setState(State::Connected);
        connection_.fetch_add(1, std::memory_order_acq_rel);
        if (listener_ != nullptr) listener_->hwConnected();
    }

    void scan()
    {
        const alsa::Api& A = alsa::Api::get();
        const Route r = route();
        if ((int)r != lastRoute_) { drop(true); lastRoute_ = (int)r; }
        if (r == Route::ViaMpc)
        {
            if (state() != State::Connected) { char b[80]; std::snprintf(b, sizeof b, "In: %.40s", client_); connected(b); }
            return;
        }
        if (dev_ >= 0 && !alive()) drop(false);                    // unplugged: the kernel dropped the connections too
        if (dev_ >= 0) return;
        int c = -1, w = -1, rd = -1;
        char nm[64] = "";
        if (!find(r, c, w, rd, nm, sizeof nm)) { setState(State::Searching); return; }
        const int e = A.connectTo(seq_, portOut_, c, w);
        if (e < 0 && e != -16 /* EBUSY: already connected */) { lastError_.store(e); setState(State::ConnectFailed); return; }
        if (rd >= 0) A.connectFrom(seq_, portIn_, c, rd);          // it still plays if this one fails
        dev_ = c; devW_ = w; devR_ = rd;
        rememberClientName();
        connected(nm);
    }

    void receive()
    {
        const alsa::Api& A = alsa::Api::get();
        for (int k = 0; k < 512; ++k)
        {
            alsa::Ev* e = nullptr;
            const int r = A.input(seq_, &e);
            if (r == -28 /* ENOSPC: the kernel dropped events */) { errors_.fetch_add(1); sysexIn_.clear(); continue; }
            if (r < 0 || e == nullptr) return;
            if (e->dest.port != portIn_) continue;
            if (e->type == alsa::tSysex)
            {
                const uint8_t* p = nullptr; uint32_t len = 0;
                void* q = nullptr;
                std::memcpy(&len, reinterpret_cast<const uint8_t*>(&e->data), 4);
                std::memcpy(&q, reinterpret_cast<const uint8_t*>(&e->data) + 4, sizeof q);
                p = static_cast<const uint8_t*>(q);
                len &= 0x3fffffffu;
                if (p != nullptr) takeSysex(p, len);
                continue;
            }
            Msg m;
            if (alsa::decode(*e, m)) { received_.fetch_add(1, std::memory_order_relaxed); in_.push(m); }   // full: the oldest news wins
        }
    }
    void takeSysex(const uint8_t* p, uint32_t n)                   // chunks of any size into whole messages
    {
        for (uint32_t i = 0; i < n; ++i)
        {
            const uint8_t b = p[i];
            if (b == 0xF0) sysexIn_.clear();
            else if (sysexIn_.empty()) continue;                   // the middle of something we did not see begin
            if (b >= 0xF8) continue;                               // realtime bytes may sit inside
            if ((b & 0x80) && b != 0xF0 && b != 0xF7) { sysexIn_.clear(); continue; }
            sysexIn_.push_back(b);
            if ((int)sysexIn_.size() > cfg_.maxSysexIn) { sysexIn_.clear(); continue; }
            if (b == 0xF7)
            {
                received_.fetch_add(1, std::memory_order_relaxed);
                if (listener_ != nullptr) listener_->hwSysex(sysexIn_.data(), (int)sysexIn_.size());
                sysexIn_.clear();
            }
        }
    }

    void sendSysex(bool closing = false)                           // at most one whole message per pass
    {
        if (state() != State::Connected) return;
        std::vector<uint8_t> m;
        {
            std::lock_guard<std::mutex> g(outLock_);
            if (outQ_.empty()) return;
            m = std::move(outQ_.front());
            outQ_.pop_front();
        }
        const alsa::Api& A = alsa::Api::get();
        sysexBusy_.store(true, std::memory_order_seq_cst);         // from here the audio thread queues its messages...
        while (inSend_.load(std::memory_order_seq_cst)) std::this_thread::yield();   // ...and any write under way finishes
        const int rate = (route() == Route::Usb) ? cfg_.usbBytesPerSec : cfg_.dinBytesPerSec;
        size_t at = 0;
        int tries = 0;
        bool ok = true;
        while (at < m.size() && (closing || run_.load()))
        {
            const size_t n = std::min((size_t)cfg_.sysexChunk, m.size() - at);
            alsa::Ev e;
            std::memset(&e, 0, sizeof e);
            e.type = alsa::tSysex;
            e.flags = alsa::kVariable;
            const uint32_t len = (uint32_t)n; void* ptr = m.data() + at;
            std::memcpy(reinterpret_cast<uint8_t*>(&e.data), &len, 4);
            std::memcpy(reinterpret_cast<uint8_t*>(&e.data) + 4, &ptr, sizeof ptr);
            address(e);
            const int r = A.output(seq_, &e);
            if (r == -11 /* EAGAIN: the pool is full */ && ++tries < 200) { nap(5); continue; }
            if (r < 0) { errors_.fetch_add(1); lastError_.store(r); ok = false; break; }
            tries = 0;
            at += n;
            nap(1 + (int)(n * 1000 / (size_t)(rate > 0 ? rate : 1)));
        }
        if (ok) sent_.fetch_add(1, std::memory_order_relaxed);
        sysexBusy_.store(false, std::memory_order_seq_cst);
    }

    void work()
    {
        while (run_.load() && !active_.load()) nap(30);
        if (!run_.load()) return;
        if (!openClient()) { setState(State::NoAlsa); return; }
        setState(State::Searching);
        const alsa::Api& A = alsa::Api::get();
        std::vector<struct pollfd> fds((size_t)std::max(1, A.pollCount(seq_, POLLIN)));
        uint32_t nextScan = nowMs();
        while (run_.load())
        {
            const uint32_t t = nowMs();
            if ((int32_t)(t - nextScan) >= 0 || (int)route() != lastRoute_) { scan(); nextScan = t + 500; }
            A.pollFds(seq_, fds.data(), (unsigned)fds.size(), POLLIN);
            ::poll(fds.data(), fds.size(), 20);
            receive();
            if (listener_ != nullptr) listener_->hwTick(nowMs());
            sendSysex();
        }
        if (listener_ != nullptr && state() == State::Connected)
        {
            clearSysex();                                          // only the goodbye goes out, so unloading stays quick
            listener_->hwClosing();
            for (int k = 0; k < 4 && sysexWaiting() > 0; ++k) sendSysex(true);
        }
        drop(true);
    }

    void* seq_ = nullptr;
    int self_ = -1, portOut_ = -1, portIn_ = -1, portPublic_ = -1, dev_ = -1, devW_ = -1, devR_ = -1, lastRoute_ = -1;
    char client_[64] = "", devClientName_[80] = "";
    std::vector<uint8_t> sysexIn_;
#endif

    Config cfg_;
    Listener* listener_;
    std::atomic<bool> run_{true}, active_{false}, ready_{false}, sysexBusy_{false}, inSend_{false};
    std::atomic<int> route_{0}, state_{0}, sent_{0}, received_{0}, errors_{0}, lastError_{0}, nameIdx_{0};
    std::atomic<uint32_t> connection_{0};
    char name_[2][96];
    Ring<Msg, 1024> in_;
    Ring<Msg, 1024> held_;                                         // audio thread on both ends
    std::mutex outLock_;                                           // never taken by the audio thread
    std::deque<std::vector<uint8_t>> outQ_;
    std::vector<Msg>* fake_ = nullptr;
    std::thread worker_;                                           // last: everything above exists before it starts
};

// What is waiting to go to the synth: only the newest value of each parameter, sent at a rate the synth can take, and no echo.
// set() from any thread; everything else on the audio thread.
template <int N> class ParamPump
{
public:
    ParamPump() { forget(); for (auto& w : want_) w.store(kNone); }
    // burst: the most bytes in one block. 12 = one NRPN a block, for a synth that drops them when they come too fast.
    void setRate(int bytesPerSec, int burst = 96) { rate_ = bytesPerSec; burst_ = burst; }
    void set(int i, int v) { want_[i].store(v, std::memory_order_release); }
    void forget() { for (int i = 0; i < N; ++i) { sent_[i] = kNone; at_[i] = 0; } }   // a new connection: nothing is known any more
    void clear() { for (auto& w : want_) w.store(kNone); }
    bool waiting() const { for (const auto& w : want_) if (w.load(std::memory_order_relaxed) != kNone) return true; return false; }
    // emit(i, value) sends one parameter and returns the bytes it used.
    template <typename F> void pump(double seconds, uint32_t now, F&& emit)
    {
        credit_ = std::min(credit_ + seconds * rate_, (double)burst_);
        for (int k = 0; k < N && credit_ > 0; ++k)
        {
            const int i = next_;
            next_ = next_ + 1 < N ? next_ + 1 : 0;
            if (want_[i].load(std::memory_order_relaxed) == kNone) continue;       // a plain read: an exchange per slot costs too much on ARM
            const int v = want_[i].exchange(kNone, std::memory_order_acq_rel);
            if (v == kNone || v == sent_[i]) continue;
            credit_ -= emit(i, v);
            sent_[i] = v;
            at_[i] = now | 1u;
        }
    }
    // A value from the synth: true when it is news (show it), false when it is our own echo or older than the player's hand.
    bool incoming(int i, int v, uint32_t now, uint32_t quietMs = 200)
    {
        if (want_[i].load(std::memory_order_acquire) != kNone) return false;
        if (at_[i] != 0 && now - at_[i] < quietMs) return false;
        if (sent_[i] == v) return false;
        sent_[i] = v;
        return true;
    }
    static constexpr int kNone = -0x40000000;
private:
    std::atomic<int> want_[N];
    int sent_[N];
    uint32_t at_[N];
    int next_ = 0, rate_ = 3000, burst_ = 96;
    double credit_ = 0;
};

// NRPN out: 99, 98, 6, 38. Returns the bytes used.
template <typename L> inline int sendNrpn(L& link, int ch, int msb, int lsb, int dataMsb, int dataLsb)
{
    const uint8_t s = (uint8_t)(0xB0 | (ch & 15));
    link.send(s, 99, (uint8_t)(msb & 127)); link.send(s, 98, (uint8_t)(lsb & 127));
    link.send(s, 6, (uint8_t)(dataMsb & 127)); link.send(s, 38, (uint8_t)(dataLsb & 127));
    return 12;
}

// NRPN in, one channel. feed() is true when a whole value has arrived.
class NrpnReader
{
public:
    explicit NrpnReader(bool waitForLsb = true) : lsbNeeded_(waitForLsb) {}
    bool isNrpnCc(int cc) const { return cc == 99 || cc == 98 || cc == 6 || cc == 38; }
    bool feed(int cc, int v)
    {
        switch (cc)
        {
            case 99: msb = v; dataMsb = dataLsb = -1; return false;
            case 98: lsb = v; dataMsb = dataLsb = -1; return false;
            case 101: case 100: msb = lsb = -1; return false;      // an RPN: not ours
            case 6: dataMsb = v; dataLsb = lsbNeeded_ ? -1 : 0; return !lsbNeeded_ && msb >= 0 && lsb >= 0;
            case 38: dataLsb = v; return msb >= 0 && lsb >= 0 && dataMsb >= 0;
            default: return false;
        }
    }
    int msb = -1, lsb = -1, dataMsb = -1, dataLsb = -1;
private:
    bool lsbNeeded_;
};

} // namespace hw
