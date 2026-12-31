// crashcapture.h - the crash facts the three crash writers share (rewrite M3 step 6, I-F6): one exception-name table,
// one access-fault decode, one stack walk and one module enumeration. crashreport renders them as the text report,
// crashupload as the JSON record, crashblame classifies them. Header-only so the offline test exes need no new source.
// Behaviour of each writer is unchanged: where they differed (name spelling, leaf-frame read guard), the caller says which.
#pragma once
#include <windows.h>
#include <psapi.h>
#include <cstdint>

namespace crashcap {

// One table, two spellings: the text report and the upload record name some codes differently (server keys on these).
struct ExcNameRow { DWORD code; const char* report; const char* upload; };
inline constexpr ExcNameRow kExcNames[] = {
    {0xC0000005, "ACCESS_VIOLATION", "ACCESS_VIOLATION"},
    {0xC00000FD, "STACK_OVERFLOW", "STACK_OVERFLOW"},
    {0xC0000374, "HEAP_CORRUPTION", "HEAP_CORRUPTION"},
    {0xC0000409, "STACK_BUFFER_OVERRUN/FAIL_FAST", "STACK_BUFFER_OVERRUN"},
    {0xC000001D, "ILLEGAL_INSTRUCTION", "ILLEGAL_INSTRUCTION"},
    {0xC0000094, "INT_DIVIDE_BY_ZERO", "INT_DIVIDE_BY_ZERO"},
    {0xC0000096, "PRIVILEGED_INSTRUCTION", "PRIVILEGED_INSTRUCTION"},
    {0xC0000006, "IN_PAGE_ERROR", "IN_PAGE_ERROR"},
    {0xC000001E, "INVALID_LOCK_SEQUENCE", ""},
    {0xE06D7363, "C++_EXCEPTION", "CPP_EXCEPTION"},
    {0x80000003, "BREAKPOINT", "BREAKPOINT"},
    {0x40000015, "ABORT", "ABORT"},  // a module ended the process itself (crashreport.cpp SubmitCrash)
};
enum class NameStyle { Report, Upload };
inline const char* ExcName(DWORD c, NameStyle s) {
    for (const ExcNameRow& r : kExcNames)
        if (r.code == c) return s == NameStyle::Report ? r.report : r.upload;
    return "";
}

// Access violation / in-page error with the two standard parameters (kind, target address).
inline bool IsAccessFault(const EXCEPTION_RECORD* er) {
    return er && (er->ExceptionCode == 0xC0000005 || er->ExceptionCode == 0xC0000006) && er->NumberParameters >= 2;
}
inline const char* AccessKind(const EXCEPTION_RECORD* er) {  // "read" / "write" / "execute"; caller checked IsAccessFault
    return er->ExceptionInformation[0] == 0 ? "read" : er->ExceptionInformation[0] == 1 ? "write" : "execute";
}

inline bool ReadQ(uintptr_t a, uint64_t& v) {  // SEH-guarded qword read
    __try {
        v = *reinterpret_cast<const volatile uint64_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool UnwindGuarded(DWORD64 imgBase, RUNTIME_FUNCTION* rf, CONTEXT& c) {
    void* hd = nullptr;
    DWORD64 ef = 0;
    __try {
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imgBase, c.Rip, rf, &c, &hd, &ef, nullptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// How a writer reads the leaf frame's return address and unwinds:
//   CheckPtr crashupload: IsBadReadPtr before the read, unguarded unwind
//   Guarded  crashblame, crashreport (since #161490; before, a plain read lost the report on a bad rsp): SEH-guarded
//            read and unwind
enum class Guard { CheckPtr, Guarded };

// Unwinds from ctx with RtlVirtualUnwind (leaf frames: return address at rsp). onFrame(index, rip) runs for every frame
// before it is unwound, at most maxFrames times; the walk stops at rip 0 or below 0x10000.
template <class F>
void WalkStack(const CONTEXT& ctx, int maxFrames, Guard g, F&& onFrame) {
    CONTEXT c = ctx;
    for (int i = 0; i < maxFrames && c.Rip; ++i) {
        onFrame(i, c.Rip);
        DWORD64 imgBase = 0;
        RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry(c.Rip, &imgBase, nullptr);
        if (!rf) {
            if (!c.Rsp) break;
            if (g == Guard::Guarded) {
                uint64_t r = 0;
                if (!ReadQ((uintptr_t)c.Rsp, r)) break;
                c.Rip = r;
            } else {
                if (IsBadReadPtr((void*)c.Rsp, 8)) break;
                c.Rip = *(DWORD64*)c.Rsp;
            }
            c.Rsp += 8;
        } else if (g == Guard::Guarded) {
            if (!UnwindGuarded(imgBase, rf, c)) break;
        } else {
            void* hd = nullptr;
            DWORD64 ef = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imgBase, c.Rip, rf, &c, &hd, &ef, nullptr);
        }
        if (c.Rip < 0x10000) break;
    }
}

// The loaded-module list (first 512). fn(HMODULE) per module. Returns K32EnumProcessModules' result; *needed gets its
// byte count (more than 512 modules: needed > 512 * sizeof(HMODULE)).
constexpr DWORD kMaxModules = 512;
template <class F>
bool ForEachModule(F&& fn, DWORD* needed = nullptr) {
    HMODULE mods[kMaxModules];
    DWORD need = 0;
    const bool ok = K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need) != FALSE;
    if (needed) *needed = need;
    if (!ok) return false;
    DWORD n = need / sizeof(HMODULE);
    if (n > kMaxModules) n = kMaxModules;
    for (DWORD i = 0; i < n; ++i) fn(mods[i]);
    return true;
}

}  // namespace crashcap
