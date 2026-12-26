// waits_host.cpp - calls the built Nioh3EngineFix.asi's wait hooks, tick governor, online guard and 30 s stats lines with a fake
// clock and fake wait functions and writes down what they do (tests/waits_golden.py builds and drives it; not a game test).
//
// golden_host.cpp maps the image and runs the real install. Afterwards the .asi's imports for the clock and the waits are replaced
// too, and functions and variables are found by their .pdb names, so the test does not care which file they live in.
// Nothing here waits for real: a wait moves the fake clock by the time asked for plus g_late.
#define wmain golden_wmain
#include "golden_host.cpp"
#undef wmain
#include "../../perf/fgpace.h"
#include "../../shared/abi/present_abi.h"
#include "../../shared/abi/probe_abi.h"

namespace {
// ---- names
struct Named { std::string full; uint64_t at; };
std::multimap<std::string, Named> g_named, g_public;
BOOL CALLBACK OnNamed(PSYMBOL_INFO si, ULONG, PVOID) {
    const std::string n(si->Name, si->NameLen);
    if (n.empty()) return TRUE;
    if (n[0] == '?') {  // an exported-between-files name: all there is for one whose object was not compiled again (Find takes it last)
        char plain[512];
        if (!UnDecorateSymbolName(n.c_str(), plain, sizeof plain, UNDNAME_NAME_ONLY)) return TRUE;
        const std::string p(plain);
        const size_t c = p.rfind("::");
        g_public.emplace(c == std::string::npos ? p : p.substr(c + 2), Named{p, si->Address});
        return TRUE;
    }
    const size_t c = n.rfind("::");
    g_named.emplace(c == std::string::npos ? n : n.substr(c + 2), Named{n, si->Address});
    return TRUE;
}
uint64_t Find(const char* name, const char* in = "") {
    uint64_t at = 0;
    for (const auto* names : {&g_named, &g_public}) {
        if (at) break;
        const auto r = names->equal_range(name);
        for (auto i = r.first; i != r.second; ++i) {
            if (i->second.full.find(in) == std::string::npos || i->second.at == at) continue;
            if (at) { fprintf(stderr, "%s: two symbols with this name\n", name); Die(5, "ambiguous symbol"); }
            at = i->second.at;
        }
    }
    if (!at) { fprintf(stderr, "%s %s: no such symbol in the .pdb\n", in, name); Die(5, "missing symbol"); }
    return at;
}
template <class T> volatile T& V(const char* name, const char* in = "") {
    static std::map<std::string, uint64_t> seen;
    uint64_t& a = seen[std::string(in) + name];
    if (!a) a = Find(name, in);
    return *reinterpret_cast<volatile T*>(a);
}
template <class T> T Fn(const char* name) { return reinterpret_cast<T>(Find(name)); }

// ---- the fake clock: 10 MHz; every read costs 1 us
constexpr int64_t kFreq = 10000000;
int64_t g_q = 50000000, g_due = 0, g_late = 0;
bool g_timerOk = true, g_eventOk = true;
void (*g_onRead)() = nullptr;           // after each clock read
bool (*g_onSleep)(DWORD) = nullptr;     // a thread's Sleep: false = the test is over, end the thread
HANDLE const kL1T = (HANDLE)0x1110, kFgT = (HANDLE)0x1120, kDsT = (HANDLE)0x1130, kEvent = (HANDLE)0x1140;
const char* NameOf(HANDLE h) { return h == kL1T ? "L1-timer" : h == kFgT ? "F1-timer" : h == kDsT ? "DS-timer" : h == kEvent ? "fence-event" : "?"; }

BOOL WINAPI fQpc(LARGE_INTEGER* o) {
    o->QuadPart = g_q;
    g_q += 10;
    if (g_onRead) g_onRead();
    return TRUE;
}
BOOL WINAPI fQpf(LARGE_INTEGER* o) { o->QuadPart = kFreq; return TRUE; }
BOOL WINAPI fSetTimer(HANDLE h, const LARGE_INTEGER* due, LONG period, PTIMERAPCROUTINE fn, LPVOID, BOOL resume) {
    Textf("  SetWaitableTimer %s due %lld period %ld%s%s -> %s", NameOf(h), due->QuadPart, period, fn ? " APC" : "", resume ? " resume" : "",
          g_timerOk ? "ok" : "fails");
    g_due = -due->QuadPart;
    return g_timerOk;
}
DWORD WINAPI fWait(HANDLE h, DWORD ms) {
    Textf("  WaitForSingleObject %s %lu ms", NameOf(h), ms);
    g_q += (h == kEvent ? 7000 : g_due) + g_late;
    return WAIT_OBJECT_0;
}
DWORD WINAPI fMsgWait(DWORD n, const HANDLE*, DWORD ms, DWORD mask, DWORD fl) {
    Textf("  MsgWaitForMultipleObjectsEx %lu handles %lu ms mask %lX flags %lX", n, ms, mask, fl);
    g_q += ms * 10000;
    return WAIT_TIMEOUT;
}
void WINAPI fSleep(DWORD ms) {
    g_q += ms * 10000ll;
    g_clock += ms;
    if (!g_onSleep) { Textf("  Sleep %lu", ms); return; }
    if (!g_onSleep(ms)) ExitThread(0);
}
HANDLE WINAPI fCreateEvent(LPSECURITY_ATTRIBUTES, BOOL manual, BOOL set, LPCWSTR name) {
    Textf("  CreateEvent manual %d set %d%s -> %s", manual, set, name ? " named" : "", g_eventOk ? "ok" : "fails");
    return g_eventOk ? kEvent : nullptr;
}
struct Thread { LPTHREAD_START_ROUTINE fn; void* arg; };
std::vector<Thread> g_threadList;
HANDLE WINAPI fCreateThread(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD, LPDWORD tid) {
    g_threadList.push_back({fn, arg});
    if (tid) *tid = 4;
    return CreateEventW(nullptr, TRUE, TRUE, nullptr);
}

void Redirect(const char* name, void* to) {
    uint8_t* b = (uint8_t*)g_mod;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(b + reinterpret_cast<IMAGE_DOS_HEADER*>(b)->e_lfanew);
    int n = 0;
    for (auto i = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); i->Name; ++i) {
        auto ilt = reinterpret_cast<IMAGE_THUNK_DATA64*>(b + i->OriginalFirstThunk);
        auto iat = reinterpret_cast<void**>(b + i->FirstThunk);
        for (; ilt->u1.AddressOfData; ++ilt, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt->u1.Ordinal)) continue;
            if (strcmp(reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b + (uint32_t)ilt->u1.AddressOfData)->Name), name)) continue;
            DWORD o;
            VirtualProtect(iat, 8, PAGE_READWRITE, &o);
            *iat = to;
            VirtualProtect(iat, 8, o, &o);
            ++n;
        }
    }
    if (!n) { fprintf(stderr, "%s is not an import of the .asi\n", name); Die(5, "missing import"); }
}
void RunThread(LPTHREAD_START_ROUTINE fn, void* arg, bool (*step)(DWORD)) {
    g_onSleep = step;
    HANDLE h = CreateThread(nullptr, 0, fn, arg, 0, nullptr);
    if (!h || WaitForSingleObject(h, 120000) != WAIT_OBJECT_0) Die(8, "a thread of the .asi did not come back to Sleep in 120 s");
    CloseHandle(h);
    g_onSleep = nullptr;
}
void Case(const char* what) { Textf("%s", what); g_late = 0; }

// ---- a profiler that is asked for wait times
volatile long g_waitsOn = 1;
void WaitNote(int site, int64_t t0, int64_t t1) { Textf("  profiler: wait site %d, %lld ticks", site, t1 - t0); }

// ---- L1
void TestL1() {
    using L1 = int (*)(uint64_t, uint64_t, uint64_t, uint64_t);
    const L1 wait = Fn<L1>("L1Wait");
    auto& on = V<LONG>("g_l1Enable");
    auto& count = V<LONG>("g_l1Count");
    V<HANDLE>("g_l1Timer") = kL1T;
    Text("## L1: frame limiter sleep");
    Textf("margin %llu us, minimum sleep %llu us", V<uint64_t>("g_l1MarginUs"), V<uint64_t>("g_l1MinUs"));
    count = 0;
    auto go = [&](const char* what, uint64_t elapsed, uint64_t frame, uint64_t freq) {
        Case(what);
        const int r = wait(1000000 + elapsed, 1000000, frame, freq);
        Textf("  returns %d, sleeps %ld, switch %ld", r, count, on);
    };
    on = 0;
    go("switch off", 20000, 166667, kFreq);
    on = 1;
    go("clock frequency 0", 20000, 166667, 0);
    go("frame time already over", 166667, 166667, kFreq);
    go("frame time over by far", 900000, 166667, kFreq);
    go("60 fps, 2 ms used", 20000, 166667, kFreq);
    go("120 fps, 1 ms used", 10000, 83333, kFreq);
    go("exactly margin + minimum left", 151667, 166667, kFreq);
    go("one tick more than margin + minimum left", 151666, 166667, kFreq);
    go("clock of 3.58 MHz", 7000, 59659, 3579545);
    go("interval too long for the arithmetic", 0, ~0ull, 1000);
    V<uint64_t>("g_l1MarginUs") = 300;
    V<uint64_t>("g_l1MinUs") = 200;
    go("margin 300 us, minimum 200 us", 20000, 166667, kFreq);
    g_waitsOn = 0;
    go("no profiler", 20000, 166667, kFreq);
    g_waitsOn = 1;
    g_timerOk = false;
    go("the timer cannot be set: L1 switches itself off", 20000, 166667, kFreq);
    g_timerOk = true;
    go("the next frame", 20000, 166667, kFreq);
    on = 1;
}

// ---- W3
BOOL g_peekResult = FALSE;
BOOL WINAPI FakePeek(LPMSG, HWND w, UINT a, UINT b, UINT r) { Textf("  PeekMessageA window %llu %u %u %u -> %d", (uint64_t)w, a, b, r, g_peekResult); return g_peekResult; }
void TestW3() {
    using Peek = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
    const Peek peek = Fn<Peek>("hookPeek");
    static Peek slot = &FakePeek;
    V<Peek*>("g_peekSlot") = &slot;
    auto& on = V<LONG>("g_w3Enable");
    auto& sleep = V<LONG>("g_w3UseSleep");
    auto& ms = V<DWORD>("g_w3Ms");
    auto& count = V<LONG>("g_w3Count");
    Text("## W3: empty message queue");
    count = 0;
    auto go = [&](const char* what) {
        Case(what);
        MSG m{};
        m.message = WM_MOUSEMOVE;
        const BOOL r = peek(&m, (HWND)7, 1, 2, PM_REMOVE);
        Textf("  returns %d, message %X, waits %ld", r, m.message, count);
    };
    on = 1; sleep = 0; ms = 1;
    g_peekResult = TRUE;
    go("a message is there");
    g_peekResult = FALSE;
    go("queue empty");
    ms = 4;
    go("queue empty, 4 ms");
    sleep = 1;
    go("queue empty, Wine, 4 ms");
    ms = 0;
    go("queue empty, Wine, 0 ms");
    on = 0;
    go("switch off");
    on = 1; sleep = 0; ms = 1;
}

// ---- F1
void TestF1() {
    const auto wait = Fn<void (*)(int64_t)>("fgWait");
    auto& on = V<LONG>("g_fgEnable");
    auto& count = V<LONG>("g_fgCount");
    auto& spun = V<LONG64>("g_fgSpinTicks");
    auto& waits = V<LONG64>("g_fgPaceWaits");
    auto& trimOn = V<bool>("g_fgTrimOn");
    auto& trim = const_cast<fgpace::Trim&>(V<fgpace::Trim>("g_fgTrim"));
    V<HANDLE>("g_fgTimer") = kFgT;
    V<int64_t>("g_qpcFreq") = kFreq;
    V<int64_t>("g_fgMarginTicks") = 10000;
    V<int64_t>("g_fgThreshTicks") = 15000;
    V<int64_t>("g_fgMinTicks") = 5000;
    Text("## F1: frame generation pacing");
    count = 0; spun = 0; waits = 0; trimOn = false; on = 1;
    auto go = [&](const char* what, int64_t left, int64_t late) {
        Case(what);
        g_late = late;
        const int64_t s0 = spun, w0 = waits, target = g_q + left;
        wait(target);
        Textf("  back %lld ticks after the target, spun %lld, waits +%lld, sleeps %ld, switch %ld", g_q - 10 - target, spun - s0, waits - w0, count, on);
        if (trimOn) Textf("  margin %lld, raises %llu lowers %llu overshoots %llu", trim.margin, trim.raises, trim.lowers, trim.overshoots);
    };
    go("target already reached", 0, 0);
    go("0.5 ms left", 5000, 0);
    go("exactly margin + minimum left", 15000, 0);
    go("one tick more", 15001, 0);
    go("8 ms left", 80000, 0);
    go("8 ms left, the timer is 0.4 ms late", 80000, 4000);
    go("8 ms left, the timer is later than the target", 80000, 20000);
    go("1 s left or more", kFreq, 0);
    trim = fgpace::Trim();
    trim.Init(10000, 2000, 1000);
    trim.margin = 3000;
    trimOn = true;
    go("trim: on time", 80000, 0);
    go("trim: margin + minimum left", 8000, 0);
    go("trim: one tick more", 8001, 0);
    go("trim: late, near the margin", 80000, 2500);
    go("trim: later than the target", 80000, 30000);
    trimOn = false;
    on = 0;
    go("switch off", 80000, 0);
    on = 1;
    g_timerOk = false;
    go("the timer cannot be set: F1 switches itself off", 80000, 0);
    g_timerOk = true;
    go("the next frame", 80000, 0);
    on = 1;
}

// ---- W6
uint8_t g_w6Ctx[0x7800];
int g_w6ReadsLeft = 0, g_w6Rounds = 0;
void W6Read() { if (g_w6ReadsLeft && --g_w6ReadsLeft == 0) g_w6Ctx[0x7728] = 0; }
BOOL WINAPI FakeWaitOnAddress(volatile VOID* a, PVOID cmp, SIZE_T n, DWORD ms) {
    Textf("  WaitOnAddress %s, compare %u, %zu byte(s), %lu ms, waiting count %u", a == g_w6Ctx + 0x7728 ? "the flag" : "?", *(uint8_t*)cmp, n, ms,
          V<uint32_t>("w6_waiting"));
    g_q += ms * 10000;
    if (--g_w6Rounds <= 0) g_w6Ctx[0x7728] = 0;
    return TRUE;
}
void TestW6() {
    const auto wait = Fn<void (*)(uint8_t*)>("W6Wait");
    auto& on = V<uint32_t>("g_w6Enable");
    auto& spin = V<int64_t>("g_w6SpinTicks");
    auto& waits = V<LONG>("g_w6Waits");
    auto& sleeps = V<LONG>("g_w6Sleeps");
    auto& ticks = V<LONG64>("g_w6Ticks");
    using Woa = BOOL(WINAPI*)(volatile VOID*, PVOID, SIZE_T, DWORD);
    V<Woa>("g_waitOnAddress") = &FakeWaitOnAddress;
    V<DWORD>("g_w6TimeoutMs") = 3;
    spin = 500;
    waits = sleeps = 0; ticks = 0;
    Text("## W6: wait for the Present thread");
    g_onRead = &W6Read;
    auto go = [&](const char* what, bool flag, int reads, int rounds) {
        Case(what);
        g_w6Ctx[0x7728] = flag ? 5 : 0;
        g_w6ReadsLeft = reads;
        g_w6Rounds = rounds;
        const LONG64 t0 = ticks;
        wait(g_w6Ctx);
        Textf("  waits %ld, slept %ld, +%lld ticks, waiting count %u, flag %u", waits, sleeps, ticks - t0, V<uint32_t>("w6_waiting"), g_w6Ctx[0x7728]);
    };
    on = 0;
    go("switch off", true, 0, 1);
    on = 1;
    go("Present is already back", false, 0, 1);
    go("Present comes back while spinning", true, 10, 1);
    go("spin runs out, woken in the first round", true, 0, 1);
    go("spin runs out, three rounds", true, 0, 3);
    spin = 0;
    go("no spin", true, 0, 1);
    g_onRead = nullptr;
}

// ---- GF
HRESULT g_setEv = S_OK;
struct FakeFence { void** vt; };
HRESULT STDMETHODCALLTYPE FakeSetEvent(void*, UINT64 v, HANDLE e) { Textf("  SetEventOnCompletion value %llu %s -> %08lX", v, NameOf(e), g_setEv); return g_setEv; }
void TestGf() {
    const auto wait = Fn<void (*)(void**, uint64_t)>("GfWait");
    auto& on = V<uint32_t>("g_gfEnable");
    auto& tls = V<DWORD>("g_gfTls");
    auto& waits = V<long>("g_gfWaits");
    auto& back = V<long>("g_gfFallbacks");
    auto& ticks = V<long long>("g_gfTicks");
    static void* vt[16];
    for (void*& p : vt) p = (void*)&FdNo;
    vt[9] = (void*)&FakeSetEvent;
    static FakeFence f{vt};
    void* fence = &f;
    V<DWORD>("g_gfTimeoutMs") = 77;
    waits = back = 0; ticks = 0;
    Text("## GF: wait for the GPU fence");
    auto go = [&](const char* what, void** pf) {
        Case(what);
        const long long t0 = ticks;
        wait(pf, 42);
        Textf("  waits %ld, fallbacks %ld, +%lld ticks", waits, back, ticks - t0);
    };
    on = 0;
    go("switch off", &fence);
    on = 1;
    g_eventOk = false;
    go("no event can be made", &fence);
    g_eventOk = true;
    go("first wait on this thread makes its event", &fence);
    go("second wait uses the same event", &fence);
    go("no fence pointer", nullptr);
    void* none = nullptr;
    go("no fence", &none);
    g_setEv = E_FAIL;
    go("the fence refuses the event", &fence);
    g_setEv = S_OK;
    const DWORD t = tls;
    tls = TLS_OUT_OF_INDEXES;
    go("no thread slot", &fence);
    tls = t;
}

// ---- DS
void TestDs() {
    const auto qpc = Fn<BOOL (*)(LARGE_INTEGER*, int64_t)>("DsQpc");
    static uint8_t engine[0x40];
    static uint8_t* slot = engine;
    auto& engFreq = *reinterpret_cast<int64_t*>(engine + 0x18);
    auto& on = V<uint32_t>("g_dsEnable");
    auto& tid = V<LONG>("g_dsTid");
    auto& timer = V<HANDLE>("g_dsTimer");
    auto& slotVar = V<uint64_t>("g_dsTimerSlot");
    auto& adaptive = V<bool>("g_dsAdaptiveWake");
    auto& waits = V<long>("g_dsWaits");
    auto& ticks = V<long long>("g_dsTicks");
    auto& late = V<long>("g_dsLate");
    auto& skipped = V<long>("g_dsSkipped");
    auto& probes = V<long>("g_dsProbes");
    auto& over = V<long>("g_dsOvershootUs");
    auto& dq = V<uint32_t>("dp_dq_enable");
    auto& dqHave = V<bool>("g_dq", "drawprep");
    auto& dqUs = V<int>("g_dqUs", "drawprep");
    Text("## DS: the main loop's 1 ms retry spin");
    engFreq = kFreq;
    timer = kDsT; slotVar = (uint64_t)&slot; tid = 0; adaptive = false; dq = 0;
    V<int64_t>("g_qpcFreqDs") = kFreq;
    V<int64_t>("g_dsMarginUs") = 150;
    V<int64_t>("g_dsDqMarginUs") = 80;
    waits = late = skipped = probes = over = 0; ticks = 0;
    auto go = [&](const char* what, int64_t elapsed, int64_t lateBy = 0) {
        Case(what);
        g_late = lateBy;
        const int64_t t0 = g_q;
        const long long k0 = ticks;
        LARGE_INTEGER n{};
        const BOOL r = qpc(&n, t0 - elapsed);
        Textf("  returns %d, clock %lld ticks on, sleeps %ld, +%lld ticks, late %ld, skipped %ld, probes %ld, overshoot %ld us%s", r, n.QuadPart - t0, waits,
              ticks - k0, late, skipped, probes, over, tid == (LONG)GetCurrentThreadId() ? "" : ", not this thread's");
    };
    on = 0;
    go("switch off", 1000);
    on = 1;
    timer = nullptr;
    go("no timer", 1000);
    timer = kDsT;
    tid = 1;
    go("another thread owns the timer", 1000);
    tid = 0;
    slotVar = 0;
    go("engine timer not found on this build", 1000);
    slotVar = (uint64_t)&slot;
    slot = nullptr;
    go("engine timer not made yet", 1000);
    slot = engine;
    engFreq = 0;
    go("engine clock frequency 0", 1000);
    engFreq = kFreq;
    go("start lies in the future", -500);
    go("0.1 ms used", 1000);
    go("exactly 200 us left after the margin", 6500);
    go("one tick more", 6499);
    go("the millisecond is over", 12000);
    go("0.1 ms used, the timer wakes 0.5 ms late", 1000, 5000);
    engFreq = kFreq * 2;
    go("the engine counts twice as fast", 2000);
    engFreq = kFreq;
    g_timerOk = false;
    go("the timer cannot be set", 1000);
    g_timerOk = true;
    dqHave = true; dqUs = 200; dq = 1;
    go("DQ: 200 us quantum, 10 us used", 100);
    go("DQ: 200 us quantum, 100 us used", 1000);
    go("DQ: the timer wakes past the quantum", 100, 5000);
    dqUs = 100;
    go("DQ: 100 us quantum halves the margin", 0);
    dq = 0;
    adaptive = true;
    go("adaptive: first sleep, 0.3 ms late", 1000, 3000);
    go("adaptive: shorter by what was learned", 1000, 3000);
    go("adaptive: not enough left, spins", 5500);
    go("adaptive: 1.9 ms late", 1000, 19000);
    for (int i = 0; i < 4; ++i) go("adaptive: 1.9 ms late again", 1000, 19000);
    go("adaptive: timer too coarse, spins", 1000);
    g_q += kFreq;
    go("adaptive: one probe after a second", 1000, 100);
    adaptive = false;
    dqHave = false; dqUs = 200;
}

// ---- TG
void Tg(const char* what, double rendered, double ticks, int ms = 500) {
    static const auto rates = Fn<void (*)(double, double)>("TgOnRates");
    Case(what);
    g_clock += ms;
    rates(rendered, ticks);
    Textf("  rendered %.1f: cap %u, state %ld, waiting to lower %s, seen %ld", (double)V<double>("g_tgRendered"), V<uint32_t>("tg_cap"), V<long>("g_tgState"),
          V<ULONGLONG>("g_tgLowerSince") ? "yes" : "no", V<long>("g_tgSeen"));
}
int64_t g_lastPresent = 0;
int64_t FakeLastPresent() { return g_lastPresent; }
int g_dogStep = 0;
bool DogStep(DWORD ms) {
    static const char* const kWhat[] = {"presents run", "TG switched off", "L1 not installed", "L1 switched off", "VRR switched off", "no present yet",
                                        "last present 0.25 s ago", "last present a little over 0.25 s ago", "cap 0 stays"};
    auto& cap = V<uint32_t>("tg_cap");
    if (g_dogStep) Textf("  cap %u, waiting to lower %s", cap, V<ULONGLONG>("g_tgLowerSince") ? "yes" : "no");
    else Textf("the watchdog sleeps %lu ms", ms);
    const int s = g_dogStep++;
    if (s >= (int)_countof(kWhat)) return false;
    Textf("%s", kWhat[s]);
    V<uint32_t>("g_tgEnable") = s != 1;
    V<bool>("g_tgL1") = s != 2;
    V<LONG>("g_l1Enable") = s != 3;
    V<uint32_t>("vrr_enable") = s != 4;
    g_lastPresent = s == 5 ? 0 : g_q - (s == 6 ? kFreq / 4 : s == 7 ? kFreq / 4 + 1 : 100);
    cap = s == 8 ? 0 : 48;
    V<ULONGLONG>("g_tgLowerSince") = 5;
    return true;
}
void TestTg() {
    Text("## TG: tick governor");
    auto& on = V<uint32_t>("g_tgEnable");
    auto& l1 = V<bool>("g_tgL1");
    auto& l1On = V<LONG>("g_l1Enable");
    auto& vrr = V<uint32_t>("vrr_enable");
    auto& fps = V<uint32_t>("vrr_fpsOut");
    auto& tier = V<uint32_t>("vrr_tier");
    auto& capCur = V<uint32_t>("vrr_capCur");
    auto& ratio = V<int>("g_tgRatioPct");
    auto& floorT = V<int>("g_tgFloor");
    const auto maxNs = reinterpret_cast<uint64_t*>(Find("vrr_maxNs"));
    maxNs[0] = 1000000000ull / 20; maxNs[1] = 1000000000ull / 24; maxNs[2] = 1000000000ull / 40;
    on = 0; l1 = true; l1On = 1; vrr = 1; fps = 60; tier = 60; capCur = 60; ratio = 125; floorT = 30;
    V<uint32_t>("tg_cap") = 0;
    V<ULONGLONG>("g_tgLowerSince") = 0;
    V<long>("g_tgState") = 0;
    V<long>("g_tgSeen") = 0;
    Tg("switch off", 30, 60);
    on = 1;
    l1 = false;
    Tg("L1 not installed", 30, 60);
    l1 = true; l1On = 0;
    Tg("L1 switched off", 30, 60);
    l1On = 1; vrr = 0;
    Tg("VRR off", 30, 60);
    vrr = 1; fps = 0;
    Tg("VRR has no rate yet", 30, 60);
    fps = 60;
    Tg("rendered near the cap", 59, 60);
    Tg("no frames", 0.5, 60);
    Tg("rendered 30: wants less, waits", 30, 60);
    Tg("0.5 s later", 30, 60);
    Tg("1.0 s", 30, 60);
    Tg("1.5 s", 30, 60);
    Tg("1.999 s", 30, 60, 499);
    Tg("2 s: lowers", 30, 60, 1);
    Tg("rendered 36: raises at once", 36, 40);
    Tg("1 below the cap: stays", 35, 47);
    Tg("2 below the cap: stays", 34, 47);
    Tg("3 below the cap: starts to wait", 33.5, 47);
    Tg("back at 1 below", 35, 47);
    Tg("rendered 20: starts to wait", 20, 47);
    Tg("back up before 2 s: the wait starts over", 35, 47, 1500);
    Tg("rendered 20 again", 20, 47, 100);
    Tg("1.9 s", 20, 47, 1900);
    Tg("2 s: the floor of 30", 20, 47, 100);
    ratio = 105;
    Tg("ratio 105 %: headroom of 1", 40, 30);
    ratio = 125; tier = 120; capCur = 120;
    Tg("120 tier: raises", 60, 50);
    Tg("rendered 20", 20, 50);
    Tg("120 tier, 2 s: the floor is one above its own clamp of 40", 20, 50, 2000);
    maxNs[2] = 0;
    Tg("no clamp known: 24 fps", 60, 50);
    tier = 30; capCur = 30;
    Tg("30 tier: at the cap", 28, 30);
    floorT = 10;
    Tg("30 tier: floor from the clamp", 5, 30);
    Tg("30 tier, 2 s", 5, 30, 2000);
    on = 0;
    Tg("switched off while governing", 5, 30);

    Text("## TG watchdog");
    static N3PresentApi present{};
    present.last_present = &FakeLastPresent;
    V<const N3PresentApi*>("g_tool", "efpresent") = &present;
    RunThread(Fn<LPTHREAD_START_ROUTINE>("TgWatchdog"), nullptr, &DogStep);
    V<const N3PresentApi*>("g_tool", "efpresent") = nullptr;
    on = 1; l1 = true; l1On = 1; vrr = 1;
}

// ---- GovTrace
void TestGov() {
    const auto tick = Fn<void (*)()>("GovTraceTick");
    static int32_t obj[0x20];
    int32_t* v = obj + 0x5C / 4;
    auto& on = V<bool>("g_govTrace");
    auto& ptr = V<uint64_t>("gov_obj");
    Text("## GovTrace");
    v[0] = 1; v[1] = 20; v[2] = 3;
    ptr = (uint64_t)obj;
    V<uint32_t>("gov_fps") = 60;
    V<uint32_t>("gov_fix") = 1;
    auto go = [&](const char* what, int ms) { Case(what); g_clock += ms; tick(); };
    on = false;
    go("switch off", 5000);
    on = true;
    go("first values", 1000);
    go("nothing changed", 1000);
    v[1] = 21;
    go("changed within a second", 999);
    go("a second is over", 1);
    V<uint32_t>("gov_fps") = 47;
    V<uint32_t>("gov_fix") = 0;
    go("another rate", 1000);
    ptr = 0;
    go("no governor object", 1000);
    ptr = 0x10;
    go("unreadable governor object", 1000);
    ptr = 0;
    on = false;
}

// ---- the online guard
uint64_t** g_netSlot;
uint64_t** g_modeSlot;
uint8_t g_net[0x200], g_mode[0x40];
int g_guardPoll = 0;
bool GuardStep(DWORD ms) {
    static uint32_t enable = 9;
    static long state = 9;
    struct At { int poll; const char* what; void (*set)(); };
    static const At kAt[] = {
        {1, "offline: no game objects yet", [] { *g_netSlot = nullptr; *g_modeSlot = nullptr; }},
        {3, "objects there, offline", [] { *g_netSlot = (uint64_t*)g_net; *g_modeSlot = (uint64_t*)g_mode; }},
        {5, "connected", [] { g_net[0x1DC] = 1; }},
        {10, "offline again", [] { g_net[0x1DC] = 0; }},
        {30, "a flicker online: the 5 s start over", [] { g_net[0x1DC] = 1; }},
        {31, "offline", [] { g_net[0x1DC] = 0; }},
        {100, "co-op play mode", [] { *reinterpret_cast<int32_t*>(g_mode + 0x34) = -1; }},
        {101, "offline; the player switched VRR off meanwhile", [] { *reinterpret_cast<int32_t*>(g_mode + 0x34) = 0; V<uint32_t>("g_vrrUserEnable") = 0; }},
        {200, "state cannot be read", [] { *g_netSlot = (uint64_t*)0x10; V<uint32_t>("g_vrrUserEnable") = 1; }},
        {201, "readable again", [] { *g_netSlot = nullptr; }},
        {300, "the mode object cannot be read", [] { *g_modeSlot = (uint64_t*)0x10; }},
        {301, "end", [] { *g_modeSlot = nullptr; }},
    };
    auto& e = V<uint32_t>("vrr_enable");
    auto& s = V<long>("g_vrrOnlineState");
    if (e != enable || s != state) Textf("  after poll %d: timing %u, state %ld", g_guardPoll, e, s);
    enable = e;
    state = s;
    if (!g_guardPoll) Textf("polls every %lu ms", ms);
    ++g_guardPoll;
    for (const At& a : kAt) if (a.poll == g_guardPoll) { Textf("poll %d: %s", a.poll, a.what); a.set(); }
    return g_guardPoll <= 301;
}
void TestGuard() {
    Text("## VRR online guard");
    const bool known = V<bool>("g_known", "gamerva");
    const auto resolve = V<uint32_t (*)(uint32_t)>("g_resolve", "gamerva");
    auto at = [&](uint32_t rva) {
        const uint32_t r = known || !resolve ? rva : resolve(rva);
        if (!r) Die(5, "the online state is not found in this dump");
        return reinterpret_cast<uint64_t**>(kBase + r);
    };
    g_netSlot = at(0x45C84F8);
    g_modeSlot = at(0x4709B50);
    V<uint32_t>("vrr_enable") = 1;
    V<uint32_t>("g_vrrUserEnable") = 1;
    V<long>("g_vrrOnlineState") = 0;
    RunThread(Fn<LPTHREAD_START_ROUTINE>("VrrOnlineWatch"), nullptr, &GuardStep);
}

// ---- the 30 s stats lines
template <class T> void Add(const char* name, uint64_t v) { V<T>(name) = (T)(V<T>(name) + v); }
void Probe(int64_t at, int id) {
    auto ring = reinterpret_cast<int64_t*>(Find("lat_ring"));
    auto& idx = V<uint64_t>("lat_ringidx");
    ring[(idx & 4095) * 2] = at;
    ring[(idx & 4095) * 2 + 1] = id;
    idx = idx + 1;
}
int g_sec = 0;
bool StatsStep(DWORD ms) {
    if (ms != 1000) Textf("the stats thread sleeps %lu ms", ms);
    ++g_sec;
    if (g_sec == 15 || g_sec == 45) {
        const uint64_t k = g_sec == 15 ? 1 : 3;
        Textf("second %d: counters move", g_sec);
        Add<LONG>("g_w3Count", 30030 * k); Add<LONG>("g_l1Count", 1800 * k); Add<LONG>("g_fgCount", 3600 * k);
        Add<LONG>("g_w6Waits", 1500 * k); Add<LONG>("g_w6Sleeps", 600 * k); Add<LONG64>("g_w6Ticks", 6000000 * k); Add<uint64_t>("w6_wakes", 660 * k);
        Add<uint32_t>("wk_kept", 9000 * k); Add<uint32_t>("wk_skipped", 12000 * k); Add<uint32_t>("wk_rescued", 7 * k);
        Add<uint32_t>("pp_ran", 330 * k); Add<uint32_t>("pp_skipped", 390 * k); Add<uint32_t>("m1_refresh", 420 * k); Add<uint32_t>("x1_skip", 450 * k);
        Add<uint32_t>("x1_pass", 480 * k); Add<uint32_t>("e1_pass", 510 * k); Add<uint64_t>("e1_upd", 540 * k); Add<uint64_t>("e1_skip", 570 * k);
        Add<uint64_t>("fpc_hits", 6000 * k); Add<uint64_t>("fpc_misses", 2000 * k); Add<uint64_t>("fpc_bypass", 690 * k);
        Add<LONG64>("g_fgSpinTicks", 15000000 * k); Add<LONG64>("g_fgPaceWaits", 3630 * k);
        auto& trim = const_cast<fgpace::Trim&>(V<fgpace::Trim>("g_fgTrim"));
        trim.raises += 3 * k; trim.lowers += 2 * k; trim.overshoots += k; trim.margin = 4000;
        V<bool>("g_fgTrimOn") = k == 3; V<uint32_t>("lat_ik") = 1;
        V<long>("g_tgState") = k == 1 ? 1 : 3; V<uint32_t>("tg_cap") = k == 1 ? 48 : 0;
        V<double>("g_tgTicks") = 47.5 + k; V<double>("g_tgRendered") = 38.25 + k;
        Add<long>("g_dsWaits", 12000 * k); Add<long long>("g_dsTicks", 12000 * 6000 * k); Add<long>("g_dsLate", 11 * k); Add<long>("g_dsSkipped", 900 * k);
        Add<long>("g_dsProbes", 13 * k); V<long>("g_dsOvershootUs") = (long)(510 * k);
        Add<uint64_t>("wl_closed", 1830 * k); Add<uint64_t>("wl_dropped", k);
        Add<long>("g_gfWaits", 2400 * k); Add<long>("g_gfFallbacks", 60 * k); Add<long long>("g_gfTicks", 2400 * 9000 * k);
        Add<uint64_t>("lat_agesum", 1800 * 83000 * k); Add<uint64_t>("lat_agecnt", 1800 * k); V<uint64_t>("lat_agemax") = 210000 * k;
        Add<uint64_t>("lat_timeouts", 5 * k); Add<uint64_t>("lat_kstock", 90 * k); Add<uint64_t>("lat_kik", 1860 * k);
        for (int f = 0; f < 40; ++f) {  // K pad kick, C consumed, L limiter exit, W render begin, B after the waitable, P present
            const int64_t t = 100000000ll * (int64_t)k + f * (166000 + 1000 * (int64_t)k);
            Probe(t, 1); Probe(t + 20000, 2); Probe(t + 71000, 6); Probe(t + 78000, 3); Probe(t + 99000 + f % 3 * 500, 4); Probe(t + 141000, 5);
        }
    }
    if (g_sec == 75) {
        Textf("second %d: switches off, counters stand still", g_sec);
        for (const char* n : {"g_tgEnable", "g_dsEnable", "g_gfEnable", "wl_enable", "lat_ik"}) V<uint32_t>(n) = 0;
        V<LONG>("g_w3UseSleep") = 1;
        V<bool>("g_fgTrimOn") = false;
        V<uint64_t>("lat_ringidx") = 0;
        V<long>("g_tgState") = 7;
    }
    if (g_sec % 30 == 1 && g_sec > 1) Textf("  input to display %ld us", V<LONG>("g_tsInDispUs"));
    return g_sec <= 91;
}
void TestStats() {
    Text("## stats lines, 90 s");
    const auto guard = Fn<LPTHREAD_START_ROUTINE>("VrrOnlineWatch");  // the stats thread is the next one started
    for (const char* n : {"g_w3Count", "g_l1Count", "g_fgCount", "g_w6Waits", "g_w6Sleeps", "g_dsWaits", "g_dsLate", "g_dsSkipped", "g_dsProbes", "g_gfWaits",
                          "g_gfFallbacks"}) V<long>(n) = 0;
    for (const char* n : {"g_fgSpinTicks", "g_fgPaceWaits", "g_w6Ticks", "g_dsTicks", "g_gfTicks"}) V<long long>(n) = 0;
    const_cast<fgpace::Trim&>(V<fgpace::Trim>("g_fgTrim")) = fgpace::Trim();
    size_t i = 0;
    while (i < g_threadList.size() && g_threadList[i].fn != guard) ++i;
    if (i + 1 >= g_threadList.size()) Die(5, "the stats thread was not started after the online guard");
    const size_t from = g_rec.size();
    RunThread(g_threadList[i + 1].fn, g_threadList[i + 1].arg, &StatsStep);
    // the same thread also logs for features this test is not about
    static const char* const kOurs[] = {"stats latency", "stats F1:", "stats/s TG:", "stats/s DS:", "stats/s WL:", "stats/s GF:", "stats/s:", "stats/s exp:"};
    g_rec.erase(std::remove_if(g_rec.begin() + from, g_rec.end(), [](const Rec& r) {
        return r.kind || !r.text.compare(0, 3, "INI") || (!r.text.compare(0, 4, "LOG\t") && std::none_of(std::begin(kOurs), std::end(kOurs), [&](const char* k) { return r.text.find(k) != std::string::npos; }));
    }), g_rec.end());
    // each fix logs its own lines, so their order within one second follows the install order and means nothing: compare them sorted
    const auto isLog = [](const Rec& r) { return !r.text.compare(0, 4, "LOG\t"); };
    for (auto i0 = g_rec.begin() + from; i0 != g_rec.end();) {
        auto b = std::find_if(i0, g_rec.end(), isLog), e = std::find_if_not(b, g_rec.end(), isLog);
        std::sort(b, e, [](const Rec& x, const Rec& y) { return x.text < y.text; });
        i0 = e;
    }
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring out;
    int mutant = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::wstring a = argv[i], v = argv[i + 1];
        if (a == L"--asi") g_asi = v;
        else if (a == L"--dump") g_dump = v;
        else if (a == L"--out") out = v;
        else if (a == L"--symdir") g_symdir = v;
        else if (a == L"--dir") g_dir = v;
        else if (a == L"--mutant") mutant = _wtoi(v.c_str());
        else { fprintf(stderr, "waits_host: unknown option %ls\n", a.c_str()); return 2; }
    }
    if (_wfopen_s(&g_out, out.c_str(), L"wb") || !g_out) return 2;
    g_ctx[N3CTX_PRESENT_PACED] = 1;
    MapImage();
    g_asiName = g_asi.substr(g_asi.find_last_of(L'\\') + 1);
    using Reg = LONG(NTAPI*)(ULONG, void (CALLBACK*)(ULONG, const NotifyData*, PVOID), PVOID, PVOID*);
    auto reg = reinterpret_cast<Reg>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification"));
    PVOID cookie = nullptr;
    if (!reg || reg(0, &OnDll, nullptr, &cookie) != 0) Die(6, "no DLL load notification");
    SetUnhandledExceptionFilter(&OnCrash);
    if (!LoadLibraryW(g_asi.c_str()) || !g_hooked) Die(6, "the .asi does not load");
    LoadSymbols();
    if (!SymEnumSymbols(GetCurrentProcess(), (DWORD64)g_mod, "*", &OnNamed, nullptr)) Die(5, "no symbols");
    if (mutant) {  // waits_golden.py prove: a build with every small mistake in it, one switched on
        auto m = reinterpret_cast<int*>(GetProcAddress(g_mod, "g_waitsMutant"));
        if (!m) Die(5, "this .asi has no mutants");
        *m = mutant;
    }
    Redirect("CreateThread", (void*)&fCreateThread);
    if (!g_worker) Die(6, "DllMain started no worker");
    ResumeThread(g_worker);
    if (WaitForSingleObject(g_worker, 300000) != WAIT_OBJECT_0) Die(8, "the install worker did not finish in 300 s");
    std::string missing;
    for (const char* n : {"g_l1Timer", "g_fgTimer", "g_dsTimer", "g_waitOnAddress", "g_peekSlot"}) if (!V<void*>(n)) missing += std::string(" ") + n;
    if (!missing.empty()) Die(6, ("not installed on this dump:" + missing).c_str());
    g_rec.clear();
    Redirect("QueryPerformanceCounter", (void*)&fQpc);
    Redirect("QueryPerformanceFrequency", (void*)&fQpf);
    Redirect("SetWaitableTimer", (void*)&fSetTimer);
    Redirect("WaitForSingleObject", (void*)&fWait);
    Redirect("MsgWaitForMultipleObjectsEx", (void*)&fMsgWait);
    Redirect("Sleep", (void*)&fSleep);
    Redirect("CreateEventW", (void*)&fCreateEvent);
    static N3ProbeSink sink{};
    sink.waits_on = &g_waitsOn;
    sink.wait_note = &WaitNote;
    V<const N3ProbeSink*>("g_sink", "diag::") = &sink;
    TestL1();
    TestW3();
    TestF1();
    TestW6();
    TestGf();
    TestDs();
    TestTg();
    TestGov();
    TestGuard();
    TestStats();
    for (const Rec& r : g_rec) {
        if (r.kind || !r.text.compare(0, 3, "INI")) continue;
        std::string t = !r.text.compare(0, 4, "LOG\t") ? "  log: " + r.text.substr(4) : r.text;
        t.erase(t.find_last_not_of(' ') + 1);
        Out("%s", t.c_str());
    }
    Out("END");
    fflush(g_out);
    TerminateProcess(GetCurrentProcess(), 0);
}
