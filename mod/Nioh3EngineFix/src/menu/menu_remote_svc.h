// menu_remote_svc.h - the test-tool part of the "menustate" service (v4, shared/abi/menustate_abi.h): read or set a mod menu item by
// key, and scripted keyboard / pad input. One block on purpose: it moves with the menu. Included by tool_services.h.
// Players never have a test tool: every function here that changes something answers "refused" and touches nothing until somebody
// holds N3_MENUSTATE_WRITE in Core (svc_acquire). tests/menu_remote_svc_test.cpp.
#pragma once
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/menustate_abi.h"

namespace menuremote {

inline int (*volatile g_keys)(uint8_t* keys, int readOk) = nullptr;
inline int (*volatile g_virtual)(int dev, uint32_t idx) = nullptr;

inline bool Held() {
    const Nioh3CoreApi* c = CoreApi();
    return NIOH3_CORE_HAS_V4(c) && c->svc_refs && c->svc_refs(N3_MENUSTATE_WRITE) > 0;
}
inline bool IsHudIds(const char* key) { return key && !_stricmp(key, "HideHudIds"); }

inline int Get(const char* key, char* reply, uint32_t cap, uint32_t ms) {
    if (!key || !reply || !cap) return -1;
    return IsHudIds(key) ? menu::RemoteHudIds(nullptr, reply, cap, ms) : menu::Remote(key, 0, 0, reply, cap, ms);
}
inline int Set(const char* key, int value, const char* text, char* reply, uint32_t cap, uint32_t ms) {
    if (!key || !reply || !cap) return -1;
    if (!Held()) {
        snprintf(reply, cap, "refused: no test tool is loaded");
        return N3MS_REFUSED;
    }
    return IsHudIds(key) ? menu::RemoteHudIds(text ? text : "", reply, cap, ms) : menu::Remote(key, 1, value, reply, cap, ms);
}
inline int RepeatGate(void) { return menu::GameMenuRepeatGate(); }

// what the menu's own keyboard and pad hooks call; without a holder both behave as if nothing were set
inline bool Keys(uint8_t* keys, bool readOk) {
    const auto f = g_keys;
    return f && Held() ? f(keys, readOk ? 1 : 0) != 0 : readOk;
}
inline bool Virtual(int dev, unsigned idx) {
    const auto f = g_virtual;
    return f && Held() && f(dev, idx) != 0;
}
inline int VirtualInput(int (*keys)(uint8_t*, int), int (*isVirtual)(int, uint32_t)) {
    if (!Held()) return N3MS_REFUSED;
    g_keys = keys;
    g_virtual = isVirtual;
    menu::SetKeyFilter(keys ? &Keys : nullptr);
    menu::SetInputVirtual(isVirtual ? &Virtual : nullptr);
    return 1;
}

// The lease's own name in Core's service list: a table with nothing in it, so a test tool sees that the menu honours the lease.
inline const N3SvcHeader kLease = {(uint32_t)sizeof(N3SvcHeader), 1};
inline bool PublishLease(const Nioh3CoreApi* c) {
    return c->svc_publish(N3_MENUSTATE_WRITE, 1, &kLease, (uint32_t)sizeof kLease, "EngineFix") != 0;
}

}  // namespace menuremote
