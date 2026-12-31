// pso_switch.h - service "psoswitch" (shared/abi/pso_abi.h): shader sets by name, on or off while the game runs. Included by pso.cpp.
#pragma once
#include "../../common/shader_set_name.h"
namespace psoswitch {
constexpr int kMax = 32;
struct Row { char name[N3_SHADER_SET_NAME_MAX + 1]; int32_t on; };
inline Row g_rows[kMax];
inline int g_n = 0;
inline SRWLOCK g_lock = SRWLOCK_INIT;
static_assert(N3_SHADER_SET_NAME_MAX == N3PSOSWITCH_NAME_MAX, "one length");

inline Row* Find(const char* name) {  // lock held
    for (int i = 0; i < g_n; ++i) if (!strcmp(g_rows[i].name, name)) return &g_rows[i];
    return nullptr;
}
inline int32_t Add(const char* raw, int32_t on, const char*) {
    char n[N3_SHADER_SET_NAME_MAX + 1];
    if (!N3ShaderSetName(raw, n)) return 0;
    AcquireSRWLockExclusive(&g_lock);
    const bool ok = !Find(n) && g_n < kMax;
    if (ok) { memcpy(g_rows[g_n].name, n, sizeof n); g_rows[g_n++].on = on != 0; }
    ReleaseSRWLockExclusive(&g_lock);
    return ok;
}
inline int32_t Set(const char* raw, int32_t on) {
    char n[N3_SHADER_SET_NAME_MAX + 1];
    if (!N3ShaderSetName(raw, n)) return 0;
    AcquireSRWLockExclusive(&g_lock);
    Row* const r = Find(n);
    if (r) r->on = on != 0;
    ReleaseSRWLockExclusive(&g_lock);
    return r != nullptr;
}
inline int32_t Get(const char* raw) {
    char n[N3_SHADER_SET_NAME_MAX + 1];
    if (!N3ShaderSetName(raw, n)) return -1;
    AcquireSRWLockShared(&g_lock);
    const Row* const r = Find(n);
    const int32_t on = r ? r->on : -1;
    ReleaseSRWLockShared(&g_lock);
    return on;
}
inline const N3PsoSwitchApi kApi = {N3_SVC_HDR(N3PsoSwitchApi, N3_PSOSWITCH_VERSION), Add, Set, Get};
}  // namespace psoswitch
