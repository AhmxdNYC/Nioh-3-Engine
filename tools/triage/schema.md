# Report index schema (REPORT_INDEX.json + SUMMARY.md)

Every Mod Forge report bundle (Windows and Linux zip, attached to the issue on the private draft release
`report-attachments`) carries two files at the zip root, next to `report.txt`:

- `REPORT_INDEX.json`: machine-readable, described below.
- `SUMMARY.md`: about 100 lines for a human or an AI, made from the same index.
- `logs.tsv`: every log in the zip with its size, mtime and included/trimmed bytes.

The posted snapshot (the JSON `snapshot` that becomes the issue body) begins with the SUMMARY.md text in a
`-- report summary (REPORT_INDEX.json in the logs bundle) --` section, so an issue without its zip still shows the summary.
`report.txt` inside the zip does not have that section, so `report.txt:N` refs point at the same lines as the snapshot text below it.

Builders:
- `launcher/shrine/linux/report_index.py` is the reference implementation. It is pure, stdlib only, and the Linux Forge
  and `tools/triage` both use it.
- `launcher/forge-core/ReportIndex.cs` is the Windows Mod Forge port. `test_report_index.py` checks that its tables match.
- `tools/triage/triage.py` rebuilds the index from raw files for old reports that have none, including in-game (mod menu)
  reports and crash issues.

The rule tables are in `launcher/shrine/linux/area_rules.py`, the one source. `tools/triage/area_rules.py` re-exports it.

## Areas

| id | covers |
|---|---|
| `stream` | Asset streaming / pop-in (FileLinger, StreamAhead, P12, PFG, loader/request stats) |
| `fps` | FPS / stutter / frame pacing / 120 fps timers |
| `load` | Load times, boot, stalls |
| `crash` | Crashes and crash reports |
| `meters` | Style / DPS / Frame meters |
| `rush` | Boss Rush / Boss Rematch / soul core forms |
| `training` | Training, practice, Ki break |
| `outfit` | Outfits / skins / body masks |
| `menu` | Mod menu, settings, input, overlay |
| `update` | Install / update / mod loader / old files |
| `core` | Everything else (Engine Fix core, diagnostics) |

The player picks no topic and nothing is ranked. The index has plain counts (errors, warnings, stalls, crashes) per
area and per mod, sorted by errors, each with line refs. `triage.py --area X` filters to the lines in an area.

## Log line tags

New format, written by `mod/common/mod_base.h` and Core:

```
[HH:MM:SS.mmm] [mod][level][area] TAG: message
```

- `mod`: the lower-case short name (`enginefix`, `training`, `jumpscare`, `core`, ...).
- `level`: one of `err|warn|info|dbg`.
- `area`: one of the ids above.

The parser also accepts older forms:
- `[HH:MM:SS.mmm] TAG: msg`, used by the side mods and EngineFix.
- `HH:MM:SS.mmm [INF|WRN|ERR|DBG] Source: msg`, used by Nioh3Engine.log / Core.
- `[YYYY-MM-DD HH:MM:SS] [info] msg`, used by third-party logs.

Tag groups are read in any order. A level word (aliases are in `LEVEL_ALIASES`) becomes the level, an area id becomes the
area, and the first other group becomes the mod.

Mapping an untagged line:
1. An explicit `[area]` tag wins.
2. Otherwise, the first `TAG_RULES` regex that matches the text after the stamp and tags.
3. Otherwise, for Engine Fix lines only, `ENGINEFIX_WORDS` on the first word (copied from `n3lt_enginefix_words` in
   mod/common/n3logtag.h, which writes the tags; `X*` = prefix).
4. Otherwise, in an in-game snapshot, `SECTION_AREA` for the section the line sits in (`-- loading times --` -> load).
5. Otherwise, `MOD_AREA[owner]`. The owner is the log file's mod, or the `Name:` source in Nioh3Engine.log.
6. Otherwise, `core`.

Not counted as log lines: snapshot section headers (`-- x --`, `===`), bare ini `[Section]` lines, Mod Forge activity
actions (`[LAUNCH_CRASH]` only points at a crash file), crash report bodies (each crash file counts once as a crash),
and a Forge `report.txt` when the same logs ship whole under `logs/`.

Level of an untagged line: an explicit level if present, otherwise the keyword rules in `report_index.keyword_level`.
Error words include error, faulted, exception, crash, ACCESS_VIOLATION and load failed. Warning words include failed,
skipped, not found, missing, STALL, timed out and old .asi. Counters are not problems: `failed 0`, `errors=0`, `0 game error lines`, `dropped 0.0/frame`,
`game error lines 18/19`, lines tagged `stats*`, `CLOCK`, `VFX`, `DXB`, `PCM` or `heartbeat`, all-lower-case table headers,
and crash bookkeeping (`CRASHREPORT: wrote ...`, `CRASHUPLOAD: armed`; the crash counts once through its crash file) unless
the line says failed or error.
`MOD_ALIASES` (mod -> the words players use, e.g. "soul cores") is a name lookup for `triage.py --mod`; it ranks nothing.

## Line references

A reference has the form `<path inside the report>:<line>` or `<path>:<first>-<last>`, with 1-based line numbers,
for example `logs/Mods/Jumpscare/Nioh3Jumpscare.log:120`. Paths are the zip paths: `report.txt`, `logs/...`,
`crashes/...`, `configs/...`, `activity/...`. For an issue rebuilt by triage.py, the paths are `snapshot.txt`,
`events.log` and `crash.txt` (the crash record rendered as crash-report text).

## REPORT_INDEX.json (schema 1)

```jsonc
{
  "schema": 1,
  "made_utc": "2026-12-20T02:19:00Z",
  "via": "modforge | modforge-linux | pad | key | crash | rebuilt",
  "player_text": "first 300 chars of what the player typed",
  "versions": {"mod_pack": "2.0.28", "engine_fix": "2.0.28", "mod_forge": "2.0.28",
               "game_exe_stamp": "6B223E95", "game_version": "3.00.02", "game_up_to_date": true,
               "os": "Microsoft Windows NT 10.0...", "gpu_vendor": "NVIDIA"},
  "area_table": [              // every area, sorted by errors, then crashes, stalls, warnings
    {"area": "crash", "errors": 0, "warnings": 1, "stalls": 0, "crashes": 24, "lines": 40, "first": "file:line"}],
  "mod_table": [               // mods with anything to count, same sort
    {"mod": "EngineFix", "errors": 7, "warnings": 11, "stalls": 0, "crashes": 0, "refs": ["file:line", "... up to 8"]}],
  "mods": {"Jumpscare": {"enabled": true, "loaded": true, "status": "loaded + init (7)",
                         "requires": [{"mod": "Training", "ok": false, "why": "is off"}],
                         "hooks_found": 12, "hooks_missing": 1, "missing": ["FRESH (site fn:...)"],
                         "log": "logs/Mods/Jumpscare/Nioh3Jumpscare.log"}},
  "modules": {"third_party": ["Nioh3Fix.asi", "plugins/Other.dll"],
              "duplicates": [{"module": "Nioh3Engine.asi", "copies": ["Nioh3Engine.asi", "scripts/Nioh3Engine.asi"]}]},
  "loader_copies": {           // null when nothing mentions a copy. Report #303. Sources: the snapshot (else newest crash)
                               // 'loader:' line and its '-- loaded modules --' list, then Nioh3Engine.log of the last run
    "mapped": 3,               // Nioh3Engine.asi copies in the process (loader: line, else the module list)
    "registered": 3,           // copies on the single-instance page; null on a loader before #303
    "active": "F:\\G\\Nioh3Engine.asi",       // the one copy that runs
    "inert": ["F:\\G\\scripts\\Nioh3Engine.asi"],   // copies that loaded nothing ('inert duplicate')
    "unguarded": 0,            // copies mapped without the guard (loader before #303)
    "moved": ["scripts\\Nioh3Engine.asi"],         // 'duplicate X moved to Nioh3-old-asi-backup' (relative to the game folder)
    "copies": ["F:\\G\\Nioh3Engine.asi", "..."],  // paths from the module list, up to 8
    "note": "",                // when unguarded: a copy outside the game folder only runs if its own folder has Common\\Core.dll
    "refs": ["report.txt:12", "logs/Nioh3Engine.log:3"]},
  "areas": {"stream": {"errors": 0, "warnings": 4, "stalls": 0, "crashes": 0, "lines": 900,
                       "refs": ["file:line", "... up to 8"], "stall_refs": [], "crash_refs": [],
                       "top": [{"level": "W", "count": 3, "text": "...", "first": "file:line"}]}},   // every area id is present
  "errors": [                  // deduplicated: numbers, hex and addresses folded; E before W, then by count
    {"level": "E", "area": "crash", "mod": "EngineFix", "text": "...", "count": 7,
     "first": "file:line", "last": "file:line", "files": ["..."]}],
  "error_groups_total": 123,
  "crash": {"count": 24, "latest": {"file": "crashes/...txt", "mtime": "...", "reason": "...", "at": "Nioh3.exe+0x382835"},
            "files": ["..."], "record": {}},           // record = the crash JSON fields (crash issues only)
  "stalls": [{"ref": "file:line", "text": "..."}],
  "settings_changed": [{"setting": "Section.Key", "value": "0", "default": "1", "file": "configs/..."}],
  "area_settings": {"stream": [{"setting": "Perf.FileLinger", "value": "1", "file": "configs/..."}]},  // the area with most errors
  "files": [{"path": "logs/...", "kind": "log|crash|config|snapshot|events|activity|skipped|meta", "mod": "Jumpscare",
             "size": 123456, "mtime": "2026-12-20T02:57:03Z", "lines": 2000, "trimmed_bytes": 0,
             "errors": 1, "warnings": 2, "noisy": [{"tag": "GPUOPT", "lines": 1006, "pct": 61.2}]}],
  "trimmed": {"any": false, "files": [], "note": "why, when anything was cut to fit the upload limit"},
  "where_to_look": [{"ref": "file:a-b", "why": "newest crash report: ..."}]   // at most 16
}
```

Meta a builder may pass to `build_index(sources, meta, defaults)`: `forge_version`, `via`, `made_utc`, `player_text`,
`limit_note`, `tree` (game-relative paths, from tree.tsv, for `modules`), `settings` ({path: {section: {key: value}}})
and `crash` (crash record). `defaults` is {"Section.Key": shipped default}, from `defaults_from_catalog(catalog.json)`.

## Collection rules (bundle)

- Every `*.log`, `*.old.log`, `*.log.old` and `*.skipped.txt` under the game root, `Mods\<mod>\` and `Performance\<mod>\`
  (the whole tree is walked, game data folders excepted). Nothing is read outside the game folder.
- Logs ship in full. Only when the zip would exceed the upload limit (10 MB) are the largest logs cut to head+tail
  (256 KB + 2 MB, then 8 KB + 64 KB, ...). Every cut is listed in `logs.tsv` (`trimmed_bytes`) and in
  `REPORT_INDEX.json` `trimmed`.
- Nioh3-Emergency-Capture.cmd sends the same zip shape (report.txt, logs/, logs.tsv) without an index; triage.py
  rebuilds it. The in-game Report box and the crash uploader have no zip: they read every side mod's own
  `Nioh3<Mod>.log` (mod/tools/reports/src/side_logs_*.h) into their capped text/event sections.
- `logs.tsv` columns: `path` (zip path), `size` (bytes on the PC), `modified_utc`, `included_bytes`, `trimmed_bytes`.
- Privacy: the texts are scrubbed by the Forge (home folder, user/PC names, Steam ids), then `report_index.redact()` runs
  on the index and the summary as well (`\Users\<name>` becomes `<user>`, e-mails become `<email>`, IPv4 addresses become
  `<ip>`). The index never contains user names, home paths, e-mails or IPs.
