// hookchain_test.cpp - offline proof for shared/hookchain.h at the three sites several mods patch (TASK #163042; 2239600 #163188).
// Builds a fake game page with the same cache-line placement as the real sites (56529C: E8 call at line offset 0x1C;
// 4CE90C: EffectCreate head at line offset 0x0C, the real 29-byte prologue), installs the hooks the way each mod now does
// (Training pump / KIFX, BossRematch pump / SoulCores, EngineFix Tour tick) in every load order, plus "racing" installs
// (another mod writes the site between an installer's read and its write), then EXECUTES the site and records which hooks ran.
// PASS = every installed hook runs exactly once, outermost = last installed, then the native code; final bytes printed.
// Also shows the old behaviour (Training's unconditional exchange) dropping a hook in the race, and the old BR head copy.
// Build: cl /nologo /EHsc /std:c++17 /W4 /O2 hookchain_test.cpp
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <thread>
#include <atomic>

#include "../hookchain.h"

static thread_local char g_rec[64];
static thread_local int g_nrec;
extern "C" void Rec(int c) {
    if (g_nrec < 63) g_rec[g_nrec++] = (char)c, g_rec[g_nrec] = 0;
}
static void RecReset() { g_nrec = 0; g_rec[0] = 0; }

static uint8_t* g_page;  // RWX, 64 KB
static size_t g_used = 0x4000;  // stubs from here on; the fake game code sits below
static uint8_t* Alloc(size_t n) {
    uint8_t* p = g_page + g_used;
    g_used = (g_used + n + 15) & ~size_t(15);
    return p;
}
static uint8_t* Emit(uint8_t* w, std::initializer_list<uint8_t> b) {
    for (uint8_t x : b) *w++ = x;
    return w;
}
static uint8_t* Emit64(uint8_t* w, uint64_t v) {
    memcpy(w, &v, 8);
    return w + 8;
}
// push rcx rdx r8 r9 ; sub rsp,28h ; mov ecx,id ; mov rax,Rec ; call rax ; add rsp,28h ; pop r9 r8 rdx rcx  (entry rsp = 8 mod 16)
static uint8_t* EmitRecord(uint8_t* w, int id) {
    w = Emit(w, {0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xEC, 0x28, 0xB9});
    int32_t i = id;
    memcpy(w, &i, 4);
    w += 4;
    w = Emit(w, {0x48, 0xB8});
    w = Emit64(w, (uint64_t)&Rec);
    w = Emit(w, {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});
    return w;
}

// ---------------- site 1: 56529C per-frame call ----------------
static uint8_t* g_callSite;   // the E8
static uint8_t* g_callerFn;   // sub rsp,28h ; call X ; add rsp,28h ; ret
static uint8_t* g_native1;    // record 'N' ; ret

static void BuildCallSite() {
    memset(g_page, 0xCC, 0x4000);
    // native callee
    g_native1 = g_page + 0x100;
    uint8_t* w = EmitRecord(g_native1, 'N');  // entry rsp = 8 mod 16, as EmitRecord wants
    Emit(w, {0xC3});
    // caller: the E8 lands at line offset 0x1C like 0x56529C
    g_callSite = g_page + 0x1000 + 0x1C;
    g_callerFn = g_callSite - 4;
    w = Emit(g_callerFn, {0x48, 0x83, 0xEC, 0x28});
    uint8_t e8[5];
    HcRel32(g_callSite, (uintptr_t)g_native1, 0xE8, e8);
    memcpy(w, e8, 5);
    w += 5;
    Emit(w, {0x48, 0x83, 0xC4, 0x28, 0xC3});
    FlushInstructionCache(GetCurrentProcess(), g_page, 0x4000);
}

// Training pump: stub = mov rax,h ; jmp rax ; h records 'T' then calls o_pump (PumpPublish sets it)
typedef uint64_t (*PumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static volatile PumpFn o_pump;
static uint64_t h_pump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    Rec('T');
    return o_pump(c, d, r8, r9);
}
static void PumpPublish(void*, uintptr_t prev) { o_pump = (PumpFn)prev; }
static uint8_t* g_trStub;
// the hook a racing mod installs between our read and our write (set per test; runs once)
static void (*g_race)() = nullptr;
static void RaceOnce() {
    if (auto f = g_race) {
        g_race = nullptr;
        f();
    }
}
static int InstallTR() {
    g_trStub = Alloc(16);
    uint8_t* w = Emit(g_trStub, {0x48, 0xB8});
    w = Emit64(w, (uint64_t)&h_pump);
    Emit(w, {0xFF, 0xE0});
    return HcChainCall(g_callSite, (uintptr_t)g_trStub, [](void* c, uintptr_t p) { PumpPublish(c, p); RaceOnce(); }, nullptr, nullptr);
}
// the OLD Training HookPump: read target, set o_pump, InterlockedExchange the rel32 without a compare
static int InstallTR_old() {
    g_trStub = Alloc(16);
    uint8_t* w = Emit(g_trStub, {0x48, 0xB8});
    w = Emit64(w, (uint64_t)&h_pump);
    Emit(w, {0xFF, 0xE0});
    uintptr_t prev = HcRel32Dest(g_callSite, g_callSite);
    o_pump = (PumpFn)prev;
    RaceOnce();
    int32_t rel = (int32_t)((intptr_t)g_trStub - (intptr_t)(g_callSite + 5));
    DWORD old;
    VirtualProtect(g_callSite, 5, PAGE_EXECUTE_READWRITE, &old);
    InterlockedExchange((volatile LONG*)(g_callSite + 1), rel);
    VirtualProtect(g_callSite, 5, old, &old);
    return HC_OK;
}
// BossRematch InstallPump / EngineFix Tour tick: record thunk ending in jmp [rip+0] ; dq literal (published by HcChainCall)
static uint8_t* g_brThunk;
static uint8_t* g_efThunk;
static int InstallLiteralThunk(int id, uint8_t** thunkOut) {
    uint8_t* t = Alloc(96);
    uint8_t* w = EmitRecord(t, id);
    w = Emit(w, {0xFF, 0x25, 0, 0, 0, 0});
    uint8_t* lit = w;
    *thunkOut = t;
    return HcChainCall(g_callSite, (uintptr_t)t, [](void* ctx, uintptr_t prev) { memcpy(ctx, &prev, 8); RaceOnce(); }, lit, nullptr);
}
static int InstallBR() { return InstallLiteralThunk('B', &g_brThunk); }
static int InstallEF() { return InstallLiteralThunk('E', &g_efThunk); }

static std::string RunCaller() {
    RecReset();
    ((void (*)())g_callerFn)();
    return g_rec;
}
static std::string Hex(const uint8_t* p, int n) {
    std::string s;
    char b[4];
    for (int i = 0; i < n; ++i) {
        snprintf(b, sizeof b, "%02X ", p[i]);
        s += b;
    }
    if (!s.empty()) s.pop_back();
    return s;
}
static const char* Who(uintptr_t a) {
    if (a == (uintptr_t)g_native1) return "native";
    if (a == (uintptr_t)g_trStub) return "TR stub";
    if (a == (uintptr_t)g_brThunk) return "BR thunk";
    if (a == (uintptr_t)g_efThunk) return "EF thunk";
    return "?";
}

static int g_fail = 0;
static void Row(const char* site, const std::string& order, const std::string& got, const std::string& want, const std::string& bytes,
                const char* first) {
    const bool ok = got == want;
    if (!ok) ++g_fail;
    printf("| %s | %s | %s | %s | %s | %s | %s |\n", site, order.c_str(), bytes.c_str(), first, got.c_str(), want.c_str(),
           ok ? "PASS" : "FAIL");
}

static void CallSiteCase(const std::string& order, bool race, bool oldTR = false) {
    BuildCallSite();
    g_used = 0x4000;
    g_trStub = g_brThunk = g_efThunk = nullptr;
    o_pump = nullptr;
    std::string want;
    // race: the racing mod (the next one in the order) writes the site inside the first installer's read->write gap
    for (size_t i = 0; i < order.size(); ++i) {
        const char m = order[i];
        if (race && i == 0 && order.size() > 1) {
            const char r = order[1];
            g_race = r == 'T' ? +[]() { InstallTR(); } : r == 'B' ? +[]() { InstallBR(); } : +[]() { InstallEF(); };
        }
        int rc = m == 'T' ? (oldTR ? InstallTR_old() : InstallTR()) : m == 'B' ? InstallBR() : InstallEF();
        if (rc != HC_OK) printf("install %c failed %d\n", m, rc);
        if (race && i == 0 && order.size() > 1) ++i;  // the racer is installed already
    }
    // expected: outermost = last to land. In the race the racer lands first, then the first installer re-chains onto it.
    std::string landed = order;
    if (race && order.size() > 1) std::swap(landed[0], landed[1]);
    want.assign(landed.rbegin(), landed.rend());
    want += 'N';
    const std::string got = RunCaller();
    const uintptr_t first = HcRel32Dest(g_callSite, g_callSite);
    std::string label = std::string(race ? "race " : "") + (oldTR ? "OLD-TR " : "");
    for (char c : order) label += c == 'T' ? "TR," : c == 'B' ? "BR," : "EF,";
    label.pop_back();
    Row("56529C", label, got, want, Hex(g_callSite, 5), Who(first));
}

// stress: a thread runs the call site in a loop while TR, BR, EF install (no crash, every call ends in native)
static void CallSiteStress() {
    BuildCallSite();
    g_used = 0x4000;
    std::atomic<bool> stop{false};
    std::atomic<long> calls{0}, bad{0};
    std::thread th([&] {
        while (!stop) {
            RecReset();
            ((void (*)())g_callerFn)();
            if (!g_nrec || g_rec[g_nrec - 1] != 'N') ++bad;
            ++calls;
        }
    });
    Sleep(20);
    InstallBR();
    Sleep(5);
    InstallTR();
    Sleep(5);
    InstallEF();
    Sleep(20);
    stop = true;
    th.join();
    const std::string got = RunCaller();
    printf("| 56529C | stress: game thread calling during BR,TR,EF installs (%ld calls, %ld bad) | %s | %s | %s | ETBN | %s |\n",
           calls.load(), bad.load(), Hex(g_callSite, 5).c_str(), Who(HcRel32Dest(g_callSite, g_callSite)), got.c_str(),
           got == "ETBN" && !bad ? "PASS" : "FAIL");
    if (got != "ETBN" || bad) ++g_fail;
}

// ---------------- site 2: 4CE90C EffectCreate ----------------
static const uint8_t proD[29] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                                 0x48, 0x8D, 0xA8, 0x88, 0xFC, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x38, 0x04, 0x00, 0x00};
// BR sites_gen.h EffectCreate pattern (head 5)
static const char* kBrPattern = "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 88 FC FF FF 48 81 EC 38 04 00 00 0F 29 70 A8";
static uint8_t* g_fx;  // fake EffectCreate, head at line offset 0x0C like 0x4CE90C
static void BuildEffectCreate() {
    memset(g_page + 0x2000, 0xCC, 0x1000);
    g_fx = g_page + 0x2000 + 0x0C;
    uint8_t* w = g_fx;
    memcpy(w, proD, 29);
    w += 29;
    // rsp is 0 mod 16 here (entry 8 + 8 pushes + 438h); EmitRecord wants 8 mod 16 at its start -> sub 8 first
    w = Emit(w, {0x48, 0x83, 0xEC, 0x08});
    w = EmitRecord(w, 'N');
    w = Emit(w, {0x48, 0x83, 0xC4, 0x08});
    w = Emit(w, {0x48, 0x81, 0xC4, 0x38, 0x04, 0x00, 0x00});  // add rsp,438h
    w = Emit(w, {0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B, 0x5D, 0xC3});
    FlushInstructionCache(GetCurrentProcess(), g_page, 0x4000);
}
// Training KIFX (frame_meter_game.h FmFxRingInstall): tail check, near stub, HcChainHead with KifxBack
static uint8_t* g_kifxStub;
static uint8_t* g_kifxTail;
static void KifxBack(void* ctx, const uint8_t* head, int chained, uintptr_t prev) {
    uint8_t* w = g_kifxTail;
    const uint64_t to = chained ? (uint64_t)prev : (uint64_t)((uint8_t*)ctx + 5);
    if (!chained) {
        memcpy(w, head, 5);
        w += 5;
    }
    w[0] = 0xFF;
    w[1] = 0x25;
    memset(w + 2, 0, 4);
    memcpy(w + 6, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), g_kifxTail, 32);
    RaceOnce();
}
static int InstallKIFX() {
    uint8_t* site = g_fx;
    if (memcmp(site + 5, proD + 5, 24) || (site[0] != 0xE9 && memcmp(site, proD, 5))) return HC_FOREIGN;
    g_kifxStub = Alloc(96);
    g_kifxTail = EmitRecord(g_kifxStub, 'K');
    int chained = 0;
    uintptr_t prev = 0;
    return HcChainHead(site, proD, 5, (uintptr_t)g_kifxStub, KifxBack, site, &chained, &prev);
}
// BossRematch InstallSlot (SoulCores 'S', head 5 from the pattern)
static uint8_t* g_scThunk;
struct Tail {
    uint8_t* at;
    uint8_t* site;
    unsigned head;
};
static Tail g_scTail;
static int InstallSC() {
    const unsigned head = 5;
    uint8_t stock[16] = {};
    for (unsigned k = 0; k < head; ++k) {
        const char* tok = kBrPattern + 3 * k;
        auto hex = [](char c) { return (uint8_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); };
        stock[k] = (uint8_t)(hex(tok[0]) << 4 | hex(tok[1]));
    }
    g_scThunk = Alloc(128);
    g_scTail = {EmitRecord(g_scThunk, 'S'), g_fx, head};
    auto back = [](void* ctx, const uint8_t* h, int chained, uintptr_t prev) {
        const Tail& tl = *(const Tail*)ctx;
        uint8_t* o = tl.at;
        uint64_t to = chained ? (uint64_t)prev : (uint64_t)(tl.site + tl.head);
        if (!chained) {
            memcpy(o, h, tl.head);
            o += tl.head;
        }
        o[0] = 0xFF;
        o[1] = 0x25;
        memset(o + 2, 0, 4);
        memcpy(o + 6, &to, 8);
        FlushInstructionCache(GetCurrentProcess(), tl.at, tl.head + 14);
        RaceOnce();
    };
    int chained = 0;
    uintptr_t prev = 0;
    return HcChainHead(g_fx, stock, head, (uintptr_t)g_scThunk, back, &g_scTail, &chained, &prev);
}
static std::string RunFx() {
    RecReset();
    ((void (*)())g_fx)();
    return g_rec;
}
static const char* WhoFx(const uint8_t* site) {
    if (site[0] != 0xE9) return "stock head";
    const uintptr_t a = HcRel32Dest(site, site);
    if (a == (uintptr_t)g_kifxStub) return "TR KIFX stub";
    if (a == (uintptr_t)g_scThunk) return "BR SC thunk";
    return "?";
}
// formkey (BR SoulCores hook) on/off x KIFX on/off; order = which installs first; race = the second lands inside the first's gap
static void FxCase(bool formkey, bool kifx, bool trFirst, bool race) {
    BuildEffectCreate();
    g_used = 0x4000;
    g_kifxStub = g_scThunk = nullptr;
    std::string label = std::string(formkey ? "formkey on" : "formkey off") + ", " + (kifx ? "KIFX on" : "KIFX off");
    std::string landed;
    if (formkey && kifx) {
        label += trFirst ? ", TR then BR (pipe formkey on)" : ", BR then TR";
        if (race) label = "race " + label;
        if (race) g_race = trFirst ? +[]() { InstallSC(); } : +[]() { InstallKIFX(); };
        int r1 = trFirst ? InstallKIFX() : InstallSC();
        if (r1 != HC_OK) printf("install 1 failed %d\n", r1);
        if (!race) {
            int r2 = trFirst ? InstallSC() : InstallKIFX();
            if (r2 != HC_OK) printf("install 2 failed %d\n", r2);
        }
        landed = trFirst ? "KS" : "SK";
        if (race) std::swap(landed[0], landed[1]);
    } else if (formkey) {
        InstallSC();
        landed = "S";
    } else if (kifx) {
        InstallKIFX();
        landed = "K";
    }
    std::string want(landed.rbegin(), landed.rend());
    want += 'N';
    const std::string got = RunFx();
    Row("4CE90C", label, got, want, Hex(g_fx, 8), WhoFx(g_fx));
}
// the OLD pair: TR's 29-byte mov rax,imm64;jmp rax patch, then BR copying the "stock" head with the Init-time flag = not hooked
static void FxOldStatic() {
    BuildEffectCreate();
    uint8_t p[29];
    memset(p, 0x90, sizeof p);
    p[0] = 0x48;
    p[1] = 0xB8;
    memset(p + 2, 0x11, 8);
    p[10] = 0xFF;
    p[11] = 0xE0;
    uint8_t copied[5];
    memcpy(copied, p, 5);  // what the old InstallSlot relocated as the "original head"
    const bool broken = memcmp(copied, proD, 5) != 0;
    printf("| 4CE90C | OLD: TR KIFX 29-byte patch, then pipe formkey on (old BR) | %s | (static) | BR relocates %s as the stock head | "
           "- | %s |\n",
           Hex(p, 12).c_str(), Hex(copied, 5).c_str(), broken ? "BROKEN (reproduced)" : "?");
    // and the old KIFX after BR: 29-byte compare fails -> KIFX skipped
    uint8_t q[29];
    memcpy(q, proD, 29);
    q[0] = 0xE9;
    printf("| 4CE90C | OLD: BR SC hook, then KIFX on (old TR 29-byte compare) | %s | (static) | KIFX %s | - | %s |\n", Hex(q, 8).c_str(),
           memcmp(q, proD, 29) ? "skipped (\"bytes differ\")" : "installed", memcmp(q, proD, 29) ? "SKIP (reproduced)" : "?");
}


// ---------------- site 3: 2239600 MissionRequestById (TASK #163188, overlap 4 of audit #163165) ----------------
// Real prologue: mov rax,rsp ; mov [rax+8],rbx ; mov [rax+10h],rsi ; mov [rax+18h],rdi ; mov [rax+20h],r12 (19 bytes, rsp kept).
// BossRematch RLOG hooks 7 bytes (sites_gen.h head 7); Training's Fight-now arena swap (training_pump.h WkArenaReqHook) now hooks
// the same 7 with HookChainIf (training.c), mirrored here. The head sits at line offset 0x00 like 0x2239600.
static const uint8_t reqp[19] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C, 0x89, 0x60, 0x20};
static const char* kBrReqPattern = "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 4C 89 60 20 55 41 56 41 57 48 8B EC 48 81 EC 80 00 00 00 45 33 E4 4D 8B F1";
static uint8_t* g_req;  // fake MissionRequestById
static void BuildReq() {
    memset(g_page + 0x5000, 0xCC, 0x1000);
    g_req = g_page + 0x5000;
    uint8_t* w = g_req;
    memcpy(w, reqp, 19);  // writes the caller's home space, rsp unchanged (entry 8 mod 16)
    w += 19;
    w = EmitRecord(w, 'N');
    w = Emit(w, {0x48, 0x8B, 0x5C, 0x24, 0x08, 0x48, 0x8B, 0x74, 0x24, 0x10, 0x48, 0x8B, 0x7C, 0x24, 0x18, 0x4C, 0x8B, 0x64, 0x24, 0x20});  // restore rbx rsi rdi r12 from [rsp+8..20h]
    w = Emit(w, {0xC3});
    FlushInstructionCache(GetCurrentProcess(), g_page + 0x5000, 0x1000);
}
// Training: mirror of training.c HookChainCtx / HookChainBack / HookChainIf (near stub jmp [detour]; trampoline = *slot)
typedef uint64_t (*ReqFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static ReqFn volatile o_req;
static uint64_t h_req(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    Rec('T');
    return o_req(c, d, r8, r9);
}
struct HookChainCtx {
    uint8_t* site;
    uint8_t* tramp;
    int nhead;
    void** slot;
};
static void HookChainBack(void* ctx, const uint8_t* head, int chained, uintptr_t prev) {
    const HookChainCtx* c = (const HookChainCtx*)ctx;
    uint8_t* w = c->tramp;
    const uint64_t to = chained ? (uint64_t)prev : (uint64_t)(c->site + c->nhead);
    if (!chained) {
        memcpy(w, head, c->nhead);
        w += c->nhead;
    }
    w[0] = 0xFF;
    w[1] = 0x25;
    memset(w + 2, 0, 4);
    memcpy(w + 6, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), c->tramp, 32);
    *c->slot = c->tramp;
    MemoryBarrier();
    RaceOnce();
}
static uint8_t* g_reqStub;
static HookChainCtx g_reqCtx;
static int HookChainIf(void** slot, uint8_t* site, const uint8_t* stock, int nstock, int nhead, void* detour, int* chained) {
    uintptr_t prev = 0;
    *chained = 0;
    if (memcmp(site + nhead, stock + nhead, nstock - nhead) || (site[0] != 0xE9 && memcmp(site, stock, nhead))) return HC_FOREIGN;
    uint8_t* stub = Alloc(64);
    stub[0] = 0xFF;
    stub[1] = 0x25;
    memset(stub + 2, 0, 4);
    const uint64_t d = (uint64_t)detour;
    memcpy(stub + 6, &d, 8);
    g_reqStub = stub;
    g_reqCtx = {site, stub + 32, nhead, slot};
    const int r = HcChainHead(site, stock, (unsigned)nhead, (uintptr_t)stub, HookChainBack, &g_reqCtx, chained, &prev);
    if (r != HC_OK) *slot = nullptr;
    return r;
}
static int InstallReqTR() {
    int chained = 0;
    return HookChainIf((void**)&o_req, g_req, reqp, 19, 7, (void*)&h_req, &chained);
}
// the OLD Training install (training.c HOOK_IF: 19-byte compare, then a 19-byte mov rax,imm64 ; jmp rax patch)
static int InstallReqTR_old() {
    if (memcmp(g_req, reqp, 19)) return HC_FOREIGN;  // "prologue mismatch (hooked by another add-on?)"
    uint8_t* tr = Alloc(64);
    memcpy(tr, g_req, 19);
    uint8_t* j = tr + 19;
    j[0] = 0xFF;
    j[1] = 0x25;
    memset(j + 2, 0, 4);
    const uint64_t back = (uint64_t)(g_req + 19);
    memcpy(j + 6, &back, 8);
    o_req = (ReqFn)tr;
    uint8_t p[19];
    memset(p, 0x90, sizeof p);
    p[0] = 0x48;
    p[1] = 0xB8;
    const uint64_t d = (uint64_t)&h_req;
    memcpy(p + 2, &d, 8);
    p[10] = 0xFF;
    p[11] = 0xE0;
    memcpy(g_req, p, 19);
    FlushInstructionCache(GetCurrentProcess(), g_req, 19);
    return HC_OK;
}
// BossRematch RLOG: InstallSlot (hooks.cpp) with the MissionRequestById pattern, head 7, record 'R'
static uint8_t* g_rlThunk;
static Tail g_rlTail;
static int InstallReqBR() {
    const unsigned head = 7;
    uint8_t stock[16] = {};
    for (unsigned k = 0; k < head; ++k) {
        const char* tok = kBrReqPattern + 3 * k;
        auto hex = [](char c) { return (uint8_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); };
        stock[k] = (uint8_t)(hex(tok[0]) << 4 | hex(tok[1]));
    }
    g_rlThunk = Alloc(128);
    g_rlTail = {EmitRecord(g_rlThunk, 'R'), g_req, head};
    auto back = [](void* ctx, const uint8_t* h, int chained, uintptr_t prev) {
        const Tail& tl = *(const Tail*)ctx;
        uint8_t* o = tl.at;
        uint64_t to = chained ? (uint64_t)prev : (uint64_t)(tl.site + tl.head);
        if (!chained) {
            memcpy(o, h, tl.head);
            o += tl.head;
        }
        o[0] = 0xFF;
        o[1] = 0x25;
        memset(o + 2, 0, 4);
        memcpy(o + 6, &to, 8);
        FlushInstructionCache(GetCurrentProcess(), tl.at, tl.head + 14);
        RaceOnce();
    };
    int chained = 0;
    uintptr_t prev = 0;
    return HcChainHead(g_req, stock, head, (uintptr_t)g_rlThunk, back, &g_rlTail, &chained, &prev);
}
// BossRematch sites.cpp HeadHooked: what its site resolution accepts as "another module's entry hook" over head 7
static bool BrHeadHooked(const uint8_t* p, size_t head) {
    if (p[0] != 0xE9) return false;
    for (size_t i = 5; i < head; ++i)
        if (p[i] != 0x90) return false;
    return true;
}
static std::string RunReq() {
    RecReset();
    ((ReqFn)g_req)(0x1234, 1, 2, 0);
    return g_rec;
}
static const char* WhoReq(const uint8_t* site) {
    if (site[0] == 0x48 && site[1] == 0xB8) return "old TR mov rax";
    if (site[0] != 0xE9) return "stock head";
    const uintptr_t a = HcRel32Dest(site, site);
    if (a == (uintptr_t)g_reqStub) return "TR stub";
    if (a == (uintptr_t)g_rlThunk) return "BR RLOG thunk";
    return "?";
}
static void ReqReset() {
    BuildReq();
    g_used = 0x4000;
    g_reqStub = g_rlThunk = nullptr;
    o_req = nullptr;
}
// order: "T", "R", "TR", "RT"; race = the second installs inside the first's read->write gap
static void ReqCase(const std::string& order, bool race) {
    ReqReset();
    std::string label = race ? "race " : "";
    for (char c : order) label += c == 'T' ? "TR," : "BR,";
    label.pop_back();
    if (race) g_race = order[1] == 'T' ? +[]() { InstallReqTR(); } : +[]() { InstallReqBR(); };
    for (size_t i = 0; i < order.size(); ++i) {
        const int rc = order[i] == 'T' ? InstallReqTR() : InstallReqBR();
        if (rc != HC_OK) printf("install %c failed %d\n", order[i], rc);
        if (race) break;  // the racer installed itself inside the first one's gap
    }
    std::string landed = order;
    if (race) std::swap(landed[0], landed[1]);
    std::string want(landed.rbegin(), landed.rend());
    want += 'N';
    std::string got = RunReq();
    // BR's site resolution must still accept the head (stock or E9 + NOPs over its 7 bytes) and the body after it
    const bool brResolves = !memcmp(g_req + 7, reqp + 7, 12) && (!memcmp(g_req, reqp, 7) || BrHeadHooked(g_req, 7));
    if (!brResolves) got += " (BR site unresolved)";
    Row("2239600", label, got, want, Hex(g_req, 8), WhoReq(g_req));
}
// a game thread calls the function while BR and TR install in each order (every call ends in native, nothing torn)
static void ReqStress(bool trFirst) {
    ReqReset();
    std::atomic<bool> stop{false};
    std::atomic<long> calls{0}, bad{0};
    std::thread th([&] {
        while (!stop) {
            RecReset();
            ((ReqFn)g_req)(1, 2, 3, 4);
            if (!g_nrec || g_rec[g_nrec - 1] != 'N') ++bad;
            ++calls;
        }
    });
    Sleep(20);
    if (trFirst) InstallReqTR(); else InstallReqBR();
    Sleep(5);
    if (trFirst) InstallReqBR(); else InstallReqTR();
    Sleep(20);
    stop = true;
    th.join();
    const std::string got = RunReq();
    const char* want = trFirst ? "RTN" : "TRN";
    printf("| 2239600 | stress: game thread calling during %s installs (%ld calls, %ld bad) | %s | %s | %s | %s | %s |\n",
           trFirst ? "TR,BR" : "BR,TR", calls.load(), bad.load(), Hex(g_req, 8).c_str(), WhoReq(g_req), got.c_str(), want,
           got == want && !bad ? "PASS" : "FAIL");
    if (got != want || bad) ++g_fail;
}
// the OLD pair: TR's 19-byte HOOK_IF after BR (skipped) and before BR (BR's chain refuses the mov rax head: RLOG dropped)
static void ReqOld() {
    ReqReset();
    InstallReqBR();
    const int r1 = InstallReqTR_old();
    std::string got = RunReq();
    printf("| 2239600 | OLD: BR RLOG, then TR HOOK_IF 19 B | %s | %s | %s | (TR skipped) | %s |\n", Hex(g_req, 8).c_str(), WhoReq(g_req),
           got.c_str(), r1 == HC_FOREIGN && got == "RN" ? "TR SKIPPED (reproduced)" : "not reproduced");
    ReqReset();
    InstallReqTR_old();
    const int r2 = InstallReqBR();
    got = RunReq();
    printf("| 2239600 | OLD: TR HOOK_IF 19 B, then BR RLOG | %s | %s | %s | (BR refused %d) | %s |\n", Hex(g_req, 8).c_str(), WhoReq(g_req),
           got.c_str(), r2, r2 == HC_FOREIGN && got == "TN" ? "BR DROPPED (reproduced)" : "not reproduced");
}

// HcSwap long heads (9..16 bytes crossing a 16-byte line: the parked-head path) and compare failure
static void SwapUnit() {
    uint8_t* p = g_page + 0x3000 + 0x0C;  // 14 bytes from 0x0C cross the 16-byte boundary
    uint8_t stock[14], repl[14], wrong[14];
    for (int i = 0; i < 14; ++i) stock[i] = (uint8_t)(0x40 + i), repl[i] = (uint8_t)(0xA0 + i), wrong[i] = stock[i];
    wrong[9] ^= 1;
    memcpy(p, stock, 14);
    const int r1 = HcSwap(p, wrong, repl, 14);
    const bool keep = memcmp(p, stock, 14) == 0;
    const int r2 = HcSwap(p, stock, repl, 14);
    const bool done = memcmp(p, repl, 14) == 0;
    uint8_t* q = g_page + 0x3100 + 0x02;  // 12 bytes inside one aligned 16 (cmpxchg16b)
    memcpy(q, stock, 12);
    const int r3 = HcSwap(q, stock, repl, 12);
    const bool ok = r1 == HC_CHANGED && keep && r2 == HC_OK && done && r3 == HC_OK && !memcmp(q, repl, 12);
    if (!ok) ++g_fail;
    printf("| HcSwap | 14-byte head across 16 B (park path): wrong expect -> %d kept=%d; right expect -> %d written=%d; 12 bytes in one "
           "16 B (cmpxchg16b) -> %d | | | | | %s |\n",
           r1, keep, r2, done, r3, ok ? "PASS" : "FAIL");
}

int main() {
    // the page must be within rel32 of itself only (fake image + stubs share it)
    g_page = (uint8_t*)VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    printf("| Site | Case (install order) | Final site bytes | Site jumps to | Ran (outer->inner) | Expected | Result |\n");
    printf("|---|---|---|---|---|---|---|\n");
    // 56529C: every load order of TR, BR, EF (Tour) and the 2-mod default (TR, BR)
    for (std::string o : {"TB", "BT"}) CallSiteCase(o, false);
    std::string all = "BET";
    std::sort(all.begin(), all.end());
    do CallSiteCase(all, false);
    while (std::next_permutation(all.begin(), all.end()));
    for (std::string o : {"TB", "BT", "TE", "ET", "BE"}) CallSiteCase(o, true);
    // the old Training write, racing BR: BR is dropped (the hazard)
    {
        BuildCallSite();
        g_used = 0x4000;
        g_trStub = g_brThunk = g_efThunk = nullptr;
        g_race = []() { InstallBR(); };
        InstallTR_old();
        const std::string got = RunCaller();
        const bool dropped = got.find('B') == std::string::npos;
        printf("| 56529C | OLD TR write, BR installs inside its gap | %s | %s | %s | (BR dropped) | %s |\n", Hex(g_callSite, 5).c_str(),
               Who(HcRel32Dest(g_callSite, g_callSite)), got.c_str(), dropped ? "HAZARD reproduced" : "not reproduced");
    }
    CallSiteStress();
    // 4CE90C: formkey on/off x KIFX on/off, both orders, and races
    for (int fk = 0; fk < 2; ++fk)
        for (int kx = 0; kx < 2; ++kx) {
            if (fk && kx) {
                FxCase(true, true, true, false);
                FxCase(true, true, false, false);
                FxCase(true, true, true, true);
                FxCase(true, true, false, true);
            } else {
                FxCase(fk != 0, kx != 0, true, false);
            }
        }
    FxOldStatic();
    // 2239600: BR RLOG / TR Fight-now arena swap alone, both orders, both races, stress, and the old pair (TASK #163188)
    for (std::string o : {"T", "R", "TR", "RT"}) ReqCase(o, false);
    for (std::string o : {"TR", "RT"}) ReqCase(o, true);
    ReqStress(true);
    ReqStress(false);
    ReqOld();
    SwapUnit();
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
