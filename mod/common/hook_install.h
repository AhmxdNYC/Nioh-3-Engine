// hook_install.h (Nioh3Training, C) - the shared inline hook installers HookTr / HookPatch / HOOK_SET, included by mod_base.h right
// after B and Log (tests/hook_install_test.c includes it with its own B / Log).
// 12-byte movabs rax / jmp rax at entry (rax is scratch at entry), trampoline = copied bytes + jmp back.
// Crash 2026-11-06 (#78416, reports 21:26:50 and 22:05:50): o_x = Hook(...) stored the trampoline only after the live patch, so a game
// thread entering the detour in that gap jumped to 0 (seen on FindWrapper 135B78). Build and publish the trampoline first: HOOK_SET.
// TASK #194914 (unknown game build): Grva() is 0 for an rvas.json entry not found on this build, and B + 0 is the PE header. A hook at an
// rva below the first section page (0x1000; Grva(x) + small offset included) is refused: HookTr returns 0 and logs + writes the
// "game address +<rva>" Report line once, HookPatch writes nothing, HOOK_SET leaves the slot 0 and patches nothing. One rule for every site.
#pragma once
#include "../shared/freeze_guard.h"  // N3PageOpen / N3PageClose: every patch in the C mods
#define HOOK_MIN_RVA 0x1000u

// what = the rva argument as written (e.g. "Grva(0x2B4A45)"): its first hex number is the v2.02 rva = the GrVerify Report line (deduplicated)
static int HookRvaOk(uintptr_t rva, const char* what) {
    if (rva >= HOOK_MIN_RVA) return 1;
    const char* x = what ? strstr(what, "0x") : 0;
    const unsigned v202 = x ? (unsigned)strtoul(x, 0, 16) : 0;
    Log("hook refused: game address %s not found on this build (rva %llX), hook not installed", what ? what : "?", (unsigned long long)rva);
    PSkip_NoteAddr("Training", v202, NULL);
    return 0;
}
static uint8_t* HookTrAt(uintptr_t rva, int ncopy, const char* what) {
    if (!HookRvaOk(rva, what)) return 0;
    uint8_t* site = (uint8_t*)(B + rva);
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { Log("hook %s: no trampoline page, hook not installed", what ? what : "?"); return 0; }
    memcpy(tr, site, ncopy);
    uint8_t* j = tr + ncopy;
    j[0] = 0xFF; j[1] = 0x25; *(uint32_t*)(j + 2) = 0; *(uint64_t*)(j + 6) = (uint64_t)(site + ncopy);  // jmp [rip+0]
    return tr;
}
// 1 = patched; 0 = refused (rva not on this build, or the page could not be had), nothing written
static __attribute__((noinline)) int HookPatchAt(uintptr_t rva, int ncopy, void* detour) {
    if (rva < HOOK_MIN_RVA) return 0;  // HookTr already logged it
    uint8_t* site = (uint8_t*)(B + rva);
    uint8_t p[32]; memset(p, 0x90, sizeof p);
    p[0] = 0x48; p[1] = 0xB8; *(uint64_t*)(p + 2) = (uint64_t)detour; p[10] = 0xFF; p[11] = 0xE0;
    N3Page pg;
    if (!N3PageOpen(&pg, site, ncopy, PAGE_EXECUTE_READWRITE)) { Log("hook at rva %llX: page not writable (%lu), hook not installed", (unsigned long long)rva, GetLastError()); return 0; }
    memcpy(site, p, ncopy);
    N3PageClose(&pg);
    FlushInstructionCache(GetCurrentProcess(), site, ncopy);
    return 1;
}
#define HookTr(rva, ncopy) HookTrAt((rva), (ncopy), #rva)
#define HookPatch(rva, ncopy, detour) HookPatchAt((rva), (ncopy), (detour))
// slot = 0 when refused (callers that need the hook test the slot); the site is patched only after the trampoline is published
#define HOOK_SET(slot, rva, ncopy, detour) do { (slot) = (__typeof__(slot))HookTrAt((rva), (ncopy), #rva); __sync_synchronize(); if ((slot) && !HookPatchAt((rva), (ncopy), (void*)(detour))) (slot) = 0; } while (0)
