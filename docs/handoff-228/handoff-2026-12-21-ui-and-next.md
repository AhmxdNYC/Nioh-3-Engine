# Handoff 2026-12-21: Mod Forge redesign, mocks, and what's next

Branch `release/2.0.28-stack` (private origin, worktree `C:\nioh3-wt-c\stack228`). Head 626333cc9 plus this note.
Nothing published. The owner says when to publish ("Don't publish till I tell u to").
The owner's rules are in `USER-RULES.md`. `launcher/shrine/out/clash.py` is generated: never commit it.

## Done and pushed (Mod Forge, `launcher/shrine`)
- 78b3375c1: new layout copied from the owner's two reference images. 1200x800 window with its own title bar.
  Toolbar: Install mod, search, More menu, Launch. Sidebar: All / Active / Disabled / Needs attention, Categories, painting.
  Mod groups start closed. Each group shows an active count and a warning pill, and has a ⋯ menu. Expand all / Collapse all.
  Search and the filters open matching groups by themselves. Settings, Keybinds, Saves, Folders and Tools moved into the
  More menu. Clicking a mod name shows its details (icon, file, outfit and Body options).
  New file `ModsList.cs`. Art is `sidebar-art.jpg`, embedded in `build.ps1`.
- c78d4bb20, then 626333cc9: app icon. The final one is cut from the sidebar painting (torii in mist, thin gold edge).
  Small sizes are zoomed in on the gate. The script that makes it is `D:/uo-scratch/menu-mock/icon3.py`.
- `build.ps1 -Verify`: 699/699 pass. Installed on the owner's PC. Checked live there: More menu, ⋯ menu, maximize.
- Not tested by hand: dragging with a real mouse, the drop box, the toast.

## Mocks only (not built, look not approved)
- In-game mod menu in the Mod Forge style: `D:/uo-scratch/menu-mock/` (b.png Mods, a.png Camera; `gen.py`).
  Opaque right-half panel, left sidebar tabs with sub-pages, closed groups, sliders, one help box, pad hints footer.
  Real tab list: `mod/Nioh3EngineFix/src/menu/actions.h` BuildDefaultPackTabs. Today's menu draws bitmap-font text, so it
  needs smooth fonts, shapes and images first. Plan agreed in chat: build Mods + Camera first, owner tries them in game, then the rest.
- UO Bridge phone app mock: `D:/uo-scratch/phone-mock/` (1-home, 2-chat, 3-review, 4-more; `gen.py`). 5 tabs instead of 7,
  "needs you" card on top, closed groups with counts, one ⋯ per row. App source:
  `~/universal-optimizer/agent-bridge/uo_bridge/webapp_static`.
- All mocks were posted to the owner's Discord as "MOCK ONLY".

## Order agreed (my proposal, owner said ok to menu-before-split)
1. Trace crash #307 (`Nioh3.exe+0x20540a4`, read 0xc, 2.0.27, Linux, i7-6700). Report #308 from the same player blames
   Soul Cores (enhancing a soul core at the shrine). Not proven yet. Fix it if it's ours. Third-party mods are not ours.
2. Full bench / tests, owner play test, then release 2.0.28 when the owner says publish.
3. In-game menu redesign: as its own module, which also takes a slice out of Engine Fix.
4. Performance split (still not started).

## 4-core CPU question (report #307)
The player is CPU bound, not GPU bound: 49 fps avg, 27 fps 1% low, GPU wait 5% of the frame, 6.3 of 8 threads busy.
Named threads: Scheduler0 74%, [App]Game 68%, dispatcher 51%. The other ~3.7 threads aren't broken down in the report.
Worker code is about 98-100% mapped (`docs/subsystems`). It is memory-latency bound real work (`research/worker-jobs-opt.md`).
Not built yet: param-table memo PL (~0.1 core), SH, OP.
No code is needed to get his profile. 2.0.27 already has the profiler:
`[Profiler] SP=1, IntervalUs=5000, Focus=1, ThreadState=1`, then read `Nioh3EngineFix.log`. A message for him was given in chat.
Under Wine there are no thread wait states. The profiler's cost on Wine is not measured.

## Open offers the owner hasn't answered
- Same icon for the Setup exe and Nioh3Updater (PyInstaller default icon now). The owner said "nvm it's cool".
- Rename the in-game Outfits tab to "Modded Outfits". Put Engine Fix above Side Mods. Auto-resolve the F7 conflict.
- Skill Mod v1.9 -> v2.2 (zip in Downloads; back up v1.9 first).
- Switch the phone bridge to Opus 5.6: the bridge uses the alias "opus"
  (`agent-bridge/deploy/claude_vscode_daemon.py:40`, env `UO_CLAUDE_DIRECT_MODEL`). Run `claude update`, between turns.

## Tools I used
- Offline Forge pictures: `out/Nioh3ModForge.exe --root <game> --settings <tmp> --shot x.png [--tab ...] [--expand]
  [--open <groupkey>] [--filter on|off|attention] [--details <file>] [--categories] [--search t]`.
- Install on the PC and take a picture: `C:\uo-build\tmp\inst.ps1`. Live menus: `C:\uo-build\tmp\live.ps1`
  (finds the window by title, because a tooltip can be the process's "main window").
- Discord: webhook in `D:/uo-scratch/outfitbody/webhook.txt`. Post only when asked. Never post pictures with paths or Steam IDs.

## Bug for later: an old updater lock blocks every update (found 24 Dec, not fixed)
- Seen: Mod Forge's automatic update at 18:51 failed with "File exists: .nioh3-updater.lock". The lock was from 17 December (PID 42372). The two
  Nioh3Updater.exe processes then stayed, with no window anyone could see, for as long as they were left alone.
- Cause, `tools/updater/updater.py`: `locked()` creates the file with O_EXCL and never looks at the PID in it, so a lock left behind by an updater that was
  killed blocks for good. After the error `main()` calls `pause()` ("Press a key to close."), which waits for a key nobody can press.
- Side effects: `.forge-run-updater.cmd` waits for the updater, and tools that want the mods' processes closed refuse to run.
- Wanted: a lock whose PID is gone, or belongs to another program, is taken over. No waiting for a key when Mod Forge started the updater; Mod Forge shows
  the error from nioh3-update-result.json. Tests: old lock with a dead PID, with a PID used by another program, and with a live updater.
- Also to decide: the automatic update replaces a test build with the public version without asking.
