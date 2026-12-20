// tool_ui_abi_test.c - overlay_abi.h / menustate_abi.h layout locks (x64) and the append rule. Also built as C++.
#include <stdio.h>
#include "../overlay_abi.h"
#include "../menustate_abi.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main(void) {
    N3OverlayApi ov = {N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    N3MenuStateApi ms = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION), 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(offsetof(N3OverlayApi, layer_set) == 16 && offsetof(N3OverlayApi, toast) == 16 + 9 * 8 && sizeof(N3OverlayApi) == 16 + 10 * 8);
    CHECK(offsetof(N3MenuStateApi, game_menu_gate) == 16 && offsetof(N3MenuStateApi, take_action) == 16 + 5 * 8 && sizeof(N3MenuStateApi) == 16 + 6 * 8);
    CHECK(N3_SVC_HAS(&ov, N3OverlayApi, toast) && N3_SVC_HAS(&ms, N3MenuStateApi, mask_buttons) && N3_SVC_HAS(&ms, N3MenuStateApi, take_action));
    ov.hdr.size = (uint32_t)offsetof(N3OverlayApi, toast);  // a provider built before toast
    CHECK(!N3_SVC_HAS(&ov, N3OverlayApi, toast) && N3_SVC_HAS(&ov, N3OverlayApi, card));
    printf(g_fail ? "tool_ui_abi_test: %d FAILED\n" : "tool_ui_abi_test: ok\n", g_fail);
    return g_fail != 0;
}
