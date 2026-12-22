// bosses_abi.h - "bosses" service (Nioh3Bosses.dll, tools/bosses): the boss registry, boss events and the boss HP bar.
// Spec: tools/README-tools.md. Plan: C:\nioh3-audit\tools-plan.md S7 / S8 / S9 (batch A2). Types only; no code that runs.
// Bind: N3SvcGet(core, N3_BOSSES_SVC, 1) (shared/abi/n3svc.h), or with no v4 Core the tool's export Nioh3Tool_GetService
// (common/tool_bind.h does both). A user acquires "bosses" while it needs it (svc_acquire) and releases it when it turns off.
// Threads: every function may be called from any thread; work that touches the game is queued to the game thread (Core tick).
#ifndef N3_BOSSES_ABI_H
#define N3_BOSSES_ABI_H
#include "n3svc.h"

#define N3_BOSSES_SVC "bosses"
#define N3_BOSSES_VERSION 4  // v2 (tools batch B): name(); v3: hp_set(); v4: catalogue()

// caps: what resolved on this game version (a clear bit = "not on this game version" for that part)
#define N3_BOSSES_CAP_SLOTS 0x1u      // slot table (tool-spawned + registered bosses)
#define N3_BOSSES_CAP_BAR 0x2u        // the HP bar (FindWrapper 135B78 owned by this tool)
#define N3_BOSSES_CAP_NATIVE 0x4u     // native HUD bosses are listed in slots() (boss gauge rows)
#define N3_BOSSES_CAP_BOSSMODE 0x8u   // N3_BEV_BOSSMODE_START / END counters are live
#define N3_BOSSES_CAP_PLAYERDIED 0x10u  // N3_BEV_PLAYER_DIED counter is live
#define N3_BOSSES_CAP_NAMES 0x20u     // v2: name() knows the catalogue (the boss table loaded)
#define N3_BOSSES_CAP_HPSET 0x40u     // v3: hp_set() found the game's HP set function (66C188) on this game version

// name() flags
#define N3_BOSSES_NAME_FULL 0x1u      // the catalogue row's whole name ("Yamagata Masakage (A Fiery Invasion)"); else the boss's own
                                      // name, cut before " (" ("Yamagata Masakage")

// slot kind
#define N3_BK_SPAWNED 1   // spawned by the summon service
#define N3_BK_EXTERNAL 2  // spawned by a mod and registered with slot_add
#define N3_BK_NATIVE 3    // a native boss on the HUD (the game's own boss gauge rows)
// slot state
#define N3_BS_FREE 0
#define N3_BS_LOADING 1   // summon: resources loading / waiting for an owner
#define N3_BS_ALIVE 2
#define N3_BS_DEAD 3      // dead (hp+0x48 == 1 or HP 0); the body may still be in the world
#define N3_BS_GONE 4      // left the actor table (deleted, or freed by a load)
#define N3_BS_FAILED 5    // summon refused (see summon last_why)

typedef struct N3BossInfo {
    uint32_t size;        // caller sets sizeof(N3BossInfo); the provider fills only what fits
    int32_t slot;         // slot id (> 0, never reused within a session); native rows get ids too
    int32_t kind;         // N3_BK_*
    int32_t state;        // N3_BS_*
    uint32_t chr;         // Load::Character id (0 = unknown, native rows: read from the actor when possible)
    uint32_t handle;      // actor handle (+4), dynamic: 0x10000000 | owner placement
    uint64_t actor;       // live actor pointer (0 when not in the actor table); valid only on the game thread / until the next tick
    uint64_t hp;
    uint64_t hp_max;
    uint32_t owner_placement;  // CreateDynamic owner (1 = the player), 0 = native
    uint32_t mission;     // the catalogue mission it was summoned for (0 = by character / native)
    char owner[16];       // owner tag of the mod that spawned / registered it ("BossRush", "Training", ...); "" = native
} N3BossInfo;

// event / counter kinds (monotonic counters since process start; poll them, or subscribe with on_event)
#define N3_BEV_SPAWNED 1          // a slot became ALIVE
#define N3_BEV_DIED 2             // a slot became DEAD
#define N3_BEV_GONE 3             // a slot became GONE
#define N3_BEV_FAILED 4           // a summon failed
#define N3_BEV_BOSSMODE_START 5   // a native boss fight began: the game's boss HUD opened (needs N3_BOSSES_CAP_BOSSMODE)
#define N3_BEV_BOSSMODE_END 6     // a native boss fight was WON: the boss HUD closed with every boss on it dead (a death / leave
                                  // / reload closes it without this event). Needs N3_BOSSES_CAP_BOSSMODE
#define N3_BEV_PLAYER_DIED 7      // the player went alive -> dead (needs N3_BOSSES_CAP_PLAYERDIED)
#define N3_BEV_KINDS 8
typedef void (*N3BossEventFn)(void* ctx, int kind, int slot);
// FindWrapper resolver (a mod with its own fake gauge ids, e.g. Training's fight bar): return the wrapper for `id`, 0 = not mine.
typedef uint64_t (*N3FwResolveFn)(uint32_t id);

typedef struct N3BossesApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3BossesApi, N3_BOSSES_VERSION)
    uint32_t caps;    // N3_BOSSES_CAP_*
    // Every tracked boss (spawned, registered, native HUD rows): up to max rows, returns the count written.
    int (*slots)(N3BossInfo* out, int max);
    // One slot. 1 = found (out filled), 0 = unknown slot id.
    int (*slot_info)(int slot, N3BossInfo* out);
    // Track a boss a mod spawned itself (death / gone events, slots(), bar_show). Returns its slot id, 0 = refused (table full).
    int (*slot_add)(uint32_t handle, uint32_t chr, const char* owner);
    // Stop tracking a registered slot (does not delete the actor). 1 = removed.
    int (*slot_drop)(int slot);
    // Monotonic counter of an event kind (N3_BEV_*); 0 for a kind this version does not produce (see caps).
    uint32_t (*counter)(int kind);
    // Game-thread callback after each event. Returns a handle > 0, 0 = refused (table full).
    int (*on_event)(N3BossEventFn fn, void* ctx, const char* owner);
    void (*off_event)(int handle);
    // The boss HP bar for a slot (shown once it is on a visible screen; hidden when it dies or is despawned). 1 = queued.
    int (*bar_show)(int slot);
    int (*bar_hide)(int slot);
    // FindWrapper 135B78: this tool owns the hook (hook_claim). A mod with its own fake ids adds a resolver instead of hooking.
    // 1 = the hook is in and the resolver is called first for every id; 0 = not on this game version (the caller may hook itself).
    int (*fw_add)(N3FwResolveFn fn, const char* owner);
    // The game's own FindWrapper(cm, id) (the hook's original), for building a wrapper copy. Never 0 once fw_add returned 1.
    uint64_t (*fw_orig)(uint64_t cm, uint32_t id);
    // ---- v2 (append only; check N3_SVC_HAS(api, N3BossesApi, name) before use) ----
    // The catalogue name of a boss character (the boss table's first row with that character id; flags N3_BOSSES_NAME_*).
    // 1 = found (out = the name, cut to cap), 0 = not in the catalogue (out = ""). Any thread. The meters' boss labels and cards.
    int (*name)(uint32_t chr, uint32_t flags, char* out, int cap);
    // ---- v3 (append only; check N3_SVC_HAS(api, N3BossesApi, hp_set) before use) ----
    // Set a live boss's HP to thou / 1000 of its max (1..1000; at least 1 HP) through the game's own HP set (66C188, any version by
    // byte pattern; a direct write of the current HP when the call did not stick). handle = the actor's handle (+4): a native
    // placement id or a dynamic 0x10000000 | owner handle. Session memory only: no mission flag, no save. Game thread (the caller's
    // hook or tick). 1 = written, 0 = not live yet / dead / the write did not stick (try again later), -1 = bad arguments or not
    // on this game version (no N3_BOSSES_CAP_HPSET). Boss Rematch's staged Final wave (was Nioh3Training_SetPlacementHpPct).
    int (*hp_set)(uint32_t handle, int thou);
    // ---- v4 (append only; check N3_SVC_HAS(api, N3BossesApi, catalogue) before use) ----
    // The boss catalogue as text: a TSV with one row per boss fight; its header line names the columns, new ones may come at any place
    // (common/boss_catalog.h parses it, common/boss_catalog_svc.h fetches it). Returns the text's length without the end 0 and writes at
    // most cap - 1 bytes plus the 0; out = NULL / cap <= 0 only asks for the length. 0 = the tool's table is missing. Any thread, from the
    // moment the service is published; reads the tool's file on each call, so not every frame. Boss Rush and Training's menu.
    int (*catalogue)(char* out, int cap);
} N3BossesApi;
N3_SVC_ASSERT_HDR(N3BossesApi);

#endif
