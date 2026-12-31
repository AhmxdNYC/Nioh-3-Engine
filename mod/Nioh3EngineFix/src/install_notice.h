// install_notice.h - hands a notice to the overlay's notice box and is done once the box took it (GH #298 install check). Every wait
// has an end. find(bool* tooOld) = the overlay that can show notices or null (common/menu_link.h NoticeBox), sleep(ms).
// Tests: tests/menu_calls_test.cpp.
#pragma once
#include "../../n3engine/src/core_api.h"  // before n3svc.h, which then has N3SvcGet
#include "../../shared/abi/overlay_abi.h"

namespace installnotice {

enum class End { Queued, NoOverlay, Busy };
constexpr int kStepMs = 500, kFindSteps = 60, kWaitSteps = 2400;  // 30 s for an overlay that comes late, 20 min for a busy box

template <class Find, class SleepFn>
End Queue(Find&& find, SleepFn&& sleep, const char* const* lines, int n, float seconds) {
    bool tooOld = false;
    const N3OverlayApi* o = find(&tooOld);
    for (int i = 0; i < kFindSteps && !o && !tooOld; ++i) {
        sleep(kStepMs);
        o = find(&tooOld);
    }
    if (!o) return End::NoOverlay;
    for (int i = 0; i < kWaitSteps; ++i) {  // another notice (Resizable BAR) may hold the box
        if (o->notice_show(lines, n, seconds)) return End::Queued;
        sleep(kStepMs);
    }
    return End::Busy;
}

}  // namespace installnotice
