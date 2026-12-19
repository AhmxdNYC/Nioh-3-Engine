#include "hook.h"

#include <string.h>

#include "../shared/gamerva.h"
#include "rt.h"
#include "../shared/pattern_skip.h"  // #163749

// push rcx/rdx/r8/r9; sub rsp,88h; movaps [rsp+20h..70h], xmm0..xmm5; lea rdx,[rsp+0A8h] (return slot); mov rcx,[rsp+0A0h];
// mov rax, imm64 (fn follows)
static const uint8_t kSaveCall[] = {
    0x51, 0x52, 0x41, 0x50, 0x41, 0x51,
    0x48, 0x81, 0xEC, 0x88, 0x00, 0x00, 0x00,
    0x0F, 0x29, 0x44, 0x24, 0x20,
    0x0F, 0x29, 0x4C, 0x24, 0x30,
    0x0F, 0x29, 0x54, 0x24, 0x40,
    0x0F, 0x29, 0x5C, 0x24, 0x50,
    0x0F, 0x29, 0x64, 0x24, 0x60,
    0x0F, 0x29, 0x6C, 0x24, 0x70,
    0x48, 0x8D, 0x94, 0x24, 0xA8, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x8C, 0x24, 0xA0, 0x00, 0x00, 0x00,
    0x48, 0xB8};
// call rax; movaps xmm0..xmm5 back; add rsp,88h; pop r9/r8/rdx/rcx
static const uint8_t kCallRestore[] = {
    0xFF, 0xD0,
    0x0F, 0x28, 0x44, 0x24, 0x20,
    0x0F, 0x28, 0x4C, 0x24, 0x30,
    0x0F, 0x28, 0x54, 0x24, 0x40,
    0x0F, 0x28, 0x5C, 0x24, 0x50,
    0x0F, 0x28, 0x64, 0x24, 0x60,
    0x0F, 0x28, 0x6C, 0x24, 0x70,
    0x48, 0x81, 0xC4, 0x88, 0x00, 0x00, 0x00,
    0x41, 0x59, 0x41, 0x58, 0x5A, 0x59};
enum { kCallStubSize = 256, kJmpAbsLen = 14 };
static_assert(sizeof kSaveCall + 8 + sizeof kCallRestore + 15 + kJmpAbsLen <= kCallStubSize, "call stub fits");

int HeadMatches(const char* tag, const char* differWhere, const uint8_t* site, const uint8_t* head, size_t headLen) {
    uint8_t have[16];
    memset(have, 0, sizeof have);
    if (Rd((uintptr_t)site, have, headLen) && memcmp(have, head, headLen) == 0) return 1;
    Log("%s bytes differ%s. first=%02X%02X%02X%02X hook skipped", tag, differWhere, have[0], have[1], have[2], have[3]);
    PSkip_Off("CamKiProbe", tag, nullptr);  // #163749: hook skipped, one Report line (every hook head check goes through here)
    return 0;
}

uint8_t* AllocStub(const char* tag, size_t size) {
    uint8_t* stub = (uint8_t*)VirtualAlloc(0, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) Log("%s stub alloc failed", tag);
    return stub;
}

int EmitTail(uint8_t* stub, int n, const uint8_t* head, size_t headLen, uint64_t back) {
    memcpy(stub + n, head, headLen);
    n += (int)headLen;
    stub[n++] = 0xFF;
    stub[n++] = 0x25;
    stub[n++] = 0; stub[n++] = 0; stub[n++] = 0; stub[n++] = 0;
    memcpy(stub + n, &back, 8);
    return n + 8;
}

int PatchJmp(const char* tag, uint8_t* site, size_t headLen, uint8_t* stub, size_t stubSize) {
    DWORD old = 0;
    const uint64_t stubAddr = (uint64_t)stub;
    if (!VirtualProtect(site, 16, PAGE_EXECUTE_READWRITE, &old)) {
        Log("%s protect failed %lu", tag, GetLastError());
        return 0;
    }
    site[0] = 0xFF;
    site[1] = 0x25;
    site[2] = site[3] = site[4] = site[5] = 0;
    memcpy(site + 6, &stubAddr, 8);
    for (size_t i = kJmpAbsLen; i < headLen; ++i) site[i] = 0x90;
    VirtualProtect(site, 16, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, headLen > kJmpAbsLen ? 16 : kJmpAbsLen);
    FlushInstructionCache(GetCurrentProcess(), stub, stubSize);
    return 1;
}

int InstallCallHook(CallHook& h, uint64_t base, uint32_t rva) {
    if (!base || h.stub || h.tried) return 0;
    h.tried = 1;
    if (!Grva(rva)) { Log("%s: game address not found on this build - not hooked", h.tag); return 0; }  // #anybuild: never base + 0
    uint8_t* site = (uint8_t*)(base + Grva(rva));
    if (!HeadMatches(h.tag, h.differWhere, site, h.head, h.headLen)) return 0;
    if (h.verify && !h.verify(base)) return 0;
    uint8_t* stub = AllocStub(h.tag, kCallStubSize);
    if (!stub) return 0;
    memset(stub, 0, kCallStubSize);
    int n = 0;
    const uint64_t fn = (uint64_t)h.fn;
    memcpy(stub + n, kSaveCall, sizeof kSaveCall);
    n += (int)sizeof kSaveCall;
    memcpy(stub + n, &fn, 8);
    n += 8;
    memcpy(stub + n, kCallRestore, sizeof kCallRestore);
    n += (int)sizeof kCallRestore;
    EmitTail(stub, n, h.head, h.headLen, (uint64_t)site + h.headLen);
    if (!PatchJmp(h.tag, site, h.headLen, stub, kCallStubSize)) return 0;
    h.stub = stub;
    Log("%s", h.installed);
    return 1;
}
