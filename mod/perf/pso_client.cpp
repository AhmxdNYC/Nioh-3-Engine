// pso_client.cpp - see pso_client.h. EngineFix's registrations with the Pso tool (shared/abi/pso_abi.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstring>

#include "pso_client.h"
#include "pso_ptcl.h"
#include "../shared/fs_ctx_keys.h"
#include "psocfg.h"
#include "vrs_capture.h"
#include "../common/pso_key_calc.h"
#include "../shared/abi/pso_abi.h"
#include "../n3engine/src/core_api.h"

namespace psotool {
namespace {

lever::LogFn g_log = nullptr;
const N3PsoApi* g_api = nullptr;
void (*g_onDevice)(void*) = nullptr;

#define PLOG(...)                                  \
    do {                                           \
        if (g_log) {                               \
            char _b[600];                          \
            snprintf(_b, sizeof _b, __VA_ARGS__);  \
            g_log("PSO: %s", _b);                  \
        }                                          \
    } while (0)

// Core is loaded before EngineFix in layout 2 (the loader loads the modules); layout 1 has none (no tool either).
const Nioh3CoreApi* Core() {
    HMODULE h = GetModuleHandleW(L"Core.dll");
    auto get = h ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(h, "Nioh3Core_GetApi")) : nullptr;
    const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    return NIOH3_CORE_HAS_V4(t) && t->svc_get ? t : nullptr;
}

const N3PsoApi* Find(const Nioh3CoreApi* core) {
    if (!core) return nullptr;
    uint32_t size = 0;
    auto* t = static_cast<const N3PsoApi*>(core->svc_get(N3_PSO_SVC, N3_PSO_VERSION, &size));
    if (!t || size < sizeof(N3PsoApi) || !t->observe || !t->track || !t->tracking || !t->set_id || !t->describe_set ||
        !t->on_device || !t->create_raw || !t->bind_add || !t->bind_alt || !t->bind_route || !t->install_now || !t->state ||
        !t->status || !t->forwards_to)
        return nullptr;
    if (core->svc_acquire) core->svc_acquire(N3_PSO_SVC, "EngineFix");
    return t;
}

// ---- VRS per-PSO metadata -----------------------------------------------------------------------------------------------------
bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool SafeBlob(const void* p, SIZE_T len, psokey::BlobInfo* out) {
    __try {
        return psokey::ParseBlob(static_cast<const uint8_t*>(p), (size_t)len, *out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool VrsKey(const void* p, SIZE_T len, vrscap::ShaderKey* out) {
    psokey::BlobInfo bi{};
    if (!SafeBlob(p, len, &bi)) return false;
    out->a = bi.key.a; out->b = bi.key.b; out->fnv = bi.key.fnv; out->dxil = bi.dxil;
    return true;
}
const vrscap::PsoReader kVrsReader{&SafeCopy, &VrsKey};
void VrsObserve(void*, const N3PsoCall* c) {
    void* pso = c->pso;
    const bool gfx = c->kind == N3PSO_GFX;
    // only a graphics PSO created from the rewriter's desc is Unknown (a compute-only swap keeps VRS active)
    vrscap::OnPsoCreated(S_OK, &pso, gfx ? static_cast<const D3D12_GRAPHICS_PIPELINE_STATE_DESC*>(c->desc) : nullptr,
                         gfx && c->rewritten, kVrsReader);
}

void DeviceToPj(void*, void* device) {
    if (g_onDevice) g_onDevice(device);
}

}  // namespace

const N3PsoApi* Api() { return g_api; }

void Start(const StartInfo& info) {
    g_log = info.log;
    const wchar_t* ini = info.iniPath ? info.iniPath : L"";
    const psocfg::Cfg pc = psocfg::Read(ini);
    const bool track = pc.TrackForProfilers(), vrs = pc.VrsCapture();
    const bool ptcl = PtclWanted(ini);
    if (!track && !vrs && !info.pjWanted && !ptcl) {
        PLOG("nothing in EngineFix needs PSO creation (no GP2 / SkipFx / FGS3 / FrameCap tracking, VRS capture, PJ or particle twins)");
        return;
    }
    g_api = Find(Core());
    if (!g_api) {
        PLOG("the Pso tool is not loaded (no \"pso\" service v%d): %s%s%s%s stay off", N3_PSO_VERSION, track ? "PSO tracking, " : "",
             vrs ? "VRS per-PSO metadata, " : "", info.pjWanted ? "the PSO journal, " : "", ptcl ? "particle twins" : "");
        return;
    }
    if (track || vrs) g_api->track("EngineFix");  // VRS selective reads the set ids too
    if (vrs) {
        const int h = g_api->observe(40, &VrsObserve, nullptr, "EngineFix.vrs");
        PLOG("VRS selective PSO metadata %s; unsupported shaders/streams stay 1x1", h ? "enabled" : "REFUSED by the Pso tool");
    }
    if (info.pjWanted && info.onDevice) {
        g_onDevice = info.onDevice;
        if (!g_api->on_device(&DeviceToPj, nullptr, "EngineFix.pj")) PLOG("PJ device observer REFUSED by the Pso tool");
    }
    if (ptcl) PtclStart(g_api, g_log, ini);
    PLOG("registered with the Pso tool: tracking %s, VRS %s, PJ %s, particles %s", track || vrs ? "on" : "off", vrs ? "on" : "off",
         info.pjWanted ? "on" : "off", PtclArmed() ? "armed" : "off");
}

bool ShaderSwapOn() {
    const auto* core = Core();
    return core && core->ctx_get && core->ctx_get(N3CTX_FS_SWAP, 0) != 0;
}

int HotGet(const char* name) {
    char key[48];
    const auto* core = Core();
    if (!core || !core->ctx_get || !N3FsHotKey(name, key)) return N3CTX_FS_HOT_ABSENT;
    return static_cast<int>(core->ctx_get(key, N3CTX_FS_HOT_ABSENT));
}

bool HotSet(const char* name, int on, char* reply, size_t n) {
    char key[48];
    const auto* core = Core();
    if (!core || !core->ctx_set || !core->ctx_get || !N3FsHotKey(name, key) ||
        core->ctx_get(key, N3CTX_FS_HOT_ABSENT) == N3CTX_FS_HOT_ABSENT) {
        if (reply && n) snprintf(reply, n, "no hot set '%s'", name ? name : "");
        return false;
    }
    core->ctx_set(key, on != 0);
    if (reply && n) snprintf(reply, n, "Hot.%s = %d", name, on != 0);
    return true;
}

bool Tracking() { return g_api && g_api->tracking() != 0; }
uint32_t PsoSetId(const void* pso) { return g_api ? g_api->set_id(pso) : 0; }
int DescribeSet(uint32_t id, char* buf, size_t n) {
    if (!g_api) {
        if (buf && n) buf[0] = 0;
        return 0;
    }
    return g_api->describe_set(id, buf, n);
}

bool InstallNow() { return g_api && g_api->state() != N3PSO_STATE_OFF && g_api->install_now() != 0; }
int State() { return g_api ? g_api->state() : N3PSO_STATE_OFF; }
const char* StateName(int s) {
    switch (s) {
        case N3PSO_STATE_OFF: return "off";
        case N3PSO_STATE_WAITING: return "waiting for the device";
        case N3PSO_STATE_ACTIVE: return "on";
        case N3PSO_STATE_FAILED: return "failed (see log)";
    }
    return "?";
}
const char* StatusLine(char* buf, size_t n) {
    if (!buf || !n) return "";
    buf[0] = 0;
    if (!g_api) {
        snprintf(buf, n, "no Pso tool");
        return buf;
    }
    const char* r = g_api->status(buf, n);
    return r ? r : buf;
}
void* ForwardsTo(void* fn) { return g_api ? g_api->forwards_to(fn) : nullptr; }

}  // namespace psotool
