// objopt.cpp - see ../shared/ef/objopt.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstring>

#include "../shared/ef/objopt.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"

extern "C" {
extern uint64_t objn_ret, objn_skip;
extern uint64_t sfa_exit, sfb_exit, opf1_ret, opf2a_ret, opf2b_ret, opf3_ret, opf4a_ret, opf4b_ret;
extern uint32_t bpo_enable, bpo_mask;
extern uint64_t bpo_imask, bpo_tbl, bpo_resQS, bpo_resQH, bpo_resQB, bpo_resL1, bpo_resL2, bpo_vStock;
}

namespace objopt {

Settings set;

namespace {

bool onLK = false, onMA = false, onBPO = false;  // installed this session

// ---- SFA
void LoadSFA(const ef::LoadCtx& c) {
    set.sfa = c.num(L"Patches", L"SFA", set.sfa);
}
void InstallSFA(const ef::InstallCtx& cx) {
    if (set.sfa) {
        const bool ok = cx.group("SFA", true, [&] {
            uint8_t* a = cx.item("SFA1")->addr;
            sfa_exit = (uint64_t)(uintptr_t)(a + 0x76);  // 42956
            return true;
        });
        cx.log("SFA: %s (ObjCountValidSlots 428E0 register-built 8B slot record)", ok ? "ON" : "NOT installed");
    }
}

// ---- SFB
void LoadSFB(const ef::LoadCtx& c) {
    set.sfb = c.num(L"Patches", L"SFB", set.sfb);
}
void InstallSFB(const ef::InstallCtx& cx) {
    if (set.sfb) {
        const bool ok = cx.group("SFB", true, [&] {
            uint8_t* a = cx.item("SFB1")->addr;
            sfb_exit = (uint64_t)(uintptr_t)(a + 0x25A);  // CE4F8
            return true;
        });
        cx.log("SFB: %s (ObjUpdateEntryList CE29E Full-SSE inlined CE5F0 + transpose + origin-delta + prefetch)", ok ? "ON" : "NOT installed");
    }
}

// ---- LRL
void LoadLRL(const ef::LoadCtx& c) {
    set.lrl = c.num(L"Patches", L"LRL", set.lrl);
}
void InstallLRL(const ef::InstallCtx& cx) {
    if (set.lrl) {
        const bool ok = cx.group("LRL", true, [&] { return true; });
        cx.log("LRL: %s (ObjHandleResolve 1A1928 + ObjUpdatePerObject 1A83D1 read-only lock cmpxchg -> plain mov)", ok ? "ON" : "NOT installed");
    }
}

// ---- OBJN
void LoadOBJN(const ef::LoadCtx& c) {
    set.objn = c.num(L"Patches", L"OBJN", set.objn);
}
void InstallOBJN(const ef::InstallCtx& cx) {
    if (set.objn) {
        // Skip target = the game's own continue, read from the failed-item-check je at site-0x208 (13172C: 84 C0 0F 84 rel32).
        const bool ok = cx.group("OBJN", true, [&] {
            const uint8_t* site = cx.item("OBJN1")->addr;
            const uint8_t* je = site - 0x208;
            if (je[-2] != 0x84 || je[-1] != 0xC0 || je[0] != 0x0F || je[1] != 0x84) return false;
            int32_t rel; memcpy(&rel, je + 2, 4);
            objn_skip = (uint64_t)(uintptr_t)(je + 6 + rel);   // 1346A3
            objn_ret  = (uint64_t)(uintptr_t)(site + 9);       // 13193D
            return true;
        });
        cx.log("OBJN: %s (per-object loop: a null or non-canonical table entry at 131934 skips that item instead of faulting at 131957)", ok ? "ON" : "NOT installed");
    }
}

// ---- OPF
void LoadOPF(const ef::LoadCtx& c) {
    set.opf = c.num(L"Patches", L"OPF", set.opf);
}
void InstallOPF(const ef::InstallCtx& cx) {
    if (set.opf) {
        const bool ok = cx.group("OPF", true, [&] {
            opf1_ret  = (uint64_t)(uintptr_t)(cx.item("OPF1")->addr  + 9);   // 2046C8
            opf2a_ret = (uint64_t)(uintptr_t)(cx.item("OPF2a")->addr + 7);   // 204102
            opf2b_ret = (uint64_t)(uintptr_t)(cx.item("OPF2b")->addr + 6);   // 1A7B9C
            opf3_ret  = (uint64_t)(uintptr_t)(cx.item("OPF3")->addr  + 7);   // 1ABBA7
            opf4a_ret = (uint64_t)(uintptr_t)(cx.item("OPF4a")->addr + 9);   // 13233E6
            opf4b_ret = (uint64_t)(uintptr_t)(cx.item("OPF4b")->addr + 6);   // 1A75D4
            return true;
        });
        cx.log("OPF: %s (6 KIDS object-loop software prefetch caves: 204584/2040A0/1A7B38/1A7BF0->3AF00/13233B0/1A7408)", ok ? "ON" : "NOT installed");
    }
}

// ---- LK
void LoadLK(const ef::LoadCtx& c) {
    set.lk = c.num(L"Patches", L"LK", set.lk);
}
void InstallLK(const ef::InstallCtx& cx) {
    // LK: 18 locked "atomic loads" -> plain loads (code bytes, next launch)
    onLK = cx.on("LK", nullptr);
}

// ---- MA
void LoadMA(const ef::LoadCtx& c) {
    set.ma = c.num(L"Patches", L"MA", set.ma);
}
void InstallMA(const ef::InstallCtx& cx) {
    // MA (1.7.39): the same idiom on the main thread ([App]Game): meshlet bookkeeping 4AA34 / 4B104 / 419A8 and the per-draw
    // residency read in DrawEmit 1E835B. 25 in-place byte sites, all-or-nothing, code bytes (next launch), no menu row.
    onMA = cx.on("MA", nullptr);
    if (onMA)
        cx.log("MA: 25 main-thread locked atomic loads -> plain loads (4AA34 x5, 4B104 x3, 419A8 x16, 1E835B x1)");
}

// ---- BPO
void LoadBPO(const ef::LoadCtx& c) {
    set.bpo = c.num(L"Patches", L"BPO", set.bpo);
    set.bpoMask = std::clamp(c.num(L"Tuning", L"BPO_Mask", set.bpoMask), 1, 7);
    set.bpoTableBits = std::clamp(c.num(L"Tuning", L"BPO_TableBits", set.bpoTableBits), 10, 18);
}
void InstallBPO(const ef::InstallCtx& cx) {
    // BPO (1.7.40): BoundsFromPartObbs 71C60 on the logic thread (notes\bounds-partobbs.md). Live switch; 2 = installed off.
    onBPO = cx.on("BPO", [&] {
        if (!IsProcessorFeaturePresent(37 /*PF_SSE4_1_INSTRUCTIONS_AVAILABLE*/)) { cx.log("BPO: needs SSE4.1"); return false; }
        // V: the six 71C60 call sites must call Vec4CopyW0 174610 (the cave falls back to it)
        const uintptr_t v = ef::Callee(cx.item("BPOV1")->addr);
        if (v != cx.item("BPOV1")->expect) {
            cx.log("BPO: 72310 does not call 174610");
            PSkip_Off("EngineFix", "BPO", "BPO");  // #163749
            return false;
        }
        bpo_vStock = v;
        // quaternion memo: 2^BPO_TableBits x 32-byte seqlock entries, zero = empty (default 16384 = 512 KB, never freed)
        const uint64_t entries = 1ull << set.bpoTableBits;
        void* tbl = VirtualAlloc(nullptr, (SIZE_T)(entries * 32), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!tbl) { cx.log("BPO: table allocation failed"); return false; }
        bpo_tbl = (uint64_t)(uintptr_t)tbl;
        bpo_imask = entries - 1;
        bpo_resQS = (uint64_t)(uintptr_t)(cx.item("BPOQA")->addr + 6);
        bpo_resQB = (uint64_t)(uintptr_t)(cx.item("BPOQB")->addr + 0x1C);
        bpo_resQH = bpo_resQB;
        bpo_resL1 = (uint64_t)(uintptr_t)(cx.item("BPOL1")->addr + 5);                // 71DB7
        bpo_resL2 = (uint64_t)(uintptr_t)(cx.item("BPOL2")->addr + 6);                // 1A7AE6
        bpo_mask = (uint32_t)set.bpoMask;
        bpo_enable = set.bpo == 1 ? 1u : 0u;
        return true;
    });
    if (onBPO)
        cx.log("BPO: BoundsFromPartObbs caves installed (quaternion memo %s with %llu entries, plain ready loads %s, Vec4CopyW0 copy %s), "
            "switch %s", (bpo_mask & 1) ? "yes" : "no", (unsigned long long)(bpo_imask + 1), (bpo_mask & 2) ? "yes" : "no",
            (bpo_mask & 4) ? "yes" : "no", bpo_enable ? "ON" : "off");
}

// ---- menu switches; LK and MA are code bytes only
const ef::SwitchRow kRowLK = {"LK", &set.lk, &onLK, nullptr};
const ef::SwitchRow kRowMA = {"MA", &set.ma, &onMA, nullptr};
const ef::SwitchRow kRowBPO = {"BPO", &set.bpo, &onBPO, reinterpret_cast<volatile uint32_t*>(&bpo_enable)};

}  // namespace

const ef::Feature kSFA = {"SFA", &LoadSFA, &InstallSFA};
const ef::Feature kSFB = {"SFB", &LoadSFB, &InstallSFB};
const ef::Feature kLRL = {"LRL", &LoadLRL, &InstallLRL};
const ef::Feature kOBJN = {"OBJN", &LoadOBJN, &InstallOBJN};
const ef::Feature kOPF = {"OPF", &LoadOPF, &InstallOPF};
const ef::Feature kLK = {"LK", &LoadLK, &InstallLK, nullptr, nullptr, nullptr, &kRowLK, 1};
const ef::Feature kMA = {"MA", &LoadMA, &InstallMA, nullptr, nullptr, nullptr, &kRowMA, 1};
const ef::Feature kBPO = {"BPO", &LoadBPO, &InstallBPO, nullptr, nullptr, nullptr, &kRowBPO, 1};

}  // namespace objopt
