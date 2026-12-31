// pst_ids.h - the Practice stat ids (PS_*): the "what" argument of Nioh3Training_PracticeStatGet / Nioh3Training_PracticeStatSet and the
// assist.ps.%d ctx keys (assist_ctx.h). C and C++, ids only, no code. Training's practice/practice_stats.h includes it (rows, defaults,
// rules); other mods (Boss Rematch's Dark Realm rows, ...) include only this file, never Training's or Practice's sources (rule 12).
// Append-only ABI: never renumber.
#pragma once
enum { PS_PLAYER_INF_KI = 0, PS_DMG_DEALT = 1, PS_DMG_TAKEN = 2, PS_BOSS_KI_DRAIN = 3, PS_BOSS_SPEED = 4, PS_PLAYER_INF_NIN = 5, PS_PLAYER_SPEED = 6, PS_FRAME_METER = 7, PS_KI_DEALT = 8, PS_ONE_HIT_KI = 9, PS_PLAYER_METER = 10, PS_HOLD_KI_BREAK = 11, PS_TIME_OF_DAY = 12, PS_WEATHER = 13, PS_KI_LOG = 14, PS_HOLD_KI_V2 = 15, PS_KI_FLOOR = 16, PS_NEG_KI_METER = 17, PS_FRAME_LEGEND = 18, PS_FRAME_READOUT = 19, PS_FRAME_KI = 20, PS_KI_WINDOW = 21, PS_FRAME_IFR = 22,
       // human #38180 frame-meter visibility: PLAYER row + one key (legend) entry group each, all default ON
       PS_FRAME_PROW = 23, PS_KEY_STARTUP = 24, PS_KEY_ACTIVE = 25, PS_KEY_RECOVERY = 26, PS_KEY_UNBLOCK = 27, PS_KEY_GRAB = 28, PS_KEY_OTHER = 29, PS_KEY_TIMING = 30, PS_KEY_KI = 31, PS_KEY_IFR = 32,
       PS_FRAME_STYLE = 33, PS_FRAME_SIZE = 34, PS_PLAYER_INF_SOUL = 35, PS_FREE_36 = 36, PS_FREE_37 = 37,  // 36 / 37: no setting any more, the numbers stay taken
       // human #156704: whole frame meter size (%, Row and Ring) and position (-1 = automatic; X = centre in % of the window width, Y = top in %)
       PS_FRAME_SCALE = 38, PS_FRAME_X = 39, PS_FRAME_Y = 40,
       PS_DARK_REALM = 41,  // human #156969/#156988: boss fight held in the Dark Realm (darkrealm_game.h)
       PS_BOSS_NUMBERS = 42,  // human 2026-12-03: boss HP / Ki numbers on screen (boss_numbers_game.h)
       PS_AP_FULL = 43,  // Arts Proficiency gauge always full, PS_AP_HOLD: Arts Proficiency never ends (common/arts_gauge.h; practice only, offline)
       PS_AP_HOLD = 44,
       PS_N = 45 }; // append-only ABI: 0 Row (default), 1 Ring
