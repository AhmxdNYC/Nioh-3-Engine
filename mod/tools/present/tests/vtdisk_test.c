// vtdisk_test.c - GitHub #38, #100: DiskSlot (present_vtdisk.h) recovers the real functions of this PC's DXGI, also from slots that are
// hooked, and proves nothing about memory that is not a module's.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "../present_vtdisk.h"
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")

static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static HRESULT STDMETHODCALLTYPE Hook(IDXGISwapChain* sc, UINT s, UINT f) { (void)sc; (void)s; (void)f; return E_FAIL; }

int main(void) {
    IDXGIFactory2* fac = NULL;
    ID3D11Device* dev = NULL;
    IDXGISwapChain1* sc = NULL;
    DXGI_SWAP_CHAIN_DESC1 sd = {0};
    void** vt;
    void* own[2] = {(void*)Hook, 0};
    CHECK(SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory2, (void**)&fac)));
    CHECK(SUCCEEDED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &dev, NULL, NULL)));
    if (g_bad) return 1;
    vt = *(void***)fac;
    for (int i = 0; i < 14; ++i) CHECK(DiskSlot(&vt[i]) == vt[i]);
    sd.Width = sd.Height = 64;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    CHECK(SUCCEEDED(fac->lpVtbl->CreateSwapChainForComposition(fac, (IUnknown*)dev, &sd, NULL, &sc)) && sc);
    if (g_bad) return 1;
    vt = *(void***)sc;
    for (int k = 0; k < 3; ++k) {
        void** const slot = &vt[k == 0 ? 8 : k == 1 ? 22 : 38];  // Present, Present1, SetColorSpace1
        void* const real = *slot;
        DWORD old;
        CHECK(DiskSlot(slot) == real);
        VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old);
        *slot = (void*)Hook;
        CHECK(DiskSlot(slot) == real);  // hooked in memory: the file still knows
        *slot = real;
        VirtualProtect(slot, sizeof *slot, old, &old);
    }
    CHECK(DiskSlot(own) == NULL);  // the stack
    CHECK(DiskSlot((void**)GetModuleHandleW(NULL)) == NULL);  // the headers
    sc->lpVtbl->Release(sc);
    dev->lpVtbl->Release(dev);
    fac->lpVtbl->Release(fac);
    printf(g_bad ? "vtdisk_test: %d wrong\n" : "vtdisk_test: all as in memory\n", g_bad);
    return g_bad != 0;
}
