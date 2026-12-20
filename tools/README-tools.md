# Tools: shared capabilities behind Core v4 (batch A0 interface)

Plan: `C:\nioh3-audit\tools-plan.md` (sections 3 and 4). Rules 12 and 13: a change to one mod never rebuilds or re-ships
another; tools are hidden, any mod uses them, and turning a mod or pack off never breaks another.

Headers (the whole interface):
- `mod/n3engine/src/core_api.h`: Core API **v4**, fields appended after `generation`. `NIOH3_CORE_HAS_V4(api)` before use.
- `mod/shared/abi/n3svc.h`: `N3SvcHeader`, `N3_SVC_HAS`, `N3_SVC_HDR`, `N3_SVC_ASSERT_HDR`, `N3SvcGet`.
- `mod/shared/abi/<tool>_abi.h`: one per tool, owned by that tool's batch (A1 `combat_abi.h`, A2 `bosses_abi.h` +
  `summon_abi.h`, C `trips_abi.h`, D `overlay_abi.h` / `menustate_abi.h` / `pages_abi.h`).

## 1. Core v4 table

| Field | Meaning |
|---|---|
| `svc_publish(name, version, table, size, owner)` | 1 = published (or the same table again by the same owner); 0 = refused (another owner holds the name, bad args, `size < 8`, or `version`/`size` differ from the table's own header). One provider per name per process. The table stays valid for the session (static const). |
| `svc_get(name, min_version, &size)` | The table, or NULL (absent or older than `min_version`). **NULL is normal**: the user hides the row / says "needs <Tool>". |
| `svc_acquire(name, user)` / `svc_release(name, user)` | Per-(name, user) reference counts; returns the new total. Works before the provider publishes. A user acquires while it needs the capability and releases in `Nioh3Mod_SetEnabled(0)`. A user acquiring twice counts once. |
| `svc_refs(name)` | Current total. |
| `svc_watch(name, cb, ctx, owner)` | The provider's watcher: `cb(ctx, refs)` after each change of the total, on the caller's thread, outside Core's locks, and once at registration. One watcher per name. |
| `hook_claim(site, len, owner)` | The ownership ledger. 1 = yours, 0 = another owner holds an overlapping range (WRN names both). **Claim before writing any game byte. On 0, do not patch**; use the owner's service. |
| `hook_owner(addr)` | Owner name of the claim covering `addr`, or NULL. |
| `tick_add(order, fn, ctx, gate, owner)` | Per-frame game-thread tick. Lower `order` first (ties: owner, then add order). `gate` (optional) is read each frame; 0 skips (pass your `mod_flag`). SEH-guarded: a faulting subscriber is turned off with one ERR. Returns a handle > 0, 0 = refused. |
| `tick_remove(handle)` | Stops that subscriber. |
| `tick_state()` | 1 ticking, 0 not yet hooked (waiting for the game code), -1 not on this game version (show "not on this game version"). |
| `ctx_set(key, int64)` / `ctx_get(key, def)` | Fight Context: process-wide ints, keys <= 47 chars. Proposed keys: `session.active`, `session.mode`, `match.in`, `match.state`, `fight.token`, `rush.result_hold`. Each key has one writer by convention (the mod named in its prefix). |

Version handshake: `Nioh3Core_GetApi(4)` returns the full table; `GetApi(3)` a v3 table (version 3, v3 size) and `GetApi(2)`
a v2 table, so older modules keep working with a newer Core.dll. A new module with an older Core.dll gets NULL for 4: ask for 3,
and treat every tool as absent.

Core owns the tick call site (the pump E8 at v2.02 RVA 0x56529C, found by its byte pattern from `common/rvas_gen.h` on any
build). It hooks it on the first `tick_add` through `hookchain.h` (chain-correct with Training / meterhost / Jumpscare, which
still chain the same call until batch B), claims it in the ledger as `Core.Tick`, and never unhooks it.

## 2. Writing a tool

- **Folder** `mod/tools/<name>/` with its own `build.bat` (fastrel picks up `mod/tools/*/build.bat` as module `tools/<name>`),
  pure logic in `<name>_calc.h` with tests in `mod/tools/<name>/tests/`. Output DLL `Nioh3<Name>.dll`.
- **Install** `Mods\Tools\<Name>\Nioh3<Name>.dll` + `manifest.ini`:
  ```ini
  [Mod]
  Name=Combat
  Dll=Nioh3Combat.dll
  Tool=1
  ```
  The loader loads every `Mods\Tools\*\manifest.ini` with `Tool=1` **first**, always, before the built-in mods (no `[Mods]`
  key, no Mods-page row, no Forge card). It calls `Nioh3Mod_Init(core)`. DLLs are never unloaded.
  Shipping: add `Mods/Tools/<Name>/Nioh3<Name>.dll` and `Mods/Tools/<Name>/manifest.ini` to `release/install_mod.py` `FILES`
  and `release/stage_layout2.py` `SOURCES` (flat asset names: `Nioh3<Name>.dll`, `<Name>-manifest.ini`).
- **Init**: publish the table (`svc_publish`), set `svc_watch`. Do not patch yet.
- **Lazy hooks**: on the first refs > 0 (watcher), resolve each site by byte pattern (`Grva()` / `sig_scan`; no build gates),
  check the bytes, `hook_claim` it, then patch chain-correctly (`hookchain.h`). On a pattern miss or a refused claim, keep the
  table published with that capability's bit clear in a `caps` field, and log once; users say "not on this game version".
- **At refs 0**: detours stay installed and pass straight through (read one volatile, call the original). Never unhook.
- A tool has no settings tab of its own; its users own their settings (rule 2).

## 3. Using a tool (a mod)

```c
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/combat_abi.h"
static const N3CombatApi* g_cb;          // NULL = fall back
int Nioh3Mod_Init(const Nioh3CoreApi* c) {
    g_cb = (const N3CombatApi*)N3SvcGet(c, N3_COMBAT_SVC, 1);
    ...
}
// when the feature turns on:  c->svc_acquire(N3_COMBAT_SVC, "BossRush");
// in Nioh3Mod_SetEnabled(0):  c->svc_release(N3_COMBAT_SVC, "BossRush");
// a v2+ field:                if (N3_SVC_HAS(g_cb, N3CombatApi, newer_fn)) g_cb->newer_fn(...);
```
- Declare `Uses=Combat,Summon` in `manifest.ini` (shown as "uses" in Forge). Not `Requires=`.
- A mod never includes another mod's folder. It includes only `mod/shared/abi/*`, `mod/n3engine/src/core_api.h`, and the
  frozen static tool headers (`common/boss_spawn.h`, ...).

## 4. ABI header rules (`mod/shared/abi/<tool>_abi.h`)

```c
#define N3_COMBAT_SVC "combat"
#define N3_COMBAT_VERSION 1
typedef struct N3CombatApi {
    N3SvcHeader hdr;             // N3_SVC_HDR(N3CombatApi, N3_COMBAT_VERSION)
    uint32_t caps;               // capability bits that resolved on this game version
    int (*mod_add)(...);
    ...                          // append only; a new field bumps N3_COMBAT_VERSION
} N3CombatApi;
N3_SVC_ASSERT_HDR(N3CombatApi);
```
- No code that runs; types only from `<stdint.h>`; function pointers only (no C++ types, no bool, no enums as fields).
- **Field lock**: `py -I tools/abi_lock.py --update` records every `typedef struct` in `mod/shared/abi/*.h` (fields in order,
  their types, and the header's `*_VERSION`) into `tools/abi_lock.json`. `py -I tools/abi_lock.py --check` (and
  `tools/fastrel/tests/test_abi_lock.py`) fails when a locked field is removed, renamed, retyped or moved, or when fields are
  appended without a version bump. Update the lock in the same commit as the header.

## 5. Rebuild isolation guard

- `tools/fastrel/owners.json`: which module owns which folders (`tool:<Name>` and `infra` too).
- `tools/fastrel/tests/test_isolation.py`: for every owned file of module A, fastrel's real planner
  (`plan(files=[f])`) must affect exactly {A}. Today's violations are in `tools/fastrel/isolation_allow.json`, a ratchet:
  a new violation fails, and a listed entry that no longer violates fails too (delete it).
- fastrel's planner no longer rebuilds all modules for an edit under `mod/shared/` or `mod/common/` or a top-level `mod/*.h`:
  it rebuilds the modules whose include closure (plus their real `*.inc.json` compiler dependency stamps, when built) contains
  the file. A full rebuild stays for `tools/fastrel/`, `tools/anybuild_patterns.py`, `tools/check_fixed_rvas.py`,
  `tools/fixed_rvas_allow.txt`, and unmapped files under `mod/`.
