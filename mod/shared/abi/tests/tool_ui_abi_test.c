// tool_ui_abi_test.c - overlay_abi.h / efstatus_abi.h / menustate_abi.h layout locks (x64) and the append rule. Also built as C++.
#include <stdio.h>
#include "../efstatus_abi.h"
#include "../overlay_abi.h"
#include "../menustate_abi.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
#ifdef __cplusplus
#define LAYOUT(c) static_assert(c, #c)
#else
#define LAYOUT(c) _Static_assert(c, #c)
#endif

int main(void) {
    N3OverlayApi ov = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    N3MenuStateApi ms = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    LAYOUT(offsetof(N3OverlayApi, layer_set) == 16 && offsetof(N3OverlayApi, toast) == 16 + 9 * 8 && offsetof(N3OverlayApi, notice_show) == 16 + 10 * 8 && offsetof(N3OverlayApi, notice_done) == 16 + 11 * 8 && offsetof(N3OverlayApi, tip_allowed) == 16 + 12 * 8 && offsetof(N3OverlayApi, ef_status) == 16 + 13 * 8 && offsetof(N3OverlayApi, panel_at) == 16 + 14 * 8 && sizeof(N3OverlayApi) == 16 + 15 * 8);
    LAYOUT(offsetof(N3EfStatus, mod_version) == 8 && offsetof(N3EfStatus, applied) == 24 && offsetof(N3EfStatus, game_note) == 40 && sizeof(N3EfStatus) == 48);
    LAYOUT(offsetof(N3MenuStateApi, game_menu_gate) == 16 && offsetof(N3MenuStateApi, take_action) == 16 + 5 * 8 && offsetof(N3MenuStateApi, last_right_stick) == 16 + 6 * 8 && offsetof(N3MenuStateApi, remote_get) == 16 + 7 * 8 && offsetof(N3MenuStateApi, swallow_message) == 16 + 11 * 8 && offsetof(N3MenuStateApi, mask_buttons_as) == 16 + 18 * 8 && offsetof(N3MenuStateApi, open_page) == 16 + 19 * 8 && offsetof(N3MenuStateApi, button_style) == 16 + 20 * 8 && sizeof(N3MenuStateApi) == 16 + 21 * 8);
    CHECK(N3_SVC_HAS(&ov, N3OverlayApi, toast) && N3_SVC_HAS(&ms, N3MenuStateApi, mask_buttons) && N3_SVC_HAS(&ms, N3MenuStateApi, take_action));
    ov.hdr.size = (uint32_t)offsetof(N3OverlayApi, toast);  // a provider built before toast
    CHECK(!N3_SVC_HAS(&ov, N3OverlayApi, toast) && N3_SVC_HAS(&ov, N3OverlayApi, card));
    ov.hdr.version = 3; ov.hdr.size = (uint32_t)offsetof(N3OverlayApi, ef_status);  // version 3: Engine Fix has nobody to hand its status to
    CHECK(N3_SVC_HAS(&ov, N3OverlayApi, tip_allowed) && !N3_SVC_HAS(&ov, N3OverlayApi, ef_status));
    ov.hdr.version = 2; ov.hdr.size = (uint32_t)offsetof(N3OverlayApi, tip_allowed);  // version 2: the notice box, no tip_allowed
    CHECK(N3_SVC_HAS(&ov, N3OverlayApi, notice_done) && !N3_SVC_HAS(&ov, N3OverlayApi, tip_allowed));
    ms.hdr.size = (uint32_t)offsetof(N3MenuStateApi, remote_get), ms.hdr.version = 3;  // a provider built before the test-tool part
    CHECK(N3_SVC_HAS(&ms, N3MenuStateApi, last_right_stick) && !N3_SVC_HAS(&ms, N3MenuStateApi, remote_get));
    printf(g_fail ? "tool_ui_abi_test: %d FAILED\n" : "tool_ui_abi_test: ok\n", g_fail);
    return g_fail != 0;
}
