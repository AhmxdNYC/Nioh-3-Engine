// BindHost must copy the caller's FpHost. EngineFix passes a stack local, then returns.
// The old code kept that pointer. The next VirtualProtect jumped through dead stack (TASK #196793).
#include <stdio.h>
#include <stdint.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../framepacing.cpp"

static int g_calls = 0;

static int TestProtect(void* addr, size_t size, unsigned long prot, unsigned long* oldp) {
    (void)addr;
    (void)size;
    (void)prot;
    g_calls++;
    if (oldp) *oldp = 0x40;
    return 1;
}

static void BindFromStack() {
    FpHost host{};
    volatile uint64_t seq = 1, sseq = 1;
    host.version = N3_FP_HOST_VERSION;
    host.protect = &TestProtect;
    host.pmWSeq = &seq;
    host.pmSSeq = &sseq;
    Nioh3FramePacing_GetApi()->BindHost(&host);
    // Poison the local. A kept pointer now points at execute address 1.
    host.protect = reinterpret_cast<int (*)(void*, size_t, unsigned long, unsigned long*)>(static_cast<uintptr_t>(1));
}

static int g_vrrReady = 0;
static void Publish(const char* key, int64_t value) {
    if (!strcmp(key, N3CTX_FP_VRR_READY)) g_vrrReady = (int)value;
}

int main() {
    Nioh3CoreApi core{};
    core.size = sizeof(core);
    core.version = 3;
    core.ctx_set = Publish;
    if (Nioh3Mod_Init(&core) != 7 || g_vrrReady) return 1;
    core.version = 4;
    if (Nioh3Mod_Init(&core) != 7 || g_vrrReady != 1) return 1;

    unsigned long old = 0;
    if (FpHostProtect(nullptr, 0, 0, &old)) {
        printf("FAIL protect ran before BindHost\n");
        return 1;
    }
    BindFromStack();
    volatile unsigned char junk[2048];
    for (int i = 0; i < 2048; i++) junk[i] = 0xA5;
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page) {
        printf("FAIL VirtualAlloc\n");
        return 1;
    }
    BOOL ok = FALSE;
    __try {
        ok = FpHostProtect(page, 4096, PAGE_READONLY, &old);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        printf("FAIL protect jumped through the caller's stack FpHost\n");
        return 1;
    }
    if (!ok || g_calls != 1 || old != 0x40) {
        printf("FAIL ok=%d calls=%d old=%lu\n", (int)ok, g_calls, old);
        return 1;
    }
    printf("PASS host copy survived stack reuse calls=%d\n", g_calls);
    return 0;
}
