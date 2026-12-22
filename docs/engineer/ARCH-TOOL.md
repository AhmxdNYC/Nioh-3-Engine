# The architecture tool

Every module of the suite has to work alone, and may use another one only through a declared link. `tools/arch` lists every link in
the source, says which ones nothing declares, and tells you at once when a new one appears. It needs Python and git, nothing else.

```
py -I tools\arch\arch.py watch               recheck on every save (Linux: python3 -I tools/arch/arch.py ...)
py -I tools\arch\arch.py check               exit 1 when there is a problem
py -I tools\arch\arch.py diff [ref]          links added and removed since ref
py -I tools\arch\arch.py links -m BossRush   every link of one module; -k kind, -s state, --at ref, --json
py -I tools\arch\arch.py links --mods        only links between two mods, by pair, with what each combo gives the player
py -I tools\arch\arch.py explain BossRush    what it needs, what needs it, what happens when it is off
py -I tools\arch\arch.py checks              everything that stops a change from breaking the code, with its last result; --json
py -I tools\arch\arch.py snapshot            old versions beside today's: list, show NAME, compare A B, make; --json
py -I tools\arch\arch.py ui                  the same as a window; or double-click tools\arch\arch-ui.cmd (arch-ui.sh)
```

The window opens on "Mod to mod": the pairs of mods that use each other, problems first, then the declared combos with what they give
the player, then pairs linked without a combo. Tools (`Tool=1` in the manifest), menu pages, Core and shared code are not in it; the map
and "All links" have everything. Engine Fix's extra DLLs count as Engine Fix. The goal is that only declared combos are left there.

In VS Code, "Architecture: watch links" (Terminal, Run Task) puts the warnings in the Problems panel. It starts with the folder
once you allow automatic tasks.

## What counts as a link

| Kind | What is read | Declared when |
|---|---|---|
| dll | a lookup of another module's DLL, and its DLL name in a table or handed to a lookup helper | the user's manifest has `Uses=` (a tool) or either side has `Combo=` (a mod): the rule in `test_links.py` |
| export | an exported name in a string, at every place it is written, also behind a wrapper such as `TrainingExport("...")` | the same rule |
| switch | reading whether another module is switched on (`mod_flag`) | the same rule, or the reader draws that module's page |
| service | a Core service published and used | the same rule |
| ctx | a Core ctx key written and read | the key's name is in a header under `mod/shared` |
| page | a menu page or section published and drawn | the page ABI declares its prefix |
| file | another module's ini, log or data file | never. Only Core's own files may be read by others |
| source | one module's file compiled into another | never. There is no list of exceptions |
| feature | one Engine Fix feature including another's header | `mod/shared/feature_deps.json` lists it |
| hook | two modules patching one game address | always shown as odd |
| object | a named pipe, shared memory, event or mutex written in the code of two modules | the same rule as dll |
| manifest | `Uses=`, `Combo=`, `Requires=` | it names a real module; odd when no code needs it. A module on hold keeps them in `manifest.hold.ini`: same rules, read only while there is no `manifest.ini` |

States: **undeclared** and **one end missing** (a reader without a writer) are problems. **Odd** is worth a look: a writer or an export
nobody uses, a stale entry. **Cannot be resolved** is a name the source does not show; it is listed, never dropped.

A `Combo=` is a bonus for the player, never a way to make a warning go away. When a mod really needs something from another one, that
something belongs in a tool.

## What "new" means

New is always a comparison with git; there is no stored baseline and no way to silence a link. A link is its kind, both ends and its
name, so moving code is not new and losing a declaration is.

- `check`, `diff`, the guards and the window compare with where this branch left the main branch: `origin/HEAD`, `origin/main`,
  `main`, `master`, the first that shares history; then the upstream branch, then the newest `v*` tag. Name another one with
  `--base ref` or `ARCH_BASE`.
- `watch` and the red bar in the window compare with your last commit.
- The pre-commit hook compares what is staged with `HEAD`, and refuses a commit that adds a problem. During a merge
  it also compares with every branch being merged, so only a problem made by joining them is refused.
- `fastrel` compares with its own `--base` and prints the added links and the number of older problems in its summary, also when everything passes. Its `guard:arch` job
  fails on a problem that was added since that base; older ones are counted in its output and still fail a plain `check`.

## What protects the code

`checks` and the tab "Protection" list every automatic check: what it protects, when it runs (while typing, on commit, in a test run),
its last result, and what only a real game run can show. There is no list of checks in the tool. It is read from:

- `tools/fastrel/suites.json`: every suite needs a `protects` line, one plain sentence, right below its `id`; `test_arch.py` fails without
  it. The group follows from the id (`GROUPS` in `archlib/checks.py`); `"group": "<key>"` in the suite picks another. `_only_in_game` holds
  the "not protected" list, `build_shards._protects` the texts of checks that only run inside a build.
- every `build.bat` under `mod/`: its row and the number of its tests come by themselves.
- the comment at the top of `tools/hooks/pre-commit`, and the `detail` of the watch task in `.vscode/tasks.json`.

Results come from `build/fastrel/last.json`, which every fastrel run in this checkout writes: the newest run and the newest full run,
each with its time, commit and jobs. The tab says so when there is no full run, or when it is for an older commit or changed files. A row
shows the newest result of the two. A check that ran inside a build shows "found a problem" when it did, also when the build only warns.

## Old versions

`snapshot` and the tab "Over time" show the architecture of earlier versions beside today's, with the same picture and the same
numbers. `tools/arch/snapshots/refs.json` says which commits, how each was picked and what it cannot tell. `snapshot make` reads each
commit from git and writes `<id>.json`; nothing in those files is typed by hand. Run it again after the engine learned something new.
To add a version, add an entry and run `snapshot make <id>`. "Now" has no file: it is measured from the working tree.

- DLLs are what the build scripts make. Only source that a build script compiles counts, with what it includes: v2.0.28 still holds
  old copies of moved files, and they are in no DLL.
- "Links between modules" counts a link once (kind, both ends, name). Manifest lines, guard notes and edges inside Engine Fix are not in it.
- Before there was a check for declarations, no link could be declared: the number of undeclared links is "not known", never 0.
- A module is the same one in two versions when it makes the DLL of the same name.
- Lines count hand-written and generated source alike, tests left out; "biggest file" leaves out tables, generated and third-party files.

## What it cannot see

Addresses found by pattern or read from a table at run time, names built from run-time values (listed as unresolved where the call is
visible), byte patches in generated tables, and which `#if` branch is compiled, except build switches one module's `build.bat` sets.

## How it is built

`archlib/engine.py` is the only link engine. It runs the guards' own code (`test_links.py`, `test_isolation.py`, `fastrel.py`,
`clinc.py`) on a file tree held in memory: the working tree, the staged files or a commit. The guards call it for their last lines. Module facts come
from `owners.json` and the manifests; there is no list of modules in it. `cscan.py` reads the C and C++ text, `report.py` holds every
message, `live.py` the watching, `server.py` and `ui.html` the window. The window answers on 127.0.0.1 only, needs the random token in
its address, writes nothing, and can only open files of the repo. `ARCH_EDITOR="subl {file}:{line}"` picks another editor, `ARCH_NOTIFY=0`
turns desktop notifications off.

Tests: `py -I tools\arch\tests\test_arch.py` (`-k part-of-a-name` for some, `-v` for the time of each). They run in 6 processes; `-j 1` runs them in one. Mark a
test that measures time with `@alone`.
