// SoulCores ABI (TASK #195806). C.
// The inline bodies stay in soul_core_api.h and are compiled into Nioh3SoulCores.dll.
// Callers hold SoulCoresApi pointers and call only those. bool is int here.
#ifndef N3_SC_ABI_H
#define N3_SC_ABI_H
#include <stdint.h>
#include <stddef.h>
#include <wchar.h>

#define SC_API_VERSION 5  // 5 (S25): the Boss Rematch menu fields are gone; Soul Cores draws its own tab
enum ScCall { SC_CALL_GAME = 0, SC_CALL_TRANSFORM = 1, SC_CALL_TRANSFORM_MOVE = 2, SC_CALL_FAST_SUMMON = 3, SC_CALL_N = 4 };

#define SC_MOVE_SENS_MIN 1
#define SC_MOVE_SENS_MAX 8
#define SC_MOVE_SENS_DEFAULT 5
#define SC_FAST_SPEED_MIN 10
#define SC_FAST_SPEED_MAX 30
#define SC_FAST_SPEED_DEFAULT 0
#define SC_FAST_SPEED_AUTO_PCT 90
#define SC_FAST_PH_START 0
#define SC_FAST_PH_ATTACK 1
#define SC_FAST_PH_END 2
#define SC_FAST_EDGE_DEFAULT 6.f
#define SC_FAST_EDGE_MAX 12.f
#define SC_FAST_POSE_MS_MAX 3000
#define SC_FAST_POSE_MUL_MIN 0.05f
#define SC_FAST_POSE_MUL_MAX 30.f
#define SC_FAST_POSE_TAIL 0.25
#define SC_FAST_POSE_FREEZE 0.01f
#define SC_FAST_CHR_BLOCK 0
#define SC_FAST_CHR_DONE 1
#define SC_FAST_CHR_INERT 2
#define SC_FAST_ACT_UNKNOWN 0
#define SC_FAST_ACT_NOHIT 1
#define SC_FAST_ACT_HIT 2
#define SC_FAST_NO_END 0xFFFF
#define SC_FAST_TAIL_MARGIN_F 2.f
#define SC_TABLE_MAX 256
#define SC_CORE_SPEED_MIN 5
#define SC_CORE_SPEED_MAX 30

typedef struct ScCallTable {
    uint32_t id[SC_TABLE_MAX];
    uint8_t call[SC_TABLE_MAX];
    int n;
} ScCallTable;
typedef struct ScValTable {
    uint32_t id[SC_TABLE_MAX];
    int16_t v[SC_TABLE_MAX];
    int n;
} ScValTable;

#endif
