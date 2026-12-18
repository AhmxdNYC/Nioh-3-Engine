// SoulCores ABI (TASK #195806). C. Training and BossRematch include this, not soul_core*.h.
// The inline bodies stay in soul_core_api.h and are compiled into Nioh3SoulCores.dll.
// Callers hold SoulCoresApi pointers and call only those. bool is int here.
#ifndef N3_SC_ABI_H
#define N3_SC_ABI_H
#include <stdint.h>
#include <stddef.h>
#include <wchar.h>

#define SC_API_VERSION 4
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

// One table. Training uses the swap fields. BossRematch uses the logic and menu fields.
// A null function means the DLL did not fill it. Callers do not include the bodies.
typedef struct SoulCoresApi {
    int abi;
    void (*Tick)(void);
    void (*ClearReq)(void);
    const char* (*LogName)(unsigned itemId);
    int (*State)(uint32_t* slots8, uint32_t* idx, uint16_t* item, int cap);
    int (*Equip)(int slot, int idx);
    int (*EquipResult)(int* seq);
    int (*Catalog)(uint16_t* ids, int cap, uint16_t* slotItem8);
    int (*EquipItem)(int slot, int itemId);
    int (*EquipItemYang)(int slot, int itemId);
    int (*Name)(int itemId, char* out, int cap);
    int (*NameCached)(unsigned id, int bySpawn, char* out, int cap);

    const char* (*call_name)(int c);
    int (*move_sens_clamp)(int x);
    int (*call_valid)(int c);
    int (*call_forms)(int c);
    int (*call_norm)(int c);
    int (*call_game_path)(int c);
    int (*fast_speed_clamp)(int x10);
    float (*fast_speed_mul)(int x10, float sealMul);
    const char* (*fast_phase_name)(int p);
    float (*fast_edge_clamp)(float v);
    int (*fast_pose_ms_clamp)(int v);
    float (*fast_pose_mul)(int wantMs, double naturalMs);
    double (*fast_pose_learn)(double learnedMs, double durMs, float mul);
    float (*fast_pose_tail_rate)(int wantMs, double lenMs, double progMs, double heldMs);
    float (*fast_phase_mul)(int phase, float attackMul, float startMul, float endMul);
    int (*fast_at_first)(int actPos, int firstIdx, float frame, int firstStart, int leadFrames);
    int (*fast_past_last)(int actPos, int lastIdx, float frame, int lastEnd);
    int (*fast_chr_end)(int dataOk, int bursts, int untimed, int spawns, int chainCut, int everHit, int liveBursts, int openNow, int pastLast);
    int (*fast_start_arm)(int certain, int actPos, int firstIdx, float frame, int firstStart, int leadFrames, int ageMs, int minAgeMs, float startMul);
    int (*fast_hit_counts)(int usable, int actPos, int firstIdx, float frame, int firstStart, int leadFrames);
    int (*fast_group_phase)(int startOn, int msSinceArm, int startCapMs, int nDone, int nBlock, int openAny, int msSinceLastClose, int graceMs);
    int (*fast_spawn_moving)(float fFirst, float fNow, int msSinceAdvance, float minLead, int holdMs);
    int (*fast_hit_tail)(int actKind, int everHitAct, int lastEnd, float frame, int colliderOpen);
    int (*fast_chr_phase)(int dataOk, int actKind, int inSpawnAct, int everHitAct, int colliderOpen, int ageMs, int minAgeMs, int capMs, float startMul, float endMul, int holdEnd);
    int (*call_step)(int c, int dir);
    int (*call_moveable)(int explicitCall, int globalSteer);
    void (*table_clear)(ScCallTable* t);
    int (*table_get)(const ScCallTable* t, uint32_t id);
    int (*table_set)(ScCallTable* t, uint32_t id, int call);
    int (*table_parse)(ScCallTable* t, const wchar_t* s);
    void (*vtab_clear)(ScValTable* t);
    int (*vtab_get)(const ScValTable* t, uint32_t id, int def);
    int (*vtab_set)(ScValTable* t, uint32_t id, int v, int lo, int hi);
    int (*vtab_parse)(ScValTable* t, const wchar_t* s, int lo, int hi);
    int (*vtab_format)(const ScValTable* t, wchar_t* b, size_t cap);
    float (*core_speed)(int x10, float universal);
    int (*table_format)(const ScCallTable* t, wchar_t* b, size_t cap);

    int (*sct_change)(int item, int dir);
    int (*sct_row_text)(int item, int sel, const char* mk, char* buf, size_t n, uint32_t* color);
    const char* (*sct_footer)(int item);
    void (*pair_tick)(int next, int prev, int flag);
    const char* (*list_title)(void);
    int (*list_ids)(int* out, int cap);
    int (*eq_row_ids)(int* out, int cap);
    int (*core_row_count)(void);
    int (*overlay_on)(void);
    const char* (*overlay_tag)(uint32_t chr, int formsOn);
    int (*ov_get)(int w);
    void (*ov_page_reset)(void);
    int (*core_name)(unsigned item, char* out, int cap);
    unsigned (*slot_item)(int y);
    void (*call_key)(int y, int back);
    const uint32_t* (*ov_theme)(int theme);
} SoulCoresApi;

// Training log the swap bodies write into. Filled by Nioh3SoulCores_AttachTrain.
typedef struct ScTrainHost {
    void (*Log)(const char* fmt, ...);
} ScTrainHost;

#endif
