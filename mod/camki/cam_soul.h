// cam_soul.h - the camera's soul-core follow, read from Soul Cores' "soulcores" service (rule-4 combo). Soul Cores may load after us, be off
// or not be installed: then session 0, target 0, scale 1 = the camera works as before. Test: Nioh3CamKiProbe/tests/cam_soul_test.cpp.
#pragma once
#include "../common/combo_bind.h"
#include "../shared/abi/soulcores_abi.h"

struct SoulFollow {
    N3ComboSlot slot = {};
    const N3SoulCoresSvc* svc = nullptr;
    void Bind(const Nioh3CoreApi* core, ULONGLONG now) {
        svc = (const N3SoulCoresSvc*)N3ComboBind(&slot, core, "CamKi", "SoulCores", N3_SOULCORES_SVC, 1, now);
    }
    uint64_t Session() const { return svc && svc->camera_session ? svc->camera_session() : 0; }
    float Target() const { return svc && svc->camera_target ? svc->camera_target() : 0.f; }
    float Scale() const { return svc && svc->camera_scale ? svc->camera_scale() : 1.f; }
};
