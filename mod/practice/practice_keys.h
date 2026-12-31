// practice_keys.h - the [Practice] key name of each PS_* setting (Nioh3Training.ini). The ONE table: practice_stats_ini.h (Training;
// the Frame Meter keys are the meter's own now: frame_meter/fm_settings_calc.h) and practice_ini_sync.h (B4 per-key save, offline-tested) both use it. Needs practice_stats.h.
#ifndef N3_PRACTICE_KEYS_H
#define N3_PRACTICE_KEYS_H
// [Practice] ini key per setting (index = PS_*). Rewrite M7: was an if/ternary chain; same names (generated from it).
static const char* const kPstKey[PS_N] = {
    "PlayerInfiniteKi",  // PS_PLAYER_INF_KI
    "DamageDealtPct",  // PS_DMG_DEALT
    "DamageTakenPct",  // PS_DMG_TAKEN
    "BossKiDrainPerSec",  // PS_BOSS_KI_DRAIN
    "BossSpeedPct",  // PS_BOSS_SPEED
    "PlayerInfiniteNinjutsu",  // PS_PLAYER_INF_NIN
    "PlayerSpeedPct",  // PS_PLAYER_SPEED
    "FrameMeter",  // PS_FRAME_METER
    "KiDamageDealtPct",  // PS_KI_DEALT
    "OneHitKiBreak",  // PS_ONE_HIT_KI
    "PlayerFrameMeter",  // PS_PLAYER_METER
    "HoldKiBreak",  // PS_HOLD_KI_BREAK
    "TimeOfDayMin",  // PS_TIME_OF_DAY
    "Weather",  // PS_WEATHER
    "KiLog",  // PS_KI_LOG
    "HoldKiBreakV2",  // PS_HOLD_KI_V2
    "KiFloorDepth",  // PS_KI_FLOOR
    "NegKiMeter",  // PS_NEG_KI_METER
    "FrameMeterLegend",  // PS_FRAME_LEGEND
    "FrameMeterReadout",  // PS_FRAME_READOUT
    "FrameMeterKi",  // PS_FRAME_KI
    "KiWindow",  // PS_KI_WINDOW
    "FrameMeterIFrames",  // PS_FRAME_IFR
    "FrameMeterPlayerRow",  // PS_FRAME_PROW
    "FrameMeterKeyStartup",  // PS_KEY_STARTUP
    "FrameMeterKeyActive",  // PS_KEY_ACTIVE
    "FrameMeterKeyRecovery",  // PS_KEY_RECOVERY
    "FrameMeterKeyUnblockable",  // PS_KEY_UNBLOCK
    "FrameMeterKeyGrab",  // PS_KEY_GRAB
    "FrameMeterKeyOther",  // PS_KEY_OTHER
    "FrameMeterKeyTiming",  // PS_KEY_TIMING
    "FrameMeterKeyKi",  // PS_KEY_KI
    "FrameMeterKeyIFrames",  // PS_KEY_IFR
    "FrameMeterStyle",  // PS_FRAME_STYLE
    "FrameMeterRingSize",  // PS_FRAME_SIZE
    "PlayerInfiniteSoulCore",  // PS_PLAYER_INF_SOUL
    "",  // PS_FREE_36
    "",  // PS_FREE_37
    "FrameMeterScale",  // PS_FRAME_SCALE
    "FrameMeterX",  // PS_FRAME_X
    "FrameMeterY",  // PS_FRAME_Y
    "DarkRealm",  // PS_DARK_REALM (human #156969/#156988)
    "BossNumbers",  // PS_BOSS_NUMBERS (human 2026-12-03)
    "ArtsProficiencyAlwaysFull",  // PS_AP_FULL
    "ArtsProficiencyNeverEnds",  // PS_AP_HOLD
};
static const char* PstKey(int what) { return kPstKey[what]; }
// TimeOfDayMin / Weather belong to Nioh3Weather.ini (#204526): Training never reads, writes or reloads them from [Practice]. The two free numbers have no key.
static inline int PstSkyKey(int what) { return what == PS_TIME_OF_DAY || what == PS_WEATHER || what == PS_FREE_36 || what == PS_FREE_37; }
#endif
