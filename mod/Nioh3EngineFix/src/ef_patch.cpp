// ef_patch.cpp - see ef_patch.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ef_patch.h"
#include "ef_features.h"  // the caves of the fixes
#include "ef_runtime.h"
#include "../../perf/extraperf.h"  // its caves and samelook's are targets too
#include "../../perf/meshletwait.h"
#include "../../perf/samelook.h"
#include "../../shared/codepatch.h"  // FreezeGuard, PageUnlock
#include "../../shared/ef/padslots.h"  // hookPadRead
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"

// ---- symbols shared with caves.asm -----------------------------------------------------------------------------
extern "C" {
// FGU1 site (0x3774CC7): same rcx = game queue, rdx = CompositionFence, r8 = framesSent as the stock Wait call
static long caveFgUiWait(void* queue, void* fence, uint64_t framesSent) { return fgopts::UiWait(queue, fence, framesSent); }
void caveFgp();
}

using efrt::Log;
using patcher::Item;

namespace efpatch {
namespace {

// ---- near page layout (within +-2 GB of Nioh3.exe) ------------------------------------------------------------
using ef::NearData;
constexpr size_t kTrampOff = 0x40;
constexpr size_t kTrampSize = 16;
constexpr size_t kNearSize = 0x1000;

uint8_t* g_base = nullptr;
size_t g_imageSize = 0;
uint8_t* g_near = nullptr;
bool g_knownBuild = false;  // #330: DepsOk checks fixed RVAs on the known build, patterns elsewhere

using loaderwaits::g_lcCapWanted;
using kidswaits::g_rdInstallUncertain;
using kidswaits::g_mwInstallUncertain;
using kidswaits::g_awInstallUncertain;
using kidswaits::g_axInstallUncertain;
using kidswaits::g_pdInstallUncertain;

// ---- patch-site primitives: patcher.{h,cpp} (rewrite M3 step 2) ------------------------------------------------
using patcher::Range;
using patcher::Pattern;
using patcher::ParsePattern;
using patcher::FindPattern;
using patcher::Rel32;

void* TargetFn(gen::Target t) {
    static void* const kFns[gen::kTargetCount] = {
        nullptr,
#define GEN_TARGET_FN(n) (void*)&n,
        GEN_FOR_EACH_TARGET(GEN_TARGET_FN)
#undef GEN_TARGET_FN
    };
    return (size_t)t < (size_t)gen::kTargetCount ? kFns[(size_t)t] : nullptr;
}

constexpr int kLastTarget = gen::kTargetCount - 1;  // trampolines are written for every generated Target (1.7.2 SPR hung when this list stopped early)
static_assert(0x40 + kTrampSize * (kLastTarget + 1) <= kNearSize, "trampolines must fit the near page");

uint8_t* Trampoline(gen::Target t) { return g_near + kTrampOff + kTrampSize * (size_t)t; }

void WriteTrampolines() {
    for (int t = 1; t <= kLastTarget; ++t) {
        uint8_t* p = Trampoline((gen::Target)t);
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp qword ptr [rip+0]
        memcpy(p, jmp, 6);
        uint64_t a = (uint64_t)(uintptr_t)TargetFn((gen::Target)t);
        memcpy(p + 6, &a, 8);
        p[14] = 0xCC;
        p[15] = 0xCC;
    }
    FlushInstructionCache(GetCurrentProcess(), g_near, kNearSize);
}

bool BuildRepl(Item& it) {
    const gen::Site& s = *it.s;
    std::vector<uint8_t>& r = it.repl;
    r.clear();
    if (s.kind == gen::Kind::Bytes) {
        r.assign(s.repl, s.repl + s.len);
        if (s.relEnd) {  // the new code names an address: the one the game's own instruction names on this version
            int32_t d, rel;
            if (s.fromAt < 2 || memcmp(it.addr + s.fromAt - 2, s.orig + s.fromAt - 2, 2) != 0) return false;
            memcpy(&d, it.addr + s.fromAt, 4);
            if (!Rel32(it.addr + s.relEnd, it.addr + s.fromEnd + d, &rel)) return false;
            memcpy(&r[s.relAt], &rel, 4);
        }
        // 1.7.30 LC = N: manager A `sbb r15,r15; and r15,imm8; add r15,imm8` -> and -(N-1), add N (boot flag 1 still gives 1,
        // 0 gives N); manager B `mov eax,imm32` -> N. patches.json holds N = 16; test_patterns proves the arithmetic 11..64.
        if (g_lcCapWanted != 16 && g_lcCapWanted >= 11 && g_lcCapWanted <= 64) {
            if (!strcmp(s.id, "LCa") && s.len == 12) {
                r[3] = (uint8_t)(int8_t)(1 - g_lcCapWanted);
                r[11] = (uint8_t)g_lcCapWanted;
            } else if (!strcmp(s.id, "LCb") && s.len == 5) {
                r[1] = (uint8_t)g_lcCapWanted;
            }
        }
        return true;
    }
    if (s.kind == gen::Kind::VPtr) {  // aligned data pointer -> the cave itself (no trampoline needed)
        const uint64_t p = (uint64_t)(uintptr_t)TargetFn(s.target);
        if (!p || s.len != 8) return false;
        for (int k = 0; k < 8; ++k) r.push_back((uint8_t)(p >> (8 * k)));
        return true;
    }
    if (s.kind == gen::Kind::Call || s.kind == gen::Kind::Jmp) {
        const bool jmp = s.kind == gen::Kind::Jmp;
        const int at = jmp ? 0 : s.callAt;
        for (int k = 0; k < at; ++k) r.push_back(0x90);
        int32_t rel;
        if (!Rel32(it.addr + at + 5, Trampoline(s.target), &rel)) return false;
        r.push_back(jmp ? 0xE9 : 0xE8);
        for (int k = 0; k < 4; ++k) r.push_back((uint8_t)(rel >> (8 * k)));
        static const uint8_t pad1[] = {0x90}, pad2[] = {0x66, 0x90}, pad3[] = {0x0F, 0x1F, 0x00},
                             pad5[] = {0x0F, 0x1F, 0x44, 0x00, 0x00};
        int pad = s.len - at - 5;
        const uint8_t* pp = nullptr;
        switch (pad) {
            case 0: break;
            case 1: pp = pad1; break;
            case 2: pp = pad2; break;
            case 3: pp = pad3; break;
            case 4: { static const uint8_t pad4[] = {0x0F,0x1F,0x40,0x00}; pp = pad4; break; }
            case 5: pp = pad5; break;
            default: return false;
        }
        if (pp) r.insert(r.end(), pp, pp + pad);
        return (int)r.size() == s.len;
    }
    if (s.kind == gen::Kind::RipLoad) {
        auto nd = reinterpret_cast<NearData*>(g_near);
        const void* slot = nullptr;
        switch (s.data) {
            case gen::Data::ticks120: slot = (const void*)&nd->ticks120; break;
            case gen::Data::ticks60: slot = (const void*)&nd->ticks60; break;
            case gen::Data::r1Timeout: slot = (const void*)&nd->r1Timeout; break;
            default: return false;
        }
        int32_t rel;
        if (!Rel32(it.addr + 6, slot, &rel)) return false;
        r.push_back(s.opcode[0]);
        r.push_back(s.opcode[1]);
        for (int k = 0; k < 4; ++k) r.push_back((uint8_t)(rel >> (8 * k)));
        return s.len == 6;
    }
    return false;
}

// ---- site writers ----------------------------------------------------------------------------------------------
// A group's sites are written by one of two writers (rewrite M3 D-F3; before, ApplyBatch compared the group name):
// - Frozen: toolhelp thread list, suspend every other thread, retry while any is stopped strictly inside a site (a
//   thread exactly at a site start, or at its end, is at an instruction boundary in both encodings), plain writes,
//   read-back after resume.
// - Census (MW, RD): kernel thread enumeration (NtGetNextThread) for both the retained handles and a bounded census
//   while frozen; any thread it cannot account for rejects the attempt; meshletwait::Publish writes, reads back and
//   rolls back before resume; an uncertain publication is never retried and is reported through *uncertain.
// No heap / CRT / loader use while threads are suspended. Both take the caller's FreezeGuard: no other module may be suspending threads.
enum class Writer { Frozen, Census };

using NextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);

struct MWInstallDiag {
    unsigned snapshot=0, open=0, owner=0, suspend=0, context=0, rip=0;
    unsigned census=0, censusApi=0, censusUnknown=0, censusBound=0, original=0, rollback=0;
    unsigned terminated=0; DWORD terminatedTid=0;
    DWORD tid=0, error=0; ULONG status=0; uintptr_t ip=0;
    const char* stage="none"; const char* site="none";
};

// One Frozen attempt: true when every item was written. *stop = a store faulted (never retry it). codepatch::FrozenTry resumes every
// thread in that case too.
bool FrozenAttempt(const codepatch::FreezeGuard& freeze, std::vector<Item*>& items, bool* stop) {
    auto clash = [&](uintptr_t rip) {
        for (const Item* it : items)
            if (rip > (uintptr_t)it->addr && rip < (uintptr_t)it->addr + it->s->len) return true;
        return false;
    };
    auto write = [&] {
        for (Item* it : items) {
            if (it->s->kind == gen::Kind::VPtr)  // vtable slot: one aligned 8-byte store
                InterlockedExchange64(reinterpret_cast<volatile LONG64*>(it->addr), *reinterpret_cast<const LONG64*>(it->repl.data()));
            else
                memcpy(it->addr, it->repl.data(), it->repl.size());
        }
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    };
    const int r = codepatch::FrozenTry(freeze, clash, write);
    if (r < 0) *stop = true;
    return r > 0;
}

// One Census attempt: true when meshletwait::Publish applied every site. *stop = the publication is uncertain
// (never retry it).
bool CensusAttempt(const codepatch::FreezeGuard&, std::vector<Item*>& items, std::vector<meshletwait::Site>& mwSites, NextThreadFn nextThread,
                   DWORD self, DWORD pid, MWInstallDiag& md, bool* uncertain, bool* stop) {
    std::vector<HANDLE> hs;
    std::vector<DWORD> tids;
    // Use the same kernel enumeration for the initial retained handles
    // and the frozen census. Toolhelp can omit a thread the kernel sees.
    // Retain returned handles directly rather than reopening a reusable TID.
    {
        HANDLE previous = nullptr;
        bool previousRetained = false, complete = false;
        const ULONGLONG snapshotStart = GetTickCount64();
        for (unsigned n = 0; n < 4096 && GetTickCount64() - snapshotStart < 100; ++n) {
            HANDLE current = nullptr;
            const LONG status = nextThread(GetCurrentProcess(), previous,
                SYNCHRONIZE | THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0, 0, &current);
            if (previous && !previousRetained) CloseHandle(previous);
            previous = current;
            previousRetained = false;
            if (static_cast<ULONG>(status) == 0x8000001Au) { complete = true; break; }
            if (status != 0 || !current) {
                ++md.open; md.stage="NativeSnapshotApi"; md.status=static_cast<ULONG>(status); break;
            }
            const DWORD tid = GetThreadId(current);
            const DWORD state = WaitForSingleObject(current, 0);
            if (state == WAIT_OBJECT_0) {++md.terminated;md.terminatedTid=tid;continue;}
            if (state != WAIT_TIMEOUT) {++md.open;md.stage="NativeSnapshotWait";md.tid=tid;md.error=GetLastError();break;}
            if (!tid || GetProcessIdOfThread(current) != pid) {
                ++md.owner; md.stage="NativeSnapshotOwner"; md.tid=tid; md.error=GetLastError(); break;
            }
            if (tid == self) continue; // cursor handle closed only after the next query
            hs.push_back(current);
            tids.push_back(tid);
            previousRetained = true;
        }
        if (previous && !previousRetained) CloseHandle(previous);
        if (!complete) {
            ++md.snapshot;
            for (HANDLE h : hs) CloseHandle(h);
            return false;
        }
    }
    std::vector<uint8_t> suspended(hs.size(), 0);
    bool written = false, publishing = false;
    // ---- frozen section: no allocation from here until resume ----
    auto frozen = [&] {
    for (size_t i = 0; i < hs.size(); ++i) {
        const DWORD state=WaitForSingleObject(hs[i],0);
        if(state==WAIT_OBJECT_0){suspended[i]=2;++md.terminated;md.terminatedTid=tids[i];continue;}
        if(state!=WAIT_TIMEOUT){++md.suspend;md.stage="PreSuspendWait";md.error=GetLastError();md.tid=tids[i];continue;}
        suspended[i] = (SuspendThread(hs[i]) != (DWORD)-1);
        if(!suspended[i]){
            const DWORD suspendError=GetLastError();
            if(WaitForSingleObject(hs[i],0)==WAIT_OBJECT_0){suspended[i]=2;++md.terminated;md.terminatedTid=tids[i];}
            else {++md.suspend;md.stage="SuspendThread";md.error=suspendError;md.tid=tids[i];}
        }
    }
    bool clash = std::find(suspended.begin(), suspended.end(), 0) != suspended.end();
    for (size_t i = 0; i < hs.size() && !clash; ++i) {
        if (suspended[i] != 1) continue;
        CONTEXT ctx{};
        ctx.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(hs[i], &ctx)) {clash = true;++md.context;md.stage="GetThreadContext";md.error=GetLastError();md.tid=tids[i];continue;}
        for (Item* it : items) {
            uintptr_t a = (uintptr_t)it->addr;
            if (ctx.Rip > a && ctx.Rip < a + it->s->len) {clash = true;++md.rip;md.stage="RipInsideSite";md.tid=tids[i];md.ip=ctx.Rip;md.site=it->s->id;break;}
        }
    }
    if (!clash) {
        ++md.census;
        // Kernel-only bounded census: detect threads born between the initial
        // native snapshot and suspension. No allocation/loader while frozen.
        HANDLE previous = nullptr;
        bool complete = false, censusRejected = false;
        const ULONGLONG censusStart = GetTickCount64();
        for (unsigned n = 0; n < 4096 && GetTickCount64() - censusStart < 100; ++n) {
            HANDLE current = nullptr;
            const LONG status = nextThread(GetCurrentProcess(), previous,
                SYNCHRONIZE | THREAD_QUERY_LIMITED_INFORMATION, 0, 0, &current);
            if (previous) CloseHandle(previous);
            previous = current;
            if (static_cast<ULONG>(status) == 0x8000001Au) { complete = true; break; } // NO_MORE_ENTRIES
            if (status != 0 || !current) {++md.censusApi;md.stage="CensusApi";md.status=static_cast<ULONG>(status);censusRejected=true;break;}
            const DWORD observedTid=GetThreadId(current);
            const DWORD state=WaitForSingleObject(current,0);
            if(state==WAIT_OBJECT_0){++md.terminated;md.terminatedTid=observedTid;continue;}
            if(state!=WAIT_TIMEOUT){++md.censusApi;md.stage="CensusWait";md.tid=observedTid;md.error=GetLastError();censusRejected=true;break;}
            if (!meshletwait::KnownThread(observedTid, self, tids.data(), tids.size())) {++md.censusUnknown;md.stage="CensusUnknownThread";md.tid=observedTid;md.error=observedTid?0:GetLastError();censusRejected=true;break;}
        }
        if (previous) CloseHandle(previous);
        if (!complete) {clash = true;if(!censusRejected){++md.censusBound;md.stage="CensusTimeOrCountBound";}}
    }
    if (!clash) {
        bool originalMismatch=false;
        for (size_t i = 0; i < mwSites.size(); ++i)
            if (memcmp(mwSites[i].address, mwSites[i].original, mwSites[i].size)) {originalMismatch=true;++md.original;md.stage="OriginalMismatch";md.site=items[i]->s->id;}
        publishing = true;
        const auto result = meshletwait::Publish(mwSites.data(), mwSites.size(), [&]() {
            return FlushInstructionCache(GetCurrentProcess(), nullptr, 0) != FALSE;
        });
        written = result == meshletwait::Publication::Applied;
        if(!written && !originalMismatch){++md.rollback;md.stage="PublicationRollback";}
        *uncertain = result == meshletwait::Publication::Uncertain;
        if (*uncertain) *stop = true; // never retry an uncertain write
    }
    };
    if (!codepatch::RunCaught(frozen)) {  // a fault in there must not leave the game stopped: the resume below runs either way
        written = false;
        *stop = true;
        *uncertain = publishing;
        md.stage = "Fault";
    }
    for (size_t i = 0; i < hs.size(); ++i)
        if (suspended[i] == 1) ResumeThread(hs[i]);
    // ---- end frozen section ----
    for (HANDLE h : hs) CloseHandle(h);
    return written;
}

// Writes a group's sites with the given writer. Census needs `uncertain` (the group's publication flag).
bool ApplyBatch(const char* name, std::vector<Item*>& items, Writer writer, bool* uncertain) {
    if (items.empty()) return true;
    for (Item* it : items)  // two groups can share a place (AWK / FWP): the second must not write over the first
        if (memcmp(it->addr, it->seen.data(), it->seen.size()) != 0) {
            Log("%s: %s at RVA %X no longer has the bytes it was found with (another option already changed this place) - group skipped, nothing written",
                name, it->s->id, (unsigned)(it->addr - g_base));
            return false;
        }
    const bool census = writer == Writer::Census;
    NextThreadFn nextThread = nullptr;
    if (census) {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        nextThread = nt ? reinterpret_cast<NextThreadFn>(GetProcAddress(nt, "NtGetNextThread")) : nullptr;
        if (!nextThread) { Log("%s: kernel thread census unavailable; stock retained", name); return false; }
    }
    for (Item* it : items)
        if (!BuildRepl(*it)) { Log("%s: cannot encode %s (out of rel32 range?) - group skipped", name, it->s->id); return false; }

    std::vector<meshletwait::Site> mwSites;
    // The bytes the place was found with, not patches.json's: those hold the distances of one game version.
    if (census) for (Item* it : items) mwSites.push_back({it->addr, it->seen.data(), it->repl.data(), it->repl.size()});
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    MWInstallDiag md;
    bool written = false, unlocked = false, stop = false;
    int attempts = 0;
    DWORD err = 0;
    {
        // From before the pages are unlocked until they are locked again: another module's writer on the same page would restore it to
        // read-only in between, and two freezers at once can suspend each other for good. No log line in here: every other patcher
        // waits for this guard, and a disk that stalls would make them give up.
        const codepatch::FreezeGuard freeze;
        std::vector<DWORD> oldProt(items.size());
        const auto range = [&](size_t i) { return codepatch::CodeRange{items[i]->addr, items[i]->s->len}; };
        unlocked = freeze && codepatch::UnlockAll(freeze, range, items.size(), oldProt.data());
        if (!unlocked) err = GetLastError();
        for (; unlocked && attempts < 200 && !written && !stop; ++attempts) {
            written = census ? CensusAttempt(freeze, items, mwSites, nextThread, self, pid, md, uncertain, &stop)
                             : FrozenAttempt(freeze, items, &stop);
            if (!written && !stop) Sleep(1 + attempts % 4);
        }
        if (unlocked) codepatch::RelockAll(freeze, range, items.size(), oldProt.data());  // last first: two sites can share a page
    }
    if (!unlocked) {
        Log("%s: %s (%lu) - group skipped", name,
            err == ERROR_TIMEOUT ? "another mod kept the threads of the game stopped" : "VirtualProtect failed", err);
        return false;
    }
    if(census) Log("%s install diagnostics: snapshot=%u open=%u owner=%u suspend=%u context=%u rip=%u census=%u census_api=%u census_unknown=%u census_bound=%u original=%u rollback=%u last=%s tid=%lu error=%lu status=%08lX site=%s rip=%llX",
        name,md.snapshot,md.open,md.owner,md.suspend,md.context,md.rip,md.census,md.censusApi,md.censusUnknown,md.censusBound,md.original,md.rollback,md.stage,md.tid,md.error,md.status,md.site,static_cast<unsigned long long>(md.ip));
    if(census) Log("%s thread lifetime: positively signaled observations=%u last_terminated_tid=%lu (no exit-code-only exclusion)",name,md.terminated,md.terminatedTid);
    // the group's own publication flag (#161490, behaviour change 7: this read g_mwInstallUncertain for RD too)
    if (!written) {
        Log("%s: not installed after %d attempts; %s", name, attempts,
            census && *uncertain ? "UNRESOLVED rollback/cache flush - do not claim stock"
            : !census && stop    ? "a write FAULTED - do not claim stock"
                                 : "no writes retained");
        return false;
    }
    // Census readback and any rollback happened before resume, not after publication.
    if (!census) for (Item* it : items)
        if (memcmp(it->addr, it->repl.data(), it->repl.size()) != 0) { Log("%s: READ-BACK MISMATCH at %s", name, it->s->id); return false; }
    for (Item* it : items) {
        char hex[3 * 32] = {};
        for (size_t k = 0; k < it->repl.size() && k < 31; ++k) snprintf(hex + 3 * k, 4, "%02X ", it->repl[k]);
        Log("  %-4s RVA %-8X patched: %s", it->s->id, (unsigned)(it->addr - g_base), hex);
    }
    Log("%s: applied (%zu site(s), %d attempt(s))", name, items.size(), attempts);
    return true;
}

}  // namespace

void SetImage(uint8_t* base, size_t size, bool known) {
    g_base = base;
    g_imageSize = size;
    g_knownBuild = known;
}
bool Known() { return g_knownBuild; }
bool InModule(uintptr_t a) { return a >= (uintptr_t)g_base && a < (uintptr_t)g_base + g_imageSize; }
std::vector<Range> ExecRanges() { return patcher::ExecRanges(g_base); }

// ---- site resolution: patcher.{h,cpp} --------------------------------------------------------------------------
bool Resolve(const gen::Site& s, const std::vector<Range>& ranges, bool known, Item& it) {
    if (!patcher::Resolve(g_base, s, ranges, known, it, Log)) return false;
    it.seen.assign(it.addr, it.addr + s.len);
    return true;
}
bool DepsOk(const char* group) { return patcher::DepsOk(g_base, group, g_knownBuild, Log); }

int BootSiteFind(const gen::Site* s, uint8_t** at) {
    Pattern p;
    if (!s || !s->pattern || !ParsePattern(s->pattern, p)) return -1;
    uint8_t* f = nullptr;
    const int n = FindPattern(p, ExecRanges(), &f);
    if (n == 1) *at = f + s->offset;
    return n;
}

bool GameAddr(uint32_t rva, uint64_t& out, const char* group, const char* iniName) {
    if (!Grva(rva)) {
        Log("%s: game address %X not found on this game build - group skipped, stock retained", group, rva);
        char f[96];
        snprintf(f, sizeof f, "%s (game address %X)", group, rva);
        PSkip_Off("EngineFix", f, iniName ? iniName : group);
        return false;
    }
    out = (uint64_t)(uintptr_t)(g_base + Grva(rva));
    return true;
}

uint8_t* MakeNearPage() {
    g_near = patcher::AllocNearDownFirst((uintptr_t)g_base, (uintptr_t)g_base + g_imageSize, kNearSize);
    if (!g_near) { Log("could not allocate memory within 2 GB of Nioh3.exe - only in-place patches (W1/W2) will be applied"); }
    else {
        memset(g_near, 0, kNearSize);
        WriteTrampolines();
        Log("near page at %p", g_near);
    }
    return g_near;
}

// Writer per group. Step 3 moves this into the patches.json group manifest ("writer").
bool ApplyGroup(const char* name, std::vector<Item*>& items) {
    if (!strcmp(name, "RD")) return ApplyBatch(name, items, Writer::Census, &g_rdInstallUncertain);
    if (!strcmp(name, "MW")) return ApplyBatch(name, items, Writer::Census, &g_mwInstallUncertain);
    if (!strcmp(name, "AW")) return ApplyBatch(name, items, Writer::Census, &g_awInstallUncertain);
    if (!strcmp(name, "AX")) return ApplyBatch(name, items, Writer::Census, &g_axInstallUncertain);
    if (!strcmp(name, "PD")) return ApplyBatch(name, items, Writer::Census, &g_pdInstallUncertain);  // RIP strictly inside 252746..25274A (the spin's jne/ret) rejects the freeze
    return ApplyBatch(name, items, Writer::Frozen, nullptr);
}

}  // namespace efpatch
