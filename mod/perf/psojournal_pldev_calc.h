// psojournal_pldev_calc.h - PL (boot pipeline library): which device the library lives on, and whether a cached library may be
// used on this adapter / driver. Pure, no D3D: tests/pldev_test.cpp.
//
// Report #296 (2.0.22, RTX 4060, DLSS / frame generation): "PL: boot creates passed over: 17286 PSO of another device than the
// library's (owner check) ... nothing stored". The game's ID3D12Device is a wrapper (sl.interposer.dll = NVIDIA Streamline);
// the library was created through the wrapper and remembered by the WRAPPER's pointer, while every PSO the game created through
// that wrapper reports (ID3D12DeviceChild::GetDevice) the device underneath it. The same happens with any proxy that forwards
// the PSO creates unchanged (ReShade, overlays, upscaler / frame-gen proxies of any vendor).
//
// The fix asks D3D12 itself, vendor-neutral and without any wrapper-specific interface:
//   probe : one trivial compute PSO created through the game's device (the same path the engine's creates take); its
//           GetDevice is the device that will own the engine's PSOs ("pso owner").
//   home  : the library is created through the game's device as before; when its own GetDevice ("library owner") is not
//           the pso owner and the pso owner sits on the same adapter LUID, it is created again directly on the pso owner.
//           The library owner must then equal the pso owner, or loads stay off.
//   store : every boot PSO is stored only when its GetDevice == the library owner (pointer identity; an equal LUID alone is
//           never enough - two different device objects never share a library).
//   load  : allowed only when the library owner == the pso owner seen for the game's own creates, so a loaded PSO is the same
//           kind of object (same device) the engine's own create would have returned through the wrapper.
// When the probe cannot run (no d3dcompiler_47, a wrapper that refuses it) the library stays on the game's device: today's
// behaviour (owner check, skip + log), loads only when the library owner is the game's device itself.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace pj {
namespace pldev {

struct Dev {
    const void* ptr = nullptr;  // COM pointer as returned (identity of the object, no reference implied)
    uint64_t luid = 0;          // GetAdapterLuid (HighPart << 32 | LowPart); 0 = unknown
    bool Has() const { return ptr != nullptr; }
};

enum class Method {
    Same,       // the game's device owns its PSOs itself (no wrapper, or a wrapper that hands out its own PSOs)
    Unwrapped,  // the game's device is a wrapper; its PSOs (and the library) belong to the device underneath, same adapter
    Unverified, // the probe could not run: library on the game's device, today's owner check decides per PSO
    Mismatch,   // the probe's PSO belongs to a device on ANOTHER adapter: the library stays on the game's device, nothing mixed
};

inline const char* MethodName(Method m) {
    switch (m) {
        case Method::Same: return "same device";
        case Method::Unwrapped: return "PSO owner under a device wrapper (same adapter LUID)";
        case Method::Unverified: return "unverified (probe failed: game's device, owner check per PSO)";
        case Method::Mismatch: return "none (PSO owner on another adapter)";
    }
    return "?";
}

struct Home {
    Method method = Method::Unverified;
    bool onOwner = false;  // the library may be re-created on the probe's PSO owner when the game's device gives it elsewhere
};

// where to create the library: game = the device the engine creates PSOs through; owner = GetDevice of a PSO created through it
inline Home Choose(const Dev& game, const Dev& owner) {
    Home h;
    if (!owner.Has()) return h;  // Unverified, on the game's device
    if (owner.ptr == game.ptr) {
        h.method = Method::Same;
        return h;
    }
    if (!owner.luid || !game.luid || owner.luid != game.luid) {
        h.method = Method::Mismatch;  // a different adapter (or unknown): never treat it as the same device
        return h;
    }
    h.method = Method::Unwrapped;
    h.onOwner = true;
    return h;
}

// after the library exists: may boot creates be LOADED from it? lib = the library's GetDevice
inline bool LoadsOk(const Home& h, const Dev& game, const Dev& owner, const Dev& lib) {
    if (!lib.Has()) return false;
    switch (h.method) {
        case Method::Same:
        case Method::Unwrapped: return lib.ptr == owner.ptr;
        case Method::Unverified: return lib.ptr == game.ptr;  // today's case: library and creates on one device object
        case Method::Mismatch: return false;
    }
    return false;
}

// may this boot PSO be STORED? pso = its GetDevice, lib = the library's GetDevice. Pointer identity only.
inline bool StoreOk(const Dev& pso, const Dev& lib) { return pso.Has() && lib.Has() && pso.ptr == lib.ptr; }

// ---- cache validity: the library file belongs to one GPU + driver --------------------------------------------------------
struct Adapter {
    uint32_t vendor = 0, device = 0, subsys = 0, revision = 0;
    uint64_t umd = 0;  // user-mode driver version
};

inline const char* VendorName(uint32_t v) {
    switch (v) {
        case 0x10DE: return "NVIDIA";
        case 0x1002:
        case 0x1022: return "AMD";
        case 0x8086: return "Intel";
        case 0x1414: return "Microsoft (WARP)";
        default: return "other vendor";
    }
}

// nullptr = the file was written for this adapter + driver; else why it is rebuilt (D3D12 checks the blob again on top)
inline const char* FileVerdict(const Adapter& have, const Adapter& want) {
    if (have.vendor != want.vendor || have.device != want.device || have.subsys != want.subsys || have.revision != want.revision)
        return "other GPU";
    if (have.umd != want.umd) return "other driver version";
    return nullptr;
}

// D3D12's CreatePipelineLibrary refused the cached blob: always rebuilt as a new, empty library (never loaded from)
inline const char* RefusalName(uint32_t hr) {
    switch (hr) {
        case 0x887E0001u: return "D3D12_ERROR_ADAPTER_NOT_FOUND (other GPU)";
        case 0x887E0002u: return "D3D12_ERROR_DRIVER_VERSION_MISMATCH (other driver)";
        case 0x80070057u: return "E_INVALIDARG (blob not accepted)";
        case 0x887A0004u: return "DXGI_ERROR_UNSUPPORTED";
        case 0x8000FFFFu: return "E_UNEXPECTED";
        default: return "error";
    }
}

// "PL: device match via <method> - game <p> | PSO owner <p> | library <p>, LUID <hi>:<lo>"
inline int Line(char* out, size_t cap, const Home& h, const Dev& game, const Dev& owner, const Dev& lib, bool loads) {
    if (!out || !cap) return 0;
    const int k = snprintf(out, cap, "PL: device match via %s - game device %p | PSO owner %p | library owner %p, LUID %08X:%08X%s%s",
                           MethodName(h.method), game.ptr, owner.ptr, lib.ptr, (unsigned)(game.luid >> 32),
                           (unsigned)(game.luid & 0xFFFFFFFFu), owner.luid && owner.luid != game.luid ? " (PSO owner on another LUID)" : "",
                           loads ? "" : " - loads off");
    return k < 0 ? 0 : k;
}

}  // namespace pldev
}  // namespace pj
