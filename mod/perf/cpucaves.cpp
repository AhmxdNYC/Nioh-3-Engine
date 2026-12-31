// cpucaves.cpp - see ../shared/ef/cpucaves.h. The caves use the DLC2 engine offsets (3.00.01 = 3.00.02 layout); on another build a fix
// installs only when its sites and deps are found by pattern.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../shared/ef/cpucaves.h"
#include "../shared/ef/padslots.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "mpcfile.h"
#include "vsmtiles_calc.h"

extern "C" {
extern uint32_t gal_enable;
extern uint64_t gal_resume;
extern uint32_t pp_enable, pp_mask, pp_ran, pp_skipped;
extern uint64_t pp_target;
extern uint32_t fpc_enable, fpc_tid;
extern uint64_t fpc_rlo, fpc_rhi, fpc_gaddr, fpc_orig, fpc_epoch, fpc_hits, fpc_misses, fpc_bypass;
extern uint32_t aabb_enable;
extern uint64_t aabb_resume;
extern uint32_t m1_enable, m1_refresh;
extern uint64_t m1_resume, m1_stock, m1c_resume;
extern uint32_t mpt_enable;
extern uint64_t mpt_count, mpt_resume, mpt_exit;
extern uint32_t vst_enable;
extern uint64_t vst_resume, vst_next;
void VstLevel(uint8_t* mgr, uint32_t level, const float (*corner)[4], float* box, float size);
extern uint32_t pgr_enable, pgr_skip, pgr_pass, pgr_other;
extern uint64_t pgr_resume, pgr_exit;
extern uint32_t e1_enable, e1_mask, e1_pass;
extern float e1_scale;
extern uint64_t e1_upd, e1_skip, e1_aback, e1_enq;
extern uint32_t cp_enable, spf_enable;
extern uint64_t cp_resume, spf_resume, spf_gworld;
extern uint32_t mq_enable, mq_count, dl_count, dl_enable, pt1_enable, pt1_owner, pt1_claims, pt1_saved;
extern uint64_t mq_resume, mq_calls, dl_fn, dl_resume, dl_skips;
extern uint64_t pt1_pAcq, pt1_pRel, pt1_ret, pt1_resB, pt1_resC, pt1_resD, pt1_jeD;
extern uint32_t mpcs_enable;
extern uint64_t mpcs_resB, mpcs_skipB, mpcs_resC, mpcs_skipC, mpcs_n28, mpcs_n26, mpcs_seen;
extern uint64_t gl1_resA, gl1_endA, gl1_resB, gl1_endB;
}

namespace cpucaves {

Settings set;

namespace {

constexpr uint32_t kRvaGfxGlobal = 0x45BA588;  // GfxDevice/KtglContext* g (FPC: g+3C60h stream generation)
constexpr uint32_t kRvaPadMgr = 0x45BA1E0;     // pad manager pointer (X1: +69850h + i*14h connected bytes)

// installed this session
bool onB = false, onPP = false, onFPC = false, onAABB = false, onM1 = false, onM2 = false, onJ1 = false, onX1 = false, onE1 = false, onS1 = false;
bool onCP = false, onDL = false, onSPF = false, onMQ = false, onMPCS = false, onPT1 = false;

volatile uint32_t* Live(uint32_t& v) { return reinterpret_cast<volatile uint32_t*>(&v); }

// ---- B
void LoadB(const ef::LoadCtx& c) {
    set.b = c.num(L"Patches", L"B", set.b);
}
void InstallB(const ef::InstallCtx& cx) {
    onB = cx.on("B", [&] {
        gal_resume = (uint64_t)(uintptr_t)(cx.item("B")->addr + 5);  // 3BC1C: the original binary search
        gal_enable = 1;
        return true;
    });
}

// ---- PP
void LoadPP(const ef::LoadCtx& c) {
    set.pp = c.num(L"Patches", L"PP", set.pp);
    set.ppPeriod = c.num(L"Tuning", L"PP_Period", set.ppPeriod);
    if (set.ppPeriod != 2 && set.ppPeriod != 4 && set.ppPeriod != 8 && set.ppPeriod != 16) set.ppPeriod = 4;
}
void InstallPP(const ef::InstallCtx& cx) {
    onPP = cx.on("PP", [&] {
        const uintptr_t t = ef::Callee(cx.item("PP")->addr);
        if (t != cx.item("PP")->expect) { PSkip_Off("EngineFix", "PP", "PP"); return false; }  // #163749
        pp_target = t;
        pp_mask = (uint32_t)(set.ppPeriod - 1);
        pp_enable = 1;
        return true;
    });
}
bool TunePP(const char* key, const char* val, char* reply, size_t n) {
    if (!_stricmp(key, "PP_Period")) {
        const int v = atoi(val);
        if (v != 2 && v != 4 && v != 8 && v != 16) {
            snprintf(reply, n, "PP_Period must be 2, 4, 8 or 16 (got %s)", val);
            return false;
        }
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&pp_mask), (LONG)(v - 1));
        snprintf(reply, n, "PP_Period = %d", v);
        N3EngineFix_Log("LIVE tuning: %s", reply);
        return true;
    }
    return false;
}

// ---- FPC
void LoadFPC(const ef::LoadCtx& c) {
    set.fpc = c.num(L"Patches", L"FPC", set.fpc);
}
void InstallFPC(const ef::InstallCtx& cx) {
    onFPC = cx.on("FPC", [&] {
        auto ntH = patcher::Nt(cx.base);
        auto sec = IMAGE_FIRST_SECTION(ntH);
        for (WORD i = 0; i < ntH->FileHeader.NumberOfSections; ++i, ++sec)
            if (!memcmp(sec->Name, ".rdata\0", 7)) {
                fpc_rlo = (uint64_t)(uintptr_t)(cx.base + sec->VirtualAddress);
                fpc_rhi = fpc_rlo + sec->Misc.VirtualSize;
            }
        if (!fpc_rlo) { cx.log("FPC: no .rdata section - skipped"); return false; }
        if (!cx.gameAddr(kRvaGfxGlobal, fpc_gaddr, "FPC", nullptr)) return false;
        fpc_orig = (uint64_t)cx.item("FPC")->expect;
        fpc_tid = 0;  // filled in by the stats thread once [App]Game exists and frames advance
        fpc_enable = 1;
        return true;
    });
}
void TickFPC(unsigned sec) {
    static uint32_t lastEpoch = 0;
    static bool haveEpoch = false;
    static DWORD candTid = 0;
    using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static const GetDescFn getDesc = [] {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");
        if (!k) k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<GetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
    }();
    // FPC: cache only on [App]Game, and only once its frames advance (g+3C60h moving), like the script's `on`
    if (onFPC && !fpc_tid && sec % 2 == 0 && getDesc) {
        if (!candTid) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (snap != INVALID_HANDLE_VALUE) {
                THREADENTRY32 te{};
                te.dwSize = sizeof(te);
                for (BOOL ok = Thread32First(snap, &te); ok && !candTid; ok = Thread32Next(snap, &te)) {
                    if (te.th32OwnerProcessID != GetCurrentProcessId()) continue;
                    if (HANDLE th = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID)) {
                        PWSTR d = nullptr;
                        if (SUCCEEDED(getDesc(th, &d)) && d) {
                            if (!wcscmp(d, L"[App]Game")) candTid = te.th32ThreadID;
                            LocalFree(d);
                        }
                        CloseHandle(th);
                    }
                }
                CloseHandle(snap);
            }
        }
        const uint64_t g = *reinterpret_cast<volatile uint64_t*>(fpc_gaddr);
        const uint32_t ep = g ? *reinterpret_cast<volatile uint32_t*>(g + 0x3C60) : 0;
        if (candTid && g && haveEpoch && ep != lastEpoch) {
            fpc_tid = candTid;
            N3EngineFix_Log("FPC: [App]Game is TID %lu and frames advance - the FindParam cache is live", candTid);
        }
        lastEpoch = ep;
        haveEpoch = g != 0;
    }
}

// ---- AABB
void LoadAABB(const ef::LoadCtx& c) {
    set.aabb = c.num(L"Patches", L"AABB", set.aabb);
}
void InstallAABB(const ef::InstallCtx& cx) {
    onAABB = cx.on("AABB", [&] {
        aabb_resume = (uint64_t)(uintptr_t)(cx.item("AABB")->addr + 5);  // 6EA55 push rbp
        aabb_enable = set.aabb == 1 ? 1u : 0u;  // 2 = installed with the switch off (live A/B from the menu / vpad)
        return true;
    });
    if (onAABB) cx.log("AABB: SSE character AABB cave installed, switch %s", aabb_enable ? "ON" : "off");
}

// ---- M1
void LoadM1(const ef::LoadCtx& c) {
    set.m1 = c.num(L"Patches", L"M1", set.m1);
}
void InstallM1(const ef::InstallCtx& cx) {
    onM1 = cx.on("M1", [&] {
        uint8_t* a = cx.item("M1")->addr;
        m1_stock = (uint64_t)(uintptr_t)(a + 7);                     // A0E58
        m1_resume = (uint64_t)(uintptr_t)(a + (0xA0ECC - 0xA0E51));  // A0ECC
        m1c_resume = (uint64_t)(uintptr_t)(cx.item("M1C")->addr + 5);  // A0CF6
        m1_enable = 1;
        return true;
    });
}

// ---- M2
void LoadM2(const ef::LoadCtx& c) {
    set.m2 = c.num(L"Patches", L"M2", set.m2);
}
void InstallM2(const ef::InstallCtx& cx) {
    onM2 = cx.group("M2", set.m2 != 0, nullptr);
}

// ---- M2S
void LoadM2S(const ef::LoadCtx& c) {
    set.m2s = c.num(L"Patches", L"M2S", set.m2s);
}
void InstallM2S(const ef::InstallCtx& cx) {
    // Reuse M2e's single manifest row so overlapping byte patches cannot coexist.
    // Both seed loads reach an unconditional retained locked CAS before any other memory access.
    // Full M2 takes precedence if explicitly requested; do not partially combine the two groups.
    if (set.m2s && set.m2) cx.log("M2S: skipped because full M2 is requested; no extra seed site installed");
    if (set.m2s && !set.m2) {
        std::vector<patcher::Item*> seed{cx.item("M2e"), cx.item("M2S0")};
        bool ok = seed[0] && seed[1] && cx.allFound(seed) && cx.depsOk("M2S");  // #anybuild: sites + deps by pattern on another build
        if (cx.run("M2S", seed, ok))
            cx.log("M2S: ON (2 completion seed loads; retained locked CAS barriers; startup-only)");
    }
}

// ---- J1
void LoadJ1(const ef::LoadCtx& c) {
    set.j1 = c.num(L"Patches", L"J1", set.j1);
}
void InstallJ1(const ef::InstallCtx& cx) {
    onJ1 = cx.on("J1", nullptr);
}

// ---- X1
void LoadX1(const ef::LoadCtx& c) {
    set.x1 = c.num(L"Patches", L"X1", set.x1);
    if (!c.controllerFeatures) set.x1 = 0;  // the game reads its pads at the stock time, on stock code
    if (c.wine) set.x1 = 0;                 // Proton / Wine: an empty slot costs nothing there, so its search stays the game's own
}
void InstallX1(const ef::InstallCtx& cx) {
    onX1 = cx.on("X1", [&] {
        uint8_t* a = cx.item("X1")->addr;  // FF 15 disp32
        uint8_t* slot = a + 6 + *(int32_t*)(a + 2);
        bool same = true;
        for (const char* id : {"X1A", "X1P"}) {  // the active slot's read right after the scan, and the game's search every 2 s: the same import
            const uint8_t* b = cx.item(id)->addr;
            same = same && b + 6 + *(const int32_t*)(b + 2) == slot;
        }
        if (!cx.inModule((uintptr_t)slot) || !*(void**)slot || !same) {
            cx.log("X1: IAT slot looks wrong");
            PSkip_Off("EngineFix", "X1", "X1");  // #163749
            return false;
        }
        if (!cx.gameAddr(kRvaPadMgr, x1_pmgr, "X1", nullptr)) return false;
        x1_iat = (uint64_t)(uintptr_t)slot;
        const HMODULE xi = GetModuleHandleW(L"xinput1_4.dll");
        if (!padslots::Start(xi ? (padsearch::Read)(void*)GetProcAddress(xi, "XInputGetState") : nullptr))
            cx.log("X1: no search for controllers on a thread of its own - the game goes on asking the empty slots itself");
        x1_enable = 1;
        return true;
    });
}

// One "KEY = 0 / 1" live switch of an installed cave, for an A/B in one launch.
bool TuneSwitch(const char* name, uint32_t& enable, bool installed, const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, name) != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) {
        snprintf(reply, n, "%s must be 0 or 1 (got %s)", name, val);
        return false;
    }
    if (!installed) {
        snprintf(reply, n, "%s is not installed: set [Patches] %s = 1 and start the game again", name, name);
        return false;
    }
    const long was = InterlockedExchange(reinterpret_cast<volatile LONG*>(&enable), atoi(val));
    snprintf(reply, n, "%s = %s (was %ld)", name, val, was);
    N3EngineFix_Log("LIVE tuning: %s", reply);
    return true;
}
bool TuneM1(const char* key, const char* val, char* reply, size_t n) { return TuneSwitch("M1", m1_enable, m1_resume != 0, key, val, reply, n); }

// ---- VST: the shadow tile test (vsmtiles_calc.h)
vsmtiles::PlaneFn vstPlane;
void LoadVST(const ef::LoadCtx& c) {
    set.vst = c.num(L"Patches", L"VST", set.vst);
}
const uint8_t* CallTarget(const uint8_t* call) {
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    return call[0] == 0xE8 ? call + 5 + rel : nullptr;
}
bool SameCode(const uint8_t* p, const char* hex) {  // hex bytes, ?? = any
    for (; p && *hex; ++p, hex += hex[2] ? 3 : 2)
        if (hex[0] != '?' && *p != (uint8_t)strtoul(hex, nullptr, 16)) return false;
    return p != nullptr;
}
// The small functions the game's triangle-box test calls, by the place of the call in it.
const struct { uint32_t call; const char* code; } kVstLeaf[] = {
    {0x68, "48 83 EC 28 83 64 24 0C 00 48 8D 41 10 48 2B C8 4C 8D 0C 24 4C 2B C8 41 B8 04 00 00 00 F3 0F 10 04 01 F3 0F 58 00 F3 41 0F 11 04 01 48 83 C0 04 49 83 E8 01 75 E7 0F 28 04 24 44 21 44 24 0C 33 C0 66 0F 7F 44 24 10 F3 0F 10 44 04 10 F3 0F 59 05 ?? ?? ?? ?? F3 0F 11 04 04 48 83 C0 04 48 83 F8 10 7C E3 0F 28 04 24 48 8B C2 66 0F 7F 02 48 83 C4 28 C3"},
    {0x7B, "48 83 EC 18 F3 0F 10 19 48 8B C2 F3 41 0F 5C 18 F3 0F 10 41 04 F3 41 0F 5C 40 04 F3 0F 10 49 08 F3 41 0F 5C 48 08 F3 0F 10 51 0C F3 41 0F 5C 50 0C 0F C6 DB E1 F3 0F 10 D8 0F C6 DB C6 F3 0F 10 D9 0F C6 DB 27 F3 0F 10 DA 0F C6 DB 39 66 0F 7F 1A 48 83 C4 18 C3"},
    {0x62E, "0F 28 41 30 48 8B C2 66 0F 7F 02 C7 42 0C 00 00 00 00 C3"},
    {0x676, "F3 0F 11 09 48 8B C1 F3 0F 11 51 04 F3 0F 11 59 08 C7 41 0C 00 00 00 00 C3"},
    {0x687, "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? F3 0F 58 43 0C 48 83 C4 20 5B C3"},
    {0x698, "F3 0F 10 0D ?? ?? ?? ?? 48 8B C2 F3 0F 10 01 F3 0F 10 59 04 0F 57 C1 F3 0F 10 51 08 0F 57 D9 F3 0F 11 02 0F 57 D1 F3 0F 11 5A 04 F3 0F 11 52 08 C7 42 0C 00 00 00 00 C3"},
};
void InstallVST(const ef::InstallCtx& cx) {
    if (cx.on("VST", [&] {
            const uint8_t* a = cx.item("VST")->addr;                      // 14772A
            const uint8_t* test = CallTarget(a + (0x1479F3 - 0x14772A));  // 147B50
            bool ok = test != nullptr;
            for (const auto& l : kVstLeaf) ok = ok && SameCode(CallTarget(test + l.call), l.code);
            ok = ok && SameCode(CallTarget(CallTarget(test + 0x687) + 9), "F3 0F 10 41 04 F3 0F 59 42 04 F3 0F 10 09 F3 0F 59 0A F3 0F 10 51 08 F3 0F 59 52 08 F3 0F 58 C1 F3 0F 58 C2 C3");
            const auto f = [&](int insn, int disp, int len) {  // the float a rip-relative operand reads; signed: insn lies before the hook
                int32_t rel;
                float v;
                memcpy(&rel, a + (insn - 0x14772A) + disp, 4);
                memcpy(&v, a + (insn - 0x14772A) + len + rel, 4);
                return v;
            };
            ok = ok && f(0x147558, 5, 9) == 0.5f && f(0x147568, 5, 9) == 1.0f && f(0x14788F, 3, 7) == 0.5f;
            vstPlane = ok ? (vsmtiles::PlaneFn)CallTarget(a + (0x1479B4 - 0x14772A)) : nullptr;
            if (!vstPlane) { PSkip_Off("EngineFix", "VST", "VST"); return false; }
            vst_resume = (uint64_t)(uintptr_t)(a + 6);
            vst_next = (uint64_t)(uintptr_t)(a + (0x147A66 - 0x14772A));
            vst_enable = set.vst == 1;
            return true;
        }))
        cx.log("VST: shadow tile test, four triangles at once: %s (live: Tuning.VST = 0 / 1)", vst_enable ? "on" : "installed, off");
}
bool TuneVST(const char* key, const char* val, char* reply, size_t n) { return TuneSwitch("VST", vst_enable, vst_resume != 0, key, val, reply, n); }

// ---- MPT: the page countdown, its length worked out once
void LoadMPT(const ef::LoadCtx& c) {
    set.mpt = c.num(L"Patches", L"MPT", set.mpt);
}
void InstallMPT(const ef::InstallCtx& cx) {
    if (cx.on("MPT", [&] {
            const uint8_t* a = cx.item("MPT")->addr;  // 80F97
            const uint8_t* count = CallTarget(a + 0x49);  // 80FE0, the same function as the call under the hook
            if (!SameCode(count, "8B 41 20 C1 E0 10 44 8B C0 85 C0 74 1B 48 8B 41 18 8B 40 48 49 81 F8 00 00 04 00 75 05 48 C1 E8 12 C3 33 D2 49 F7 F0 C3 33 C0 C3")) { PSkip_Off("EngineFix", "MPT", "MPT"); return false; }
            mpt_count = (uint64_t)(uintptr_t)count;
            mpt_resume = (uint64_t)(uintptr_t)(a + 8);
            mpt_exit = (uint64_t)(uintptr_t)(a + 0x53);
            mpt_enable = set.mpt == 1;
            return true;
        }))
        cx.log("MPT: page countdown without a call per page: %s (live: Tuning.MPT = 0 / 1)", mpt_enable ? "on" : "installed, off");
}
bool TuneMPT(const char* key, const char* val, char* reply, size_t n) { return TuneSwitch("MPT", mpt_enable, mpt_resume != 0, key, val, reply, n); }

// ---- PGR
void LoadPGR(const ef::LoadCtx& c) {
    set.pgr = c.num(L"Patches", L"PGR", set.pgr);
}
void InstallPGR(const ef::InstallCtx& cx) {
    if (cx.on("PGR", [&] {
            const uint8_t* a = cx.item("PGR")->addr;  // cmp (7) / mov rbx,rdx (3) / mov rdi,rcx (3) / jne exit (2)
            if (a[13] != 0x75) { PSkip_Off("EngineFix", "PGR", "PGR"); return false; }
            pgr_resume = (uint64_t)(uintptr_t)(a + 7);
            pgr_exit = (uint64_t)(uintptr_t)(a + 15 + (int8_t)a[14]);
            pgr_enable = set.pgr == 1;
            return true;
        }))
        cx.log("PGR: closed menu handlers skip the pause gate: %s (live: Tuning.PGR = 0 / 1)", pgr_enable ? "on" : "installed, off");
}
// Tuning.PGR = 0 / 1 switches it during the game, for an A/B in one launch. The answer and the log line carry the counts since the last switch.
bool TunePGR(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "PGR") != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) {
        snprintf(reply, n, "PGR must be 0 or 1 (got %s)", val);
        return false;
    }
    if (!pgr_resume) {
        snprintf(reply, n, "PGR is not installed: set [Patches] PGR = 1 or 2 and start the game again");
        return false;
    }
    static uint32_t s0 = 0, p0 = 0, o0 = 0;
    const uint32_t s = *Live(pgr_skip), p = *Live(pgr_pass), o = *Live(pgr_other);
    const long was = InterlockedExchange(reinterpret_cast<volatile LONG*>(&pgr_enable), atoi(val));
    snprintf(reply, n, "PGR = %s (was %ld: %u skipped, %u the game's way, %u of these with their own test)", val, was, s - s0, p - p0, o - o0);
    s0 = s, p0 = p, o0 = o;
    N3EngineFix_Log("LIVE tuning: %s", reply);
    return true;
}

// ---- E1
void LoadE1(const ef::LoadCtx& c) {
    set.e1 = c.num(L"Patches", L"E1", set.e1);
    set.e1N = c.num(L"Tuning", L"E1_N", set.e1N);
    if (set.e1N != 1 && set.e1N != 2 && set.e1N != 4 && set.e1N != 8) set.e1N = 2;
}
void InstallE1(const ef::InstallCtx& cx) {
    onE1 = cx.on("E1", [&] {
        const uintptr_t enq = ef::Callee(cx.item("E1B")->addr);
        if (enq != cx.item("E1B")->expect) { PSkip_Off("EngineFix", "E1", "E1"); return false; }  // #163749
        e1_enq = enq;
        e1_aback = (uint64_t)(uintptr_t)(cx.item("E1A")->addr + 5);  // 7E82B9
        e1_mask = (uint32_t)(set.e1N - 1);
        e1_scale = (float)set.e1N;
        e1_enable = 1;
        return true;
    });
}

// ---- S1
void LoadS1(const ef::LoadCtx& c) {
    set.s1 = c.num(L"Patches", L"S1", set.s1);
}
void InstallS1(const ef::InstallCtx& cx) {
    onS1 = cx.on("S1", nullptr);
}

// ---- ESM1
void LoadESM1(const ef::LoadCtx& c) {
    set.esm1 = c.num(L"Patches", L"ESM1", set.esm1);
}
void InstallESM1(const ef::InstallCtx& cx) {
    // ESM1 (notes\gpu-resolution-audit.md): EsmLevelFromRes 147324 maps RS+16D8 (2048 at SHADOW HIGH) to the directional-ESM
    // array index 3 (2048^2); the 3-byte patch at 14733E (setge al -> xor eax,eax) makes it index 2 (1024^2) for any size >= 1024.
    // The ESM only feeds volumetric fog in-scattering and LPV indirect. Next launch only; no menu item.
    cx.on("ESM1", nullptr);
}

// ---- GL1
void LoadGL1(const ef::LoadCtx& c) {
    set.gl1 = c.num(L"Patches", L"GL1", set.gl1);
}
void InstallGL1(const ef::InstallCtx& cx) {
    // GL1 (1.7.14, notes\gamelogic.md): software prefetch of the task 3 entries ahead in the two mission task-list walks
    // (E266D1 proximity pass, E26690 task-state pass). No architectural effect. Next launch only; no menu item.
    if (cx.on("GL1", [&] {
            uint8_t* a = cx.item("GL1a")->addr;  // DLC2: cmp rbx,[rdi] (3) / je rel8 (2)
            uint8_t* b = cx.item("GL1b")->addr;  // DLC2: cmp rbx,[rsi] (3) / je rel32 (6)
            if (a[3] != 0x74 || b[3] != 0x0F || b[4] != 0x84) {
                cx.log("GL1: loop exits are not where the cave expects them");
                PSkip_Off("EngineFix", "GL1", "GL1");  // #163749
                return false;
            }
            gl1_resA = (uint64_t)(uintptr_t)(a + 5);
            gl1_endA = (uint64_t)(uintptr_t)(a + 5 + *(int8_t*)(a + 4));
            gl1_resB = (uint64_t)(uintptr_t)(b + 9);
            gl1_endB = (uint64_t)(uintptr_t)(b + 9 + *(int32_t*)(b + 5));
            if (!cx.inModule((uintptr_t)gl1_endA) || !cx.inModule((uintptr_t)gl1_endB)) {
                cx.log("GL1: loop exits are not where the cave expects them");
                PSkip_Off("EngineFix", "GL1", "GL1");  // #163749
                return false;
            }
            return true;
        }))
        cx.log("GL1: task-list prefetch installed (E266D1 proximity pass, E26690 task-state pass)");
}

// ---- CP
void LoadCP(const ef::LoadCtx& c) {
    set.cp = c.num(L"Patches", L"CP", set.cp);
}
void InstallCP(const ef::InstallCtx& cx) {
    // CP / DL / SPF: worker loop prefetch + dead-lookup skip caves (live switches; 2 = installed, switched off).
    onCP = cx.on("CP", [&] {
        cp_resume = (uint64_t)(uintptr_t)(cx.item("CP")->addr + 7);
        dl_fn = (uint64_t)(uintptr_t)(cx.item("DL")->addr + 8);           // 4E62D (stock first-search continue)
        dl_resume = (uint64_t)(uintptr_t)(cx.base + Grva(0xD8400));         // 4E68D (skip first inlined search)
        cp_enable = set.cp == 1 ? 1u : 0u;
        dl_enable = set.dl == 1 ? 1u : 0u;
        dl_count = set.cpuStats ? 1u : 0u;
        return true;
    });
    onDL = onCP;
}

// ---- DL
void LoadDL(const ef::LoadCtx& c) {
    set.dl = c.num(L"Patches", L"DL", set.dl);
}

// ---- SPF
void LoadSPF(const ef::LoadCtx& c) {
    set.spf = c.num(L"Patches", L"SPF", set.spf);
}
void InstallSPF(const ef::InstallCtx& cx) {
    onSPF = cx.on("SPF", [&] {
        uint8_t* a = cx.item("SPF")->addr;  // 48 8B 05 rel32: mov rax,[rip+rel] = g_CollisionWorld
        const uintptr_t gw = (uintptr_t)(a + 7 + *(int32_t*)(a + 3));
        if (gw != (uintptr_t)(cx.base + Grva(0x45B9E58))) {
            cx.log("SPF: g_CollisionWorld reference differs");
            PSkip_Off("EngineFix", "SPF", "SPF");  // #163749
            return false;
        }
        spf_gworld = gw;
        spf_resume = (uint64_t)(uintptr_t)(a + 7);  // DB8C6
        spf_enable = set.spf == 1 ? 1u : 0u;
        return true;
    });
    if (onCP || onSPF)
        cx.log("CP/SPF: worker prefetch caves installed: CP %s, SPF %s", !onCP ? "-" : cp_enable ? "ON" : "off",
            !onSPF ? "-" : spf_enable ? "ON" : "off");
    if (onDL) cx.log("DL: dead first part-map lookup (D83F4, CP group) switch %s", dl_enable ? "ON" : "off");
}

// ---- MQ
void LoadMQ(const ef::LoadCtx& c) {
    set.mq = c.autoNum(L"Patches", L"MQ", set.mq, 1, 0, "Wine: bit-exact, CPU power only; Windows: no fps gain measured");
    set.cpuStats = c.num(L"Patches", L"CpuStats", set.cpuStats);
}
void InstallMQ(const ef::InstallCtx& cx) {
    // MQ (1.7.12): bit-exact SSE MatrixFromScaleQuatTrans (88780); the cave falls back to the stock body when off
    onMQ = cx.on("MQ", [&] {
        mq_resume = (uint64_t)(uintptr_t)(cx.item("MQ")->addr + 10);  // 8878A
        if (!IsProcessorFeaturePresent(37 /*PF_SSE4_1_INSTRUCTIONS_AVAILABLE*/)) { cx.log("MQ: needs SSE4.1"); return false; }
        mq_enable = set.mq == 1 ? 1u : 0u;
        mq_count = set.cpuStats ? 1u : 0u;
        return true;
    });
    if (onMQ) cx.log("MQ: MatrixFromScaleQuatTrans SSE cave installed, switch %s", mq_enable ? "ON" : "off");
}
void TickMQ(unsigned sec) {  // MQ, PT1 and DL share this line
    if (sec % 30 == 0 && (onMQ || onPT1 || onDL)) {
        static uint64_t pMq = 0, pDl = 0;
        static uint32_t pCl = 0, pSv = 0;
        const uint64_t mqc = mq_calls, dls = dl_skips;
        const uint32_t cl = pt1_claims, sv = pt1_saved;
        N3EngineFix_Log("stats cpu: MQ %s, calls %llu (+%llu in 30 s) | PT1 %s, textures claimed %u (+%u), lock pairs saved %u (+%u) | DL %s, "
            "lookups skipped %llu (+%llu)%s",
            onMQ ? (mq_enable ? "ON" : "off") : "-", (unsigned long long)mqc, (unsigned long long)(mqc - pMq),
            onPT1 ? (pt1_enable ? "ON" : "off") : "-", cl, cl - pCl, sv, sv - pSv,
            onDL ? (dl_enable ? "ON" : "off") : "-", (unsigned long long)dls, (unsigned long long)(dls - pDl),
            set.cpuStats ? "" : " (MQ/DL counters need [Patches] CpuStats = 1)");
        pMq = mqc; pDl = dls; pCl = cl; pSv = sv;
    }
}

// ---- MPCS
void LoadMPCS(const ef::LoadCtx& c) {
    set.mpcs = c.num(L"Patches", L"MPCS", set.mpcs);
}
void InstallMPCS(const ef::InstallCtx& cx) {
    // MPCS (1.7.47, notes\meshlet-frontend.md 3): with the `mpc` build of 0x29ee0902.file MeshletPreculling 5301FC records MPC #28-#31
    // (1 <= cnt <= 1024) and #26 (#23 dispatched) only as no-ops; the caves drop those dispatches + their UAV barrier tokens via the
    // engine's own bind-failed paths. Refused without that exact file (sha256). Next launch only; no menu item. 2 = installed, switch off.
    if (set.mpcs) {
        char why[200];
        const bool fileOk = mpcfile::MpcFileOk(why, sizeof why);
        if (!fileOk) cx.log("MPCS: NOT installed - %s (install the mpc item first: gpu-shaders\\apply_sweep.ps1 -Item mpc)", why);
        onMPCS = cx.group("MPCS", fileOk, [&] {
            uint8_t* a = cx.item("MPCSa")->addr;
            uint8_t* b = cx.item("MPCSb")->addr;
            uint8_t* c = cx.item("MPCSc")->addr;
            if (a + 0x11 != b || c - b != 0x53C) {
                cx.log("MPCS: sites are not where the caves expect them");
                PSkip_Off("EngineFix", "MPCS", "MPCS");  // #163749
                return false;
            }
            if (!cx.gameAddr(0x5313C5, mpcs_skipB, "MPCS", nullptr) || !cx.gameAddr(0x5315C5, mpcs_skipC, "MPCS", nullptr)) return false;  // deps-checked: the #24 section / #26 bind-failed path
            mpcs_resB = (uint64_t)(uintptr_t)(b + 8);                // 530FEC: #28 PSO bind
            mpcs_resC = (uint64_t)(uintptr_t)(c + 8);                // 531528: #26 PSO bind
            mpcs_enable = set.mpcs == 1 ? 1u : 0u;
            return true;
        });
        if (onMPCS)
            cx.log("MPCS: MPC tail skip installed (%s), switch %s: MeshletPreculling drops #28-#31 when 1 <= cnt <= 1024 and #26 when #23 was dispatched",
                why, mpcs_enable ? "ON" : "off");
    }
}
void TickMPCS(unsigned sec) {
    if (onMPCS && sec % 30 == 0) {       // 1.7.47 MPCS
        static uint64_t p28 = 0, p26 = 0, pSeen = 0;
        const uint64_t a = mpcs_n28, b = mpcs_n26, c = mpcs_seen;
        N3EngineFix_Log("stats/s MPCS: MPC tail decisions %.1f/s, #28-#31 tails skipped %.1f/s (4 dispatches + 8 UAV barriers each), #26 skipped %.1f/s "
            "(switch %s)", (double)(c - pSeen) / 30.0, (double)(a - p28) / 30.0, (double)(b - p26) / 30.0, mpcs_enable ? "ON" : "off");
        p28 = a; p26 = b; pSeen = c;
    }
}

// ---- PT1
void LoadPT1(const ef::LoadCtx& c) {
    set.pt1 = c.num(L"Patches", L"PT1", set.pt1);
}
void InstallPT1(const ef::InstallCtx& cx) {
    // PT1 (1.7.12): TextureStreamRequestTiles holds the pool lock once per texture. A live switch only gates new
    // textures (the bytes are never restored mid-loop), so switching off is always safe.
    onPT1 = cx.on("PT1", [&] {
        auto slotOf = [&](const char* id) -> uint8_t* {  // FF 15 disp32 at the site
            uint8_t* a = cx.item(id)->addr;
            return a + 6 + *(int32_t*)(a + 2);
        };
        uint8_t* sa = slotOf("PT1a");
        uint8_t* sr = slotOf("PT1r");
        if (sa != cx.base + Grva(0x38E2628) || sr != cx.base + Grva(0x38E2630) || !*(void**)sa || !*(void**)sr) {
            cx.log("PT1: SRW lock IAT slots look wrong");
            PSkip_Off("EngineFix", "PT1", "PT1");  // #163749
            return false;
        }
        if (!cx.gameAddr(0x1297FE, pt1_ret, "PT1", nullptr) || !cx.gameAddr(0x129658, pt1_resB, "PT1", nullptr) || !cx.gameAddr(0x129835, pt1_resC, "PT1", nullptr) ||
            !cx.gameAddr(0x1298BD, pt1_resD, "PT1", nullptr) || !cx.gameAddr(0x129943, pt1_jeD, "PT1", nullptr))
            return false;
        pt1_pAcq = (uint64_t)(uintptr_t)*(void**)sa;
        pt1_pRel = (uint64_t)(uintptr_t)*(void**)sr;
        pt1_enable = set.pt1 == 1 ? 1u : 0u;
        return true;
    });
    if (onPT1) cx.log("PT1: pool lock held once per texture in TextureStreamRequestTiles, switch %s", pt1_enable ? "ON" : "off");
}

// ---- parts of the shared "stats/s exp" line
uint32_t Since(uint32_t now, uint32_t& last) { const uint32_t d = now - last; last = now; return d; }
unsigned long long Since(uint64_t now, uint64_t& last) { const uint64_t d = now - last; last = now; return d; }
void RatePP(char* out, size_t n) {
    static uint32_t ran = 0, skipped = 0;
    const uint32_t r = Since(pp_ran, ran), s = Since(pp_skipped, skipped);
    snprintf(out, n, "PP scans %u skipped %u", r / 30, s / 30);
}
void RateFPC(char* out, size_t n) {
    static uint64_t hits = 0, misses = 0, bypass = 0;
    const unsigned long long h = Since(fpc_hits, hits), m = Since(fpc_misses, misses), b = Since(fpc_bypass, bypass);
    snprintf(out, n, "FPC hits %llu misses %llu (%.0f %%) bypass %llu", h / 30, m / 30, h + m ? 100.0 * h / (h + m) : 0.0, b / 30);
}
void RateM1(char* out, size_t n) {
    static uint32_t refreshes = 0;
    snprintf(out, n, "M1 refreshes %u", Since(m1_refresh, refreshes) / 30);
}
void RateX1(char* out, size_t n) {
    static uint32_t skipped = 0, passed = 0;
    const uint32_t s = Since(x1_skip, skipped), p = Since(x1_pass, passed);
    snprintf(out, n, "X1 skipped %u passed %u", s / 30, p / 30);
}
void RateE1(char* out, size_t n) {
    static uint32_t passes = 0;
    static uint64_t updated = 0, skipped = 0;
    const uint32_t p = Since(e1_pass, passes);
    const unsigned long long u = Since(e1_upd, updated), s = Since(e1_skip, skipped);
    snprintf(out, n, "E1 passes %u updated %llu skipped %llu", p / 30, u / 30, s / 30);
}

// ---- menu switches; M2, J1 and S1 are code bytes only
const ef::SwitchRow kRowB = {"B", &set.b, &onB, Live(gal_enable)};
const ef::SwitchRow kRowPP = {"PP", &set.pp, &onPP, Live(pp_enable)};
const ef::SwitchRow kRowFPC = {"FPC", &set.fpc, &onFPC, Live(fpc_enable)};
const ef::SwitchRow kRowAABB = {"AABB", &set.aabb, &onAABB, Live(aabb_enable)};
const ef::SwitchRow kRowM1 = {"M1", &set.m1, &onM1, Live(m1_enable)};
const ef::SwitchRow kRowM2 = {"M2", &set.m2, &onM2, nullptr};
const ef::SwitchRow kRowJ1 = {"J1", &set.j1, &onJ1, nullptr};
const ef::SwitchRow kRowX1 = {"X1", &set.x1, &onX1, Live(x1_enable)};
const ef::SwitchRow kRowE1 = {"E1", &set.e1, &onE1, Live(e1_enable)};
const ef::SwitchRow kRowS1 = {"S1", &set.s1, &onS1, nullptr};
const ef::SwitchRow kRowCP = {"CP", &set.cp, &onCP, Live(cp_enable)};
const ef::SwitchRow kRowDL = {"DL", &set.dl, &onDL, Live(dl_enable)};
const ef::SwitchRow kRowSPF = {"SPF", &set.spf, &onSPF, Live(spf_enable)};
const ef::SwitchRow kRowMQ = {"MQ", &set.mq, &onMQ, Live(mq_enable)};
const ef::SwitchRow kRowPT1 = {"PT1", &set.pt1, &onPT1, Live(pt1_enable)};

}  // namespace

const ef::Feature kB = {"B", &LoadB, &InstallB, nullptr, nullptr, nullptr, &kRowB, 1};
const ef::Feature kPP = {"PP", &LoadPP, &InstallPP, nullptr, &RatePP, &TunePP, &kRowPP, 1};
const ef::Feature kFPC = {"FPC", &LoadFPC, &InstallFPC, &TickFPC, &RateFPC, nullptr, &kRowFPC, 1};
const ef::Feature kAABB = {"AABB", &LoadAABB, &InstallAABB, nullptr, nullptr, nullptr, &kRowAABB, 1};
const ef::Feature kM1 = {"M1", &LoadM1, &InstallM1, nullptr, &RateM1, &TuneM1, &kRowM1, 1};
const ef::Feature kM2 = {"M2", &LoadM2, &InstallM2, nullptr, nullptr, nullptr, &kRowM2, 1};
const ef::Feature kM2S = {"M2S", &LoadM2S, &InstallM2S};
const ef::Feature kJ1 = {"J1", &LoadJ1, &InstallJ1, nullptr, nullptr, nullptr, &kRowJ1, 1};
const ef::Feature kX1 = {"X1", &LoadX1, &InstallX1, nullptr, &RateX1, nullptr, &kRowX1, 1};
const ef::Feature kPGR = {"PGR", &LoadPGR, &InstallPGR, nullptr, nullptr, &TunePGR};
const ef::Feature kVST = {"VST", &LoadVST, &InstallVST, nullptr, nullptr, &TuneVST};
const ef::Feature kMPT = {"MPT", &LoadMPT, &InstallMPT, nullptr, nullptr, &TuneMPT};
const ef::Feature kE1 = {"E1", &LoadE1, &InstallE1, nullptr, &RateE1, nullptr, &kRowE1, 1};
const ef::Feature kS1 = {"S1", &LoadS1, &InstallS1, nullptr, nullptr, nullptr, &kRowS1, 1};
const ef::Feature kESM1 = {"ESM1", &LoadESM1, &InstallESM1};
const ef::Feature kGL1 = {"GL1", &LoadGL1, &InstallGL1};
const ef::Feature kCP = {"CP", &LoadCP, &InstallCP, nullptr, nullptr, nullptr, &kRowCP, 1};
const ef::Feature kDL = {"DL", &LoadDL, nullptr, nullptr, nullptr, nullptr, &kRowDL, 1};
const ef::Feature kSPF = {"SPF", &LoadSPF, &InstallSPF, nullptr, nullptr, nullptr, &kRowSPF, 1};
const ef::Feature kMQ = {"MQ", &LoadMQ, &InstallMQ, &TickMQ, nullptr, nullptr, &kRowMQ, 1};
const ef::Feature kMPCS = {"MPCS", &LoadMPCS, &InstallMPCS, &TickMPCS};
const ef::Feature kPT1 = {"PT1", &LoadPT1, &InstallPT1, nullptr, nullptr, nullptr, &kRowPT1, 1};

}  // namespace cpucaves

extern "C" void VstLevel(uint8_t* mgr, uint32_t level, const float (*corner)[4], float* box, float size) {
    vsmtiles::Level(mgr, level, corner, box, size, cpucaves::vstPlane);
}
