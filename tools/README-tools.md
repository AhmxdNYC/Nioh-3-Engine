# Tools: shared capabilities behind Core v4 (batch A0 interface)

Plan: `C:\nioh3-audit\tools-plan.md` (sections 3 and 4). Rules 12 and 13: a change to one mod never rebuilds or re-ships
another; tools are hidden, any mod uses them, and turning a mod or pack off never breaks another.

Headers (the whole interface):
- `mod/n3engine/src/core_api.h`: Core API **v4**, fields appended after `generation`. `NIOH3_CORE_HAS_V4(api)` before use.
- `mod/shared/abi/n3svc.h`: `N3SvcHeader`, `N3_SVC_HAS`, `N3_SVC_HDR`, `N3_SVC_ASSERT_HDR`, `N3SvcGet`.
- `mod/shared/abi/<tool>_abi.h`: one per tool, owned by that tool's batch (A1 `combat_abi.h`, A2 `bosses_abi.h` +
  `summon_abi.h`, C `trips_abi.h`, D `overlay_abi.h` / `menustate_abi.h` / `pages_abi.h`,
  `gamestate_abi.h`: is a game menu, a pause or a loading screen up, is the player in a soul core form; `input_abi.h`: the controllers and the mods' shortcuts).

## 1. Core v4 table

| Field | Meaning |
|---|---|
| `svc_publish(name, version, table, size, owner)` | 1 = published (or the same table again by the same owner); 0 = refused (another owner holds the name, bad args, `size < 8`, or `version`/`size` differ from the table's own header). One provider per name per process. The table stays valid for the session (static const). |
| `svc_get(name, min_version, &size)` | The table, or NULL (absent or older than `min_version`). **NULL is normal**: the user hides the row / says "needs <Tool>". |
| `svc_acquire(name, user)` / `svc_release(name, user)` | Per-(name, user) reference counts; returns the new total. Works before the provider publishes. A user acquires while it needs the capability and releases in `Nioh3Mod_SetEnabled(0)`. A user acquiring twice counts once. |
| `svc_refs(name)` | Current total. |
| `svc_watch(name, cb, ctx, owner)` | The provider's watcher: `cb(ctx, refs)` with the current total after a change, outside Core's locks, and once at registration. One call at a time: a change during a call is reported by one more call on that same thread, so the last call always has the current total (totals in between can be skipped, and the thread that made the change may return first). One watcher per name. |
| `hook_claim(site, len, owner)` | The ownership ledger. 1 = yours, 0 = another owner holds an overlapping range (WRN names both). **Claim before writing any game byte. On 0, do not patch**; use the owner's service. |
| `hook_owner(addr)` | Owner name of the claim covering `addr`, or NULL. |
| `tick_add(order, fn, ctx, gate, owner)` | Per-frame game-thread tick. Lower `order` first (ties: owner, then add order). `gate` (optional) is read each frame; 0 skips (pass your `mod_flag`). SEH-guarded: a faulting subscriber is turned off with one ERR. Returns a handle > 0, 0 = refused. |
| `tick_remove(handle)` | Stops that subscriber. |
| `tick_state()` | 1 ticking, 0 not yet hooked (waiting for the game code), -1 not on this game version (show "not on this game version"). |
| `ctx_set(key, int64)` / `ctx_get(key, def)` | Fight Context: process-wide ints, keys <= 47 chars. Proposed keys: `session.active`, `session.mode`, `match.in`, `match.state`, `fight.token`. Each key has one writer by convention (the mod named in its prefix). |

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
  `LoadFirst=1` is for a tool that has to be there before anything can go wrong (Reports): right after Core, before the plugins and
  the other tools. The modules table is not complete at its Init.
  `Tell=<what the player loses>`: a tool whose absence the player would otherwise not hear about (Menu). The loader shows one Windows
  message box per start when the DLL is missing, does not load or its Init says no; `TellWhen=` names the switches that keep it quiet.
  Shipping: run `py -I tools/gen_mods.py --write`. It reads the manifests and writes the installer's list; a
  data file beside the DLL goes in `ship.ini` (repo only, see gen_modules.py). Never edit those lists by hand.
  A mod with an ini may ship it once more as `<ini>.default` (`ship.ini [Data]`, from the same file). Mod Forge reads the shipped values
  there, for Reset and for what a setting is: shipped 0 or 1 is a switch. A number that ships as 0 or 1 says so on the line right above
  its key: `; Type: number` (also `switch`, `text`; right under a `[Section]` line it is for the whole section). `mod/settings/test_ini_types.py` checks ours.
  A shortcut the mod reads is a `[Hotkey]` block in its manifest: the mod menu's Hotkeys page and Mod Forge's both list it from there, with
  its default, its Shift and its switches, and no list knows it. A default that is a name (`O`, `F7`) is written as a name (`mod/shared/key_names.h`
  reads them all), a number as a key code. What both pages have to show is in
  `mod/tools/menu/tests/hotkey_cases.txt`: a new rule starts with a case there, then the menu's test and Mod Forge's both ask for it. The shortcuts in
  `catalog.json` are only for our mods of before that and for what a manifest cannot say.
  What Mod Forge has to know about a setting beyond that (words for choices, quick profiles, live keys, report areas) stands in the mod's entry of
  `mod/settings/catalog.json`: `launcher/forge-core/SettingsCatalog.cs` lists the keys. Then `py mod/settings/generate_catalog.py`. The code of Mod Forge names no
  setting (`launcher/shrine/tests/test_setting_names.py`, no exception).
  A developer-only module says `[Ship] Ship=0` in its `ship.ini`: no release list then has it, and a shipped module may not use it.
- **Init**: publish the table (`svc_publish`), set `svc_watch`. Do not patch yet.
- **Lazy hooks**: on the first refs > 0 (watcher), resolve each site by byte pattern (`Grva()` / `sig_scan`; no build gates),
  check the bytes, `hook_claim` it, then patch chain-correctly (`hookchain.h`). On a pattern miss or a refused claim, keep the
  table published with that capability's bit clear in a `caps` field, and log once; users say "not on this game version".
- **At refs 0**: detours stay installed and pass straight through (read one volatile, call the original). Never unhook.
- A tool has no settings tab of its own; its users own their settings (rule 2). A setting of the tool itself (GameState's
  `PauseHintFlags`: one answer for every user) is in the tool's own ini, and users ask the tool, never its ini. One exception:
  the Menu tool (`mod/tools/menu`) draws the menu itself, so its settings are the menu's own page and live in `Nioh3Menu.ini`. Like
  every tool it has no switch in the mod list; `[Menu] Enabled=0` there turns the menu off.

### Adding a mod

A mod is one folder below `mod/` with a `build.bat` and a `manifest.ini` (keys: `mod/shared/n3manifest.h`). No list in Core, Engine
Fix, Mod Forge, `release/` or the test tools is edited: run `py -I tools/gen_mods.py --write` and commit what it changes
(`tools/fastrel/tests/test_new_mod.py` proves it with a made-up mod; tools that need "all our mods" ask `tools/modlist.py`). `Order=` places it
among the others (none = last), `DefaultOn=0` ships it off, `Category=` is the heading it is shown under, `ReportArea=` its report area,
`IniPollMs=` says its ini is read again while the game runs, `SettingsHeading=` puts its page in Mod Forge's settings under that heading.

Mod Forge, the installer and the updater hold no text, no row and no row count of a mod (`release/tests/test_forge_no_copies.py`). Mod Forge
reads the installed manifests; what it knows of a mod that is not installed is made from the manifests when it is built (`ShippedMods.g.cs`,
`shipped_mods.py`: in no commit). A changed text or row changes nothing outside the mod's folder. The one list of the mods that is in a commit is
the installer's (`release/install_mod.py`, between the "generated" marks): the strict list of the files that may ship. It changes when a mod or one
of its files comes or goes. `tools/fastrel/fastrel.py run` writes it, nobody edits it, and `release.py` shows which files it has more or less than
the last release (`py -I release/gen_modules.py --ship-diff v2.0.31`).
A manifest never says which pack the mod is in (`Pack=` fails `test_manifest_keys.py`): Mod Forge's default grouping is
`launcher/forge-core/default_packs.ini`, an optional entry there, and the player makes packs of their own. Set `LiveToggle=1` only when `Nioh3Mod_Init` works with the mod off
and `Nioh3Mod_SetEnabled` turns everything on and off later: the loader then loads it even when it is off.
**No mod without a log.** Every mod and tool, without exception:
- the first line of `Nioh3Mod_Init` is `N3_START_LOG(Log, api);` (`mod/shared/start_line.h`). It writes "<Name> <Version> started, on"
  (or off), from the manifest, so `Version=` is needed. A mod with a log file of its own needs no `Log=` line (default `<Dll>.log`);
- one without a log file uses `N3_START_CORE(api);`, writes through `api->log` under its own name, and says `Log=Nioh3Engine.log` and
  `LogIn=root` in its manifest. `Log=none` is refused;
- when it cannot work it says why, once: a missing tool by name, "not on this game version", or `return N3_CANNOT_WORK(api, "why");`;
- a log file that starts anew each session is opened with `logprev::Open(path)` (`mod/common/logprev.h`), which keeps the one before as
  `<name>-prev.log`; emptying it is refused;
- start and state changes only, never a line per frame.
The commit is refused without it (`test_rules.py log`), and the mod matrix reads each start line in the log the manifest names.
`LoadWhenOff=1` is for a mod that changes files on disk: off, its Init still runs once per start to put them back.
`BeforeGame=1` is for a module that must have something in place before the game's own code runs (a device hook, a swapped file). The
game's main then waits for it, at most 10 s: the module says `ctx_set("loader.ready.<its manifest name>", 1)` once that is in, on every
path, also when it has nothing to do (`mod/shared/loader_ctx.h`). Before that line it must not wait for anything the game does.
With a drop-in plugin (`plugins\`) on, such modules and the tools they name in `Uses=` load before the plugins, every other mod after them.
Plugins check the game's own code while they start, so what such a mod patches later than its ready line waits for them (`mod/shared/plugins_wait.h`).
To see that wait at work, also in the real game: the environment variable `NIOH3_TEST_GATE_DELAY_MS=3000` makes a slow start (at most 60000,
one WARN line in the log), and `NIOH3_TEST_GATE_LIMIT_MS=1` besides turns the wait off, so one build shows the start with and without it.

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
- "Is a game menu open, is the game paused or loading": `common/game_menu.h` (`Uses=GameState`), never the mod menu's service.
- "Which button does the player hold": `common/input_link.h` (`Uses=Input`), never XInput in the mod. It is the pad as the hand holds it;
  what the game gets (after the menu and Soul Cores hid or added buttons) is not in it yet.
- "Was my shortcut pressed": declare it as `[Hotkey]` in the manifest, then `N3KeyPressed` in every frame or loop (`common/input_link.h`; the Input tool,
  `shared/abi/input_abi.h`). Held, Shift and the key for a label: `N3KeyState`. No `GetAsyncKeyState` of your own: two readers take each other's taps.
  While a mod asks for a shortcut that needs Shift, the game does not get that key when it is pressed with Shift (the menu's keyboard hook, `hide_taken`).
  So ask only while the shortcut does something.
- A shortcut pressed while its mod is off turns a `LiveToggle=1` mod on (the mod menu, `mod/tools/menu/menu/modkeys.h`). `WhenOff=` in its `[Hotkey]` says what
  the press does then: `act` = also the action, `on` = no more, `Section.Key` = also sets that to 1, `self` = the mod switches itself. Without it a note says press
  again. The on / off key of each live mod is `[ModKeys] <Name>` in `Nioh3Engine.ini`, made from the manifests; none at first.
  The tool reads the player's key itself, so the list in the menu and the real key are the same. Example: `mod/camki/diag.cpp`.
- Declare `Uses=Combat,Summon` in `manifest.ini` (shown as "uses" in Forge). Not `Requires=`.
- A mod never includes another mod's folder. It includes only `mod/shared/abi/*`, `mod/n3engine/src/core_api.h`, and the
  frozen static tool headers (`common/boss_spawn.h`, ...).

Core publishes services itself. `start` (`mod/shared/abi/start_abi.h`): how far the patches on the game's own start are, for a mod that patches
the same code and has to come after. `combos` (`combos_abi.h`): the mod combos and their switches. `modules` (`mod/shared/abi/modules_abi.h`), one row per mod, tool and plugin of this install with its
version, files, size, date and load state, from the loader's manifest scan. Use it instead of a list of mod names or another mod's files.
A mod whose log is not `<Dll name>.log` in its own folder says so in its manifest (`Log=`, `LogIn=`; `mod/shared/n3manifest.h`).

A mod may publish a service too, for a combo bonus (rule 4): `soulcores`, `stylemeter`, `bossrush`, `weather`. Its users bind it with
`common/combo_bind.h` (the partner may load later, be off, or not be installed) and show no bonus without it.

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

## 4b. The Present tool (`present_abi.h` v3)

- This tool holds the hooks: DXGI Present / Present1 / SetColorSpace1, the Present of a frame-generation proxy, and the D3D12 queue's
  ExecuteCommandLists and Wait. No other module hooks them. A module that needs those calls is a client: `submit_add` (wraps a
  submission; the tool guarantees each list reaches D3D12 once and in order), `frame_add` (stages of a frame), `rates`, `frames`, `state`.
- It hooks nothing until a client asks (`N3PR_CF_HOOK`, a filter, a trace), and once the engine renders. Which thread, device and queue
  are safe is its decision: a client draws only in DRAW, into `back_buffer`, and submits on `proxy_queue` when that is set, else `queue`.
- `delivered()` lacks a stage: the tool is older than what you need. Treat it like a missing one.
- Ask `svc_get` for the version whose fields you use (1, 2 or 3), not for `N3_PRESENT_VERSION`.
- The overlay with the mod menu (the Menu & Overlay tool, `Mods\Tools\Menu`) is a client (`mod/overlay/osd/client.h`), and so is Engine Fix's queue code (`ef_present.cpp`). Without the
  tool: no menu, no overlay, no FrameWarp / PadLatency / queue features. The game and every other fix run, the meters use their own
  windows, and a Windows message box at the start names the file and the repair (`mod/overlay/osd/missing_tool.h`).
- What it reads from the game (frame counter, the engine's swapchain) it finds by byte pattern: `present_game.h`, checked on the dumps by
  `tests/present_patterns_test.py`. Not found: it still hooks, after a fixed wait.
- Tests: `mod/tools/present/build.bat`. `tests/osd_sequence.txt` is a recorded session from when the overlay still held the hooks;
  `present_sites_test` (model clients) and `tools/present_golden/run.py` (Engine Fix's real clients, suite `present:osd_golden`) play it
  through the tool and must give the same steps.

## 5. Rebuild isolation guard

- `tools/fastrel/owners.json`: which module owns which folders (`tool:<Name>` and `infra` too).
- `tools/fastrel/tests/test_isolation.py`: for every owned file of module A, fastrel's real planner
  (`plan(files=[f])`) must affect exactly {A}. No file of A may include a file of B. There is no list of exceptions:
  a test lives in the module it tests, and a check that needs two modules at once is a contract test (`mod/tests/contracts/`,
  suite `contracts:cross_module`, runs every time).
- fastrel's planner no longer rebuilds all modules for an edit under `mod/shared/` or `mod/common/` or a top-level `mod/*.h`:
  it rebuilds the modules whose include closure (plus their real `*.inc.json` compiler dependency stamps, when built) contains
  the file. A full rebuild stays for `tools/fastrel/`, `tools/anybuild_patterns.py`, `tools/check_fixed_rvas.py`,
  `tools/fixed_rvas_allow.txt`, and unmapped files under `mod/`.
- One mod changed (`fastrel.py` `one_mod()`): when every changed file is in the folder of one mod, `run` builds that mod, runs its own tests,
  `release/check_one_mod.py <folder>` (the release takes its manifest, Mod Forge shows every row of it), the mod mix cases it is in, and every
  link check. `suites.json` `"one_mod"` lists each suite that is left out, the mods it does read (then it runs) and why; a suite that is not in
  that list runs. `tools/fastrel/tests/test_one_mod.py` fails when a link check is left out or a suite opens a mod that is not in its `reads`.
  A new, renamed or removed mod, another partner, `ship.ini`, a tool, shared code, a second mod, `--full` and `release.py` keep the usual plan.
  - Give the commit of the last green run as base: `fastrel.py run --base <commit>`. The default base is the last release, and since then more
    than one mod has changed.
  - The mod mix needs every DLL. The unchanged ones come from this checkout or another one of the repo, when `build/fastrel/built.json` there
    says that they were built green from the same content (the module's own files, all shared code, the tools and data, the compiler setup) and
    the files are still as they were built. What nobody has is built.
  - `plan --json FILE` and `report.json` have `"suites"`: `id`, `runs` and `why` (one plain sentence) of every suite and build.
- `tools/arch/arch.py` (guard `guard:arch`, unit tests `tools/arch/tests/test_arch.py`): every link of every kind, live warnings while you
  edit, and a window with a map ([docs/engineer/ARCH-TOOL.md](../docs/engineer/ARCH-TOOL.md)). The guards here share its code.
- `tools/fastrel/tests/test_links.py` (always-on fastrel guard `guard:links`, unit tests `test_links_unit.py`): every lookup of
  another module's DLL in shipped source (N3Mod*, GetModuleHandle*/LoadLibrary* of a `Nioh3...` name, N3ToolGet/Acquire/Release)
  must be declared: `Uses=<Tool>` in the caller's manifest.ini for a tool, a `Combo=` joining the two mods (on either manifest)
  for a mod. The core loader and the mod itself are free, and Engine Fix with its four split-out DLLs (Diagnostics, FramePacing,
  FpsShaders, Streaming) counts as one mod (`PARTS`; only those five). A module on hold (built, in no release list yet) keeps
  its manifest as `manifest.hold.ini`; both link guards judge it by that file, with the same rules. Zero tolerance: there is no allow list; declare the link honestly or
  remove it.
- `tools/fastrel/tests/test_manifest_keys.py` (always-on fastrel guard `guard:manifest_keys`): the manifest.ini blocks and keys that
  `mod/shared/n3manifest.h` parses, `launcher/forge-core/Library.cs` (`Known*Keys`) and `launcher/shrine/linux/shrine_lib.py`
  (`MANIFEST_KNOWN_KEYS`) are the same. A new key goes in all three; one a side does not use is still listed there.

## 6. TestKit (developers only)

`mod/tools/testkit` -> `Nioh3TestKit.dll`: the automatic tour through the missions (`Tour*`), the virtual pad on the pipe
`\\.\pipe\nioh3vpad` (`VirtualPad`, `VirtualPadIdleReleaseSec`) and the pad recorder (`InputRecord`). It is not in the player release
(`ship.ini`: `Ship=0`; `release/tests/test_gen_modules.py`), and with its default ini it does nothing but say so in its log.

- **Install**: run its `build.bat`, then copy `build\Nioh3TestKit.dll`, `manifest.ini` and `Nioh3TestKit.ini` to `Mods\Tools\TestKit\`.
  Remove the folder afterwards.
- **Settings**: `[Debug]` in `Nioh3TestKit.ini`, read at game start. Engine Fix's ini has none of these keys. A script also sets what it
  needs there: `[Debug] SkipBootNotice = 1` (hands-free boot), `[Debug] KeepRunningUnfocused = 1` (pad while the window is in the
  background), `[General] ReBarNotice = 0` (no notice over the captures).
- **Files**, all beside the DLL: `Nioh3TestKit.log`, `Nioh3TestKit_tour\progress.txt`, `Nioh3TestKit-inputrec-*.jsonl`. With Engine Fix
  installed its log carries the same `Tour:` / `VPad:` / `InputRecord:` lines.
- **Partners**: it names no mod and takes everything as a service: `gamestate` (menu, pause, loading), `menustate` v4 (menu items,
  scripted keys), `probe` (profiler windows, log copy). Without one, only what needs it is off and the log says so.
- **Write access to the mod menu**: `remote_set` and `virtual_input` of `menustate` do nothing unless somebody holds the Core reference
  `menustate.write` (`N3_MENUSTATE_WRITE`). Only a test tool may take it, and Engine Fix for the length of one LiveCtl write (`[Debug] LiveCtl=1`).
- **Load order**: tools load before every mod, so the virtual pad's hook sits below the mods' own pad hooks and they see it like a
  real pad. If another mod already holds the game's pad call, the virtual pad stays off and the log names it.
