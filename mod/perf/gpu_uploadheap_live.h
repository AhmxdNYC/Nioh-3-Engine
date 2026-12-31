// gpu_uploadheap_live.h - counts the bytes of a D3D12 heap or buffer for as long as it exists.
#pragma once
#include <windows.h>
#include <d3d12.h>
#include <new>

namespace gpu_uploadheap {

// D3D12 holds one reference to an object given with SetPrivateDataInterface and drops it when the heap or buffer is destroyed.
class LiveBytes final : public IUnknown {
public:
    LiveBytes(volatile LONG64* sum, LONG64 bytes) : sum_(sum), bytes_(bytes) { InterlockedAdd64(sum_, bytes_); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (riid != __uuidof(IUnknown)) return E_NOINTERFACE;
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG n = InterlockedDecrement(&refs_);
        if (!n) {
            InterlockedAdd64(sum_, -bytes_);
            delete this;
        }
        return (ULONG)n;
    }

private:
    ~LiveBytes() = default;
    volatile LONG64* const sum_;
    const LONG64 bytes_;
    volatile LONG refs_ = 1;
};

// Adds `bytes` to *sum now and takes them away again when `made` is destroyed. When that cannot be noticed they stay counted: the
// limit is then reached too early, never too late.
inline void CountWhileAlive(void* made, volatile LONG64* sum, LONG64 bytes) {
    static const GUID kKey = {0x6b7c1d52, 0x3e0a, 0x4c6f, {0x9a, 0x41, 0x5d, 0x0e, 0x77, 0x28, 0xc3, 0x19}};
    ID3D12Object* object = nullptr;
    LiveBytes* live = new (std::nothrow) LiveBytes(sum, bytes);
    if (!live) {
        InterlockedAdd64(sum, bytes);
        return;
    }
    const bool kept = made && SUCCEEDED(static_cast<IUnknown*>(made)->QueryInterface(__uuidof(ID3D12Object), reinterpret_cast<void**>(&object))) &&
                      SUCCEEDED(object->SetPrivateDataInterface(kKey, live));
    if (object) object->Release();
    if (kept) live->Release();  // D3D12's reference is the last one now
}

}  // namespace gpu_uploadheap
