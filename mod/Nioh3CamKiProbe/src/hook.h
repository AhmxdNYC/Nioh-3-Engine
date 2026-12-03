// hook.h - every camera hook is the same shape: check the function's first bytes, copy them into a stub, and put
// `jmp [rip+0] <stub>` over them; the stub ends with those bytes and a jump back to the rest of the function.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Entry hook that calls `fn(rcx, &return-address slot)` with rcx/rdx/r8/r9 and xmm0-5 preserved, then runs the game function.
struct CallHook {
    const char* tag;          // log prefix: "ORBIT", "BLEND", ...
    const char* differWhere;  // appended to "<tag> bytes differ": "" or " at 243ed0"
    const uint8_t* head;      // the entry bytes the stub re-runs (whole instructions)
    size_t headLen;           // 14 or 15 (the patch is 14 bytes; the 15th is a nop)
    void (*fn)(uint8_t* rcx, uint64_t* retSlot);
    int (*verify)(uint64_t base);  // extra check after the head matched; 0 = skip the hook (may log). Optional.
    const char* installed;    // log line once the hook is on
    // state
    uint8_t* stub;
    int tried;
};

// Hooks the function at v2.02 RVA `rva` (through Grva). Each hook is tried once; a failure is logged and the game function
// stays untouched.
int InstallCallHook(CallHook& h, uint64_t base, uint32_t rva);

// Shared steps, also used by the diagnostic hooks with their own stubs (diag.cpp).
int HeadMatches(const char* tag, const char* differWhere, const uint8_t* site, const uint8_t* head, size_t headLen);
uint8_t* AllocStub(const char* tag, size_t size);
// stub + n: copy of the head, then jmp [rip+0] back to site + headLen. Returns the new n.
int EmitTail(uint8_t* stub, int n, const uint8_t* head, size_t headLen, uint64_t back);
// Points the site at the stub. 0 if the page protection could not be changed (logged).
int PatchJmp(const char* tag, uint8_t* site, size_t headLen, uint8_t* stub, size_t stubSize);
