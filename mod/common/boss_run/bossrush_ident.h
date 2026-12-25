// bossrush_ident.h - whose run of bosses it is. The code in this folder is compiled into two mods: Boss Rush, and Roguelike's "Boss run" (its own character and gear
// too, with a card after each boss). Each defines BR_ID ... BR_CARDS before it includes anything from here (mod/bossrush/bossrush_ident.h, mod/roguelike/rl_boss.h).
#pragma once
#ifndef BR_ID
#error "say first whose run it is: mod/bossrush/bossrush_ident.h, mod/roguelike/rl_boss.h; a test: mod/common/tests/boss_run_ident.h"
#endif
#define BR_WIDE2(s) L##s
#define BR_WIDE(s) BR_WIDE2(s)
#define BR_SEC BR_WIDE(BR_SEC_A)
#define BR_INI BR_WIDE(BR_INI_A)
#define BR_LISTS BR_WIDE(BR_LISTS_A)
#define BR_RECORDS BR_WIDE(BR_RECORDS_A)
