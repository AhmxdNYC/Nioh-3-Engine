// pldev_test.cpp - PL library device choice + cache validity (perf/psojournal_pldev_calc.h, report #296), no D3D.
// Models: no wrapper, a proxy wrapper (Streamline / ReShade / FSR / XeSS / overlay - all the same shape to D3D12) whose PSOs
// belong to the device underneath, a wrapper that also wraps the library, a wrapper that hands out its own PSOs, a PSO owner on
// another adapter (true mismatch), a failed probe, on NVIDIA / AMD / Intel adapter ids, and a GPU / driver change.
#include <cassert>
#include <cstdio>
#include <cstring>

#include "../../perf/psojournal_pldev_calc.h"

using namespace pj::pldev;

static int g_native, g_proxy, g_proxy2, g_other;  // stand-ins for COM objects (only their addresses matter)

static Dev D(const void* p, uint64_t luid) {
    Dev d;
    d.ptr = p;
    d.luid = luid;
    return d;
}

struct Gpu {
    const char* name;
    Adapter a;
    uint64_t luid;
};

static void Wrappers(const Gpu& g) {
    const Dev native = D(&g_native, g.luid), proxy = D(&g_proxy, g.luid), none{};
    char t[400];

    // 1) no wrapper: game device = PSO owner = library owner (today's working case, e.g. #294) - unchanged
    {
        const Home h = Choose(native, native);
        assert(h.method == Method::Same && !h.onOwner);
        assert(LoadsOk(h, native, native, native));
        assert(StoreOk(native, native));
        assert(Line(t, sizeof t, h, native, native, native, true) > 0 && strstr(t, "PL: device match via same device"));
        assert(!strstr(t, "loads off"));
    }
    // 2) #296: proxy device (sl.interposer), PSOs and a forwarded library belong to the native device
    {
        const Home h = Choose(proxy, native);
        assert(h.method == Method::Unwrapped && h.onOwner);
        assert(LoadsOk(h, proxy, native, native));  // library created through the proxy, owned by native: kept
        assert(StoreOk(native, native));            // PSO owner == library owner: stored (was "owner check" skip)
        assert(!StoreOk(native, proxy));            // the old comparison against the wrapper pointer: the bug
        assert(Line(t, sizeof t, h, proxy, native, native, true) > 0 && strstr(t, "via PSO owner under a device wrapper"));
    }
    // 3) a wrapper that also wraps the library: library owner = proxy -> not loadable until re-created on the PSO owner
    {
        const Home h = Choose(proxy, native);
        assert(!LoadsOk(h, proxy, native, proxy));
        assert(!StoreOk(native, proxy));
        assert(LoadsOk(h, proxy, native, native));  // after PlRehome created it on the native device
    }
    // 4) a wrapper that hands out its own PSOs (owner = the proxy): same device as the game's, library must be the proxy's too
    {
        const Home h = Choose(proxy, proxy);
        assert(h.method == Method::Same && !h.onOwner);
        assert(LoadsOk(h, proxy, proxy, proxy));
        assert(!LoadsOk(h, proxy, proxy, native));  // library forwarded to native but PSOs are the proxy's: never mixed
        assert(!StoreOk(proxy, native));
    }
    // 5) LUID equality alone is never identity: a second device object on the same adapter
    {
        const Dev second = D(&g_proxy2, g.luid);
        assert(!StoreOk(second, native));
        const Home h = Choose(proxy, native);
        assert(!LoadsOk(h, proxy, native, second));
    }
    // 6) true mismatch: the PSO owner sits on another adapter (another LUID) -> library stays, loads off, stores skipped
    {
        const Dev far = D(&g_other, g.luid + 0x100);
        const Home h = Choose(proxy, far);
        assert(h.method == Method::Mismatch && !h.onOwner);
        assert(!LoadsOk(h, proxy, far, proxy) && !LoadsOk(h, proxy, far, far));
        assert(!StoreOk(far, proxy));
        assert(Line(t, sizeof t, h, proxy, far, proxy, false) > 0 && strstr(t, "another LUID") && strstr(t, "loads off"));
        // unknown LUIDs are never assumed equal
        const Home u = Choose(D(&g_proxy, 0), D(&g_native, 0));
        assert(u.method == Method::Mismatch && !u.onOwner);
    }
    // 7) probe failed: today's behaviour - library on the game's device, loads only when it owns it, owner check per PSO
    {
        const Home h = Choose(native, none);
        assert(h.method == Method::Unverified && !h.onOwner);
        assert(LoadsOk(h, native, none, native));
        const Home w = Choose(proxy, none);
        assert(!LoadsOk(w, proxy, none, native));  // wrapper unresolved: no loads
        assert(StoreOk(native, native) && !StoreOk(none, native) && !StoreOk(native, none));
        assert(!LoadsOk(w, proxy, none, none));
    }
    printf("  %-7s %04X:%04X wrappers OK\n", g.name, g.a.vendor, g.a.device);
}

int main() {
    // adapter identities: NVIDIA RTX 4060 (#296), AMD 1002:7550 (the user's PC), Intel Arc A770
    const Gpu gpus[] = {
        {"NVIDIA", {0x10DE, 0x2882, 0x40C31462, 0xA1, (32ull << 48) | (0ull << 32) | (16ull << 16) | 2101}, 0x0000000000012345ull},
        {"AMD", {0x1002, 0x7550, 0x0E3F1DA2, 0xC3, (32ull << 48) | (0ull << 32) | (32029ull << 16) | 2010}, 0x0000000100009ABCull},
        {"Intel", {0x8086, 0x56A0, 0x10208086, 0x08, (32ull << 48) | (0ull << 32) | (101ull << 16) | 6130}, 0x000000000000ABCDull},
    };
    assert(!strcmp(VendorName(0x10DE), "NVIDIA") && !strcmp(VendorName(0x1002), "AMD") && !strcmp(VendorName(0x8086), "Intel"));
    for (const Gpu& g : gpus) {
        Wrappers(g);
        // cache validity: same GPU + driver = valid; a driver update or another GPU = rebuilt
        assert(!FileVerdict(g.a, g.a));
        Adapter drv = g.a;
        drv.umd += 1;
        assert(!strcmp(FileVerdict(g.a, drv), "other driver version"));
        Adapter rev = g.a;
        rev.revision ^= 1;
        assert(!strcmp(FileVerdict(g.a, rev), "other GPU"));
        Adapter sub = g.a;
        sub.subsys ^= 0x10;
        assert(!strcmp(FileVerdict(g.a, sub), "other GPU"));
    }
    // GPU swaps across vendors are always "other GPU", never loaded
    for (const Gpu& a : gpus)
        for (const Gpu& b : gpus)
            if (&a != &b) assert(!strcmp(FileVerdict(a.a, b.a), "other GPU"));
    // D3D12's own refusals of a cached blob are named (the library is rebuilt in every case)
    assert(strstr(RefusalName(0x887E0002u), "DRIVER_VERSION_MISMATCH"));
    assert(strstr(RefusalName(0x887E0001u), "ADAPTER_NOT_FOUND"));
    assert(strstr(RefusalName(0x80070057u), "E_INVALIDARG"));
    assert(!strcmp(RefusalName(0x12345678u), "error"));
    char small[16];
    Line(small, sizeof small, Choose(D(&g_proxy, 1), D(&g_native, 1)), D(&g_proxy, 1), D(&g_native, 1), D(&g_native, 1), true);
    assert(strlen(small) < sizeof small);
    printf("pldev_test: PASS\n");
    return 0;
}
