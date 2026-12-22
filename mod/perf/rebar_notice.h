// rebar_notice.h - shows rebar.cpp's one-time notice through the overlay service and waits until the player has seen it. Every wait
// has an end. find(bool* tooOld) = the overlay that can show notices or null (common/menu_link.h NoticeBox), sleep(ms).
// Tests: tests/menu_link_test.cpp.
#pragma once
#include "../n3engine/src/core_api.h"  // before n3svc.h, which then has N3SvcGet
#include "../shared/abi/overlay_abi.h"

namespace rebar {

enum class NoticeEnd {
    Seen,       // on screen for its full time or dismissed: may be marked as shown
    NoOverlay,  // nobody can show it (missing, or an overlay without notices)
    Busy,       // another notice held the box for 20 min
    Unseen      // accepted, but not on screen within 20 min (idle title screen, menus, or the overlay stopped drawing)
};
constexpr int kFindS = 30, kWaitS = 1200;

template <class Find, class SleepFn>
NoticeEnd ShowNotice(Find&& find, SleepFn&& sleep, const char* const* lines, int n, float seconds) {
    bool tooOld = false;
    const N3OverlayApi* o = find(&tooOld);
    for (int i = 0; i < kFindS && !o && !tooOld; ++i) {
        sleep(1000);
        o = find(&tooOld);
    }
    if (!o) return NoticeEnd::NoOverlay;
    // GH #298: another notice (the install check) may hold the box: wait for it, then show this one
    bool shown = o->notice_show(lines, n, seconds) != 0;
    for (int i = 0; i < kWaitS && !shown; ++i) {
        sleep(1000);
        if (o->notice_done()) shown = o->notice_show(lines, n, seconds) != 0;
    }
    if (!shown) return NoticeEnd::Busy;
    for (int i = 0; i < kWaitS && !o->notice_done(); ++i) sleep(1000);
    return o->notice_done() ? NoticeEnd::Seen : NoticeEnd::Unseen;
}

}  // namespace rebar
