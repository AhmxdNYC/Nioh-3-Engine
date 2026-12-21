// hook_equiv_test.cpp - InstallCallHook (src/hook.cpp) must write the same site patch and the same stub bytes as the four
// hand-written installers of CamKiProbe 1.0.31 (probe.cpp HookOrbit/HookBlend/HookFov/HookOut, rewrite M1). The reference
// below is that code's byte sequence, reduced to its emission. Built and run by build.bat; no game needed.
#include <stdio.h>
#include <string.h>

#include "../../camki/hook.h"
#include "../../camki/rt.h"

static void Touch(uint8_t*, uint64_t*) {}

// 1.0.31 emission for a head of headLen bytes (15: ORBIT/BLEND/OFFSET, 14: FOV)
static int Reference(uint8_t* stub, const uint8_t* head, size_t headLen, uint64_t fn, uint64_t back) {
    int n = 0;
    memset(stub, 0, 256);
    stub[n++] = 0x51;
    stub[n++] = 0x52;
    stub[n++] = 0x41; stub[n++] = 0x50;
    stub[n++] = 0x41; stub[n++] = 0x51;
    stub[n++] = 0x48; stub[n++] = 0x81; stub[n++] = 0xEC; stub[n++] = 0x88; stub[n++] = 0x00; stub[n++] = 0x00; stub[n++] = 0x00;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x44; stub[n++] = 0x24; stub[n++] = 0x20;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x4C; stub[n++] = 0x24; stub[n++] = 0x30;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x54; stub[n++] = 0x24; stub[n++] = 0x40;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x5C; stub[n++] = 0x24; stub[n++] = 0x50;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x64; stub[n++] = 0x24; stub[n++] = 0x60;
    stub[n++] = 0x0F; stub[n++] = 0x29; stub[n++] = 0x6C; stub[n++] = 0x24; stub[n++] = 0x70;
    stub[n++] = 0x48; stub[n++] = 0x8D; stub[n++] = 0x94; stub[n++] = 0x24; stub[n++] = 0xA8; stub[n++] = 0x00; stub[n++] = 0x00; stub[n++] = 0x00;
    stub[n++] = 0x48; stub[n++] = 0x8B; stub[n++] = 0x8C; stub[n++] = 0x24; stub[n++] = 0xA0; stub[n++] = 0x00; stub[n++] = 0x00; stub[n++] = 0x00;
    stub[n++] = 0x48; stub[n++] = 0xB8;
    memcpy(stub + n, &fn, 8);
    n += 8;
    stub[n++] = 0xFF; stub[n++] = 0xD0;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x44; stub[n++] = 0x24; stub[n++] = 0x20;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x4C; stub[n++] = 0x24; stub[n++] = 0x30;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x54; stub[n++] = 0x24; stub[n++] = 0x40;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x5C; stub[n++] = 0x24; stub[n++] = 0x50;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x64; stub[n++] = 0x24; stub[n++] = 0x60;
    stub[n++] = 0x0F; stub[n++] = 0x28; stub[n++] = 0x6C; stub[n++] = 0x24; stub[n++] = 0x70;
    stub[n++] = 0x48; stub[n++] = 0x81; stub[n++] = 0xC4; stub[n++] = 0x88; stub[n++] = 0x00; stub[n++] = 0x00; stub[n++] = 0x00;
    stub[n++] = 0x41; stub[n++] = 0x59;
    stub[n++] = 0x41; stub[n++] = 0x58;
    stub[n++] = 0x5A;
    stub[n++] = 0x59;
    memcpy(stub + n, head, headLen);
    n += (int)headLen;
    stub[n++] = 0xFF; stub[n++] = 0x25;
    stub[n++] = 0; stub[n++] = 0; stub[n++] = 0; stub[n++] = 0;
    memcpy(stub + n, &back, 8);
    return n + 8;
}

static int Check(const char* name, const uint8_t* head, size_t headLen) {
    const uint32_t rva = 0x1000;
    uint8_t* fnBuf = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(fnBuf, 0xCC, 0x1000);
    memcpy(fnBuf, head, headLen);
    const uint8_t after = fnBuf[headLen];
    CallHook h = {name, "", head, headLen, Touch, nullptr, "installed", nullptr, 0};
    if (!InstallCallHook(h, (uint64_t)fnBuf - rva, rva) || !h.stub) { printf("%s: not installed\n", name); return 1; }
    uint8_t want[256];
    Reference(want, head, headLen, (uint64_t)&Touch, (uint64_t)fnBuf + headLen);
    if (memcmp(want, h.stub, 256) != 0) { printf("%s: stub differs\n", name); return 1; }
    uint8_t site[16] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t stubAddr = (uint64_t)h.stub;
    memcpy(site + 6, &stubAddr, 8);
    if (headLen == 15) site[14] = 0x90;
    if (memcmp(fnBuf, site, headLen) != 0 || fnBuf[headLen] != after) { printf("%s: site patch differs\n", name); return 1; }
    if (InstallCallHook(h, (uint64_t)fnBuf - rva, rva)) { printf("%s: installed twice\n", name); return 1; }
    uint8_t* other = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(other, 0xCC, 0x1000);
    CallHook bad = {name, "", head, headLen, Touch, nullptr, "installed", nullptr, 0};
    if (InstallCallHook(bad, (uint64_t)other - rva, rva) || other[0] != 0xCC) { printf("%s: hooked foreign bytes\n", name); return 1; }
    return 0;
}

int main(void) {
    static const uint8_t kOrbit[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18};
    static const uint8_t kFov[14] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0x20, 0xFF, 0xFF, 0xFF};
    if (Check("ORBIT", kOrbit, sizeof kOrbit) || Check("FOV", kFov, sizeof kFov)) return 1;
    printf("hook_equiv_test ok\n");
    return 0;
}
