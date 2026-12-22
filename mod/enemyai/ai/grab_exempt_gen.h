// grab_exempt_gen.h - user decision 2026-12-07 20:39: these enemies never get a guard-triggered grab (they break guard / Ki with their normal moves; Imp and Mage must not grab).
#pragma once
#include <stdint.h>
enum { GX_N = 21 };
static const uint32_t kGx[GX_N] = {
    0x06E8311D,   // CE_ITSUMADE_00
    0x0BF3D143,   // CE_SPIDER_00
    0x30B3D498,   // CE_YASHA_00
    0x40A785AA,   // CE_SPIDER_00
    0x47343F39,   // CE_YOUKI_POWER_00
    0x4D7175D7,   // CE_GOKUSOTSU_00
    0x59CD0B01,   // CE_YOUKI_POWER_00
    0x5B91FA4C,   // CE_GOKUSOTSU_00
    0x5C44B484,   // CE_ITSUMADE_00
    0x6540BCE2,   // CP_HUMAN_ONO
    0x6A92FECF,   // CE_GOKUSOTSU_00
    0x749099F4,   // CE_SPIDER_00
    0x7B5B1D30,   // CE_MIKOSHI_00
    0x8D8157C2,   // CE_YOUKI_POWER_00
    0x9721535F,   // CP_HUMAN_ONO
    0x9F5AB84B,   // CE_HITOTUME_00
    0xA2975C9B,   // Onmyo Mage
    0xB932D28C,   // CE_MIKOSHI_00
    0xD90DF1E5,   // CE_NINGYO_00
    0xE561B91A,   // CE_ONI_00
    0xE7F6664C,   // CE_ONI_00
};
static int GxNoGrab(uint32_t file) { for (int i = 0; i < GX_N; ++i) if (kGx[i] == file) return 1; return 0; }
