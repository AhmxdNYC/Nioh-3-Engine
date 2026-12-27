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
py -I tools\arch\arch.py approvals           what waits for the user's yes, and every yes a commit says it has; --json; --drop-gone
py -I tools\arch\arch.py snapshot            old versions beside today's: list, show NAME, compare A B, make; --json
py -I tools\arch\arch.py ui                  the same as a window; or double-click tools\arch\arch-ui.cmd (arch-ui.sh)
```

The window opens on "Full map": every module of this checkout and every link between them, as it is now. It follows each save.

- Undeclared links are red and lie on top. A link that is not in your last commit has a wide glow and the word "new" on it.
- A red ring around a module: a problem that no line can show, because it is inside Engine Fix or the link has only one end.
- Pick a module: its links stay bright, the rest fades, and the panel lists them, problems first. A link there opens its code; "Open its
  page" goes to "One module". Esc closes it.

"Full map", "One module" and "Over time" share a row of views. They change the picture only: the links, the panel and the checks are the same.

- **Layers** (the start): mods on top, the shared tools below them, Core at the bottom. Combos are gold arcs, bad links red. All other links
  are one bar per tool, thicker when more mods use it; point at a module to see its own lines.
- **Combos only**: the mods that work together, with what the player gets written between them; below them the pairs without a combo.
- **Grid**: a mod per row, a tool per column, a coloured cell with the number of links. "Combos" and "Other mods" count mods. A tool has a row of its
  own only while it has a bad or new link to another tool or Core. In "One module" the columns are the kinds of link.
- **Web**: every line at once. In "One module" it is "Lists": what needs it on the left, what it needs on the right.
- "Show" opens the switches: Tools, Core, Only combos and bad links, Names on links. A bad link and a red ring stay whatever is switched off. The choice is kept in a
  browser cookie (`arch_look`), because the page has a new port at every start.
- Click a combo to see what is behind it.

"Mod to mod" has the pairs of mods that use each other, problems first, then the declared combos with what they give the player, then
pairs linked without a combo. Tools (`Tool=1` in the manifest), menu pages, Core and shared code are not in it; "Full map" and "All links"
have everything. Engine Fix's extra DLLs count as Engine Fix. The goal is that only declared combos are left there. Its second line counts the links from mod to mod; point at it to see every pair. "One module" has one
module with its neighbours, and what happens when it is off.

"Live" shows who works on what, in every checkout of this repo: a card per worker with its state, what it does now, the modules and the changed files. Under
it are the tests it runs. "Full map", "Mod to mod" and "One module" in it show the same on a map; the marks with the names are on the normal maps too.
Closed groups show their problems and active workers on the closed line. What is open is kept in cookies.

- An agent says its name with a file in `.git/arch-pulse` of the main checkout: `worker`, `phase` (editing, building, testing, git), `module`, `worktree`, `detail`
  ("Name: what it does now"), `role` (its goal), `ts`. It counts for a minute after `ts`. Without one, a checkout is shown under its branch.
- Tests come from `.git/arch-pulse/tests`, one file per run: `run`, `pid`, `worktree`, `start` and `suites` (`id`, `name`, `script`, `state`, `start`, `end`,
  `exit`). A failed suite stays until it runs again, at most two days. When the process is gone, what was running shows as stopped.
- Builds, and tests without such a file, are read from the process list.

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

States: **undeclared**, **blocked** (from mod to mod, without the owner's yes) and **one end missing** (a reader without a writer) are problems. **Odd** is worth a look: a writer or an export
nobody uses, a stale entry. **Target unknown** is a name only the running game knows: one line per helper, with the modules that build it and every place; it is listed, never dropped.
**Offered to others** is an export or a service no mod of ours uses, whose declaration says why it is there: `// offered to others: <what for>` behind it (for a
service: behind the line of its ABI header that gives the name). It is no leave to use it: a mod of ours that does needs its declaration as always.

A name that does not stand at the call is followed to where it comes from: constants, macros, tables, struct members, the arguments of every caller, default
arguments, texts put together from pieces, lambdas and out arguments. A mod asking for its own switch is no link. A hook's address is followed the same way, and through the
generated tables: a site's name, a script function's name and a byte pattern all become the address on the known game version.

A `Combo=` is a bonus for the player, never a way to make a warning go away. When a mod really needs something from another one, that
something belongs in a tool.

## From mod to mod

A link from one mod to another needs the project owner's yes, also when it is declared. That holds for every kind in the table: a ctx key, a
service, an export, a DLL lookup, a switch, a page, a `Combo=` line. `file` and `source` are refused with or without a yes. A link to a tool or to Core needs no yes.

It is there because declaring was not enough. In December 2026 a new Enemy AI read three keys of Training (`6c9db5b76`). The keys were in a shared
header, so the link counted as declared: a note, 0 problems, committed and built.

The yes is an entry in `tools/arch/mod_links.json`:

```
{"from": "Roguelike", "to": "Weather", "kind": "service", "name": "weather", "date": "2026-12-25", "words": "<what the owner said>"}
```

- One entry is one link: kind, both ends and name, compared letter for letter. There are no wildcards. A `*` or `#` in a name is what the scan prints
  for a part it cannot know. A combo has two entries or more: its `Combo=` line and what the code uses.
- `check` prints the entry of a blocked link, ready but for the date and the words. The commit with the entry needs `User-approved:` too.
- When a link goes, its entry goes: an entry without its link fails `check` and the commit, not the build. `approvals --drop-gone` deletes such entries. Taking one out needs no yes.
- `not_yet_decided` holds the links from before this rule. Nobody approved them. An addition to it is refused like an approval without a yes. After a yes, move the entry to `approved` with date and words.
- Without the file, or with one that cannot be read, every link from mod to mod is blocked. An older commit without the file is not judged by it.
- Every check prints one line with the number of these links, how many are blocked, approved and undecided, and which mods they join, also when nothing is wrong.

What gets past it: a lookup whose target is only known at run time (the line counts them), two mods at one game address (listed as `hook`), and a mod that calls itself
a tool with `Tool=1`. One mod can also leave a value in a tool that only one other mod reads; the scan sees two links to a tool.

**A text file cannot prove who typed it**, no more than the commit message can. Whoever can commit can write an entry with words nobody said. What the file does is make every
yes one line that the owner can read. A real check needs an account that the contributor does not have. GitHub can do that; it is not set up:

- A `.github/CODEOWNERS` file that names the owner for `/tools/arch/`, `/tools/hooks/`, `/tools/build_link_check.py`, `/mod/shared/link_check.bat` and `/.github/`, and
  [Require review from Code Owners](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/about-code-owners)
  on `main`. A pull request that touches one of these files then waits for the owner's approval in the browser. GitHub reads the CODEOWNERS of the branch that is
  merged into, so a pull request cannot remove itself from the rule.
- A workflow that runs `arch.py check` as a required check, because hooks only run in a clone that installed them.
- It helps only where changes come as pull requests and contributors cannot push to `main`. It proves nothing about an AI that works with the owner's own account.

## What "new" means

New is always a comparison with git; there is no stored baseline for it. A link is its kind, both ends and its
name, so moving code is not new and losing a declaration is.

- `check`, `diff`, the guards and the window compare with where this branch left the main branch: `origin/HEAD`, `origin/main`,
  `main`, `master`, the first that shares history; then the upstream branch, then the newest `v*` tag. Name another one with
  `--base ref` or `ARCH_BASE`.
- `watch` and the red bar in the window compare with your last commit.
- The pre-commit hook compares what is staged with `HEAD`, and refuses a commit while any link has a problem, new or not. A fix
  can be committed when it leaves none. During a merge it also compares with every branch being merged, to say which problems are new.
- Building one mod asks too: the first line of every `build.bat` calls `mod/shared/link_check.bat` (`tools/build_link_check.py`). It refuses the
  build, in the same words, while that mod or shared code has a problem. The answer is kept in `build/link_check` until a file under `mod/` or the
  check changes. `tools/gen_mods.py --write` puts the line into a new mod's `build.bat`; `build:link_check` reports one without it.
- `fastrel` compares with its own `--base` and prints the added links and the number of older problems in its summary, also when everything passes. Its `guard:arch` job
  is a plain `check`: it fails on every problem, whenever it was added.

## When the user has to be asked

A message that starts with `STOP: ASK THE USER` is a decision for the user, not for an agent. It names what to ask.

| What | Where it is refused | What gets it through |
|---|---|---|
| a new undeclared link between modules | building the mod, pre-commit hook, `guard:arch`; `check`, `watch` and the window show it | take the link out (no question), or ask and then declare it |
| a link from one mod to another without an entry in `mod_links.json` | building the mod, pre-commit hook, `guard:arch` | a shared tool instead (no question), or the owner's yes: the entry and the line in the commit message |
| a new entry in `mod_links.json` | commit-msg hook, `guard:ask_user` | the user's yes in the commit message |
| a new `Combo=` between two mods, on either manifest | commit-msg hook, `guard:ask_user` | the user's yes in the commit message |
| any change to what stops undeclared links | commit-msg hook, `guard:ask_user` | the user's yes in the commit message |
| a git hook of this clone that is missing, old or changed | both hooks, `guard:ask_user` | `sh tools/hooks/install.sh`, after asking |

`Uses=` on a tool (`Tool=1`) needs no question, and an undeclared link to a tool has no STOP text: its `Fix:` says to add `Uses=`.

What counts as "what stops undeclared links" is the `GUARD` pattern in `archlib/ask.py`: `tools/arch`, `tools/hooks`, everything in
`tools/fastrel/tests`, `fastrel.py`, `quarantine.json`, the mod matrix, `abi_lock.py`, `check_fixed_rvas.py`, `feature_deps.json`,
the check in every mod build (`build_link_check.py`, its test, `gen_build_calls.py`, `mod/shared/link_check.bat`), every data file with
"allow" in its name, and the `guard:`, `matrix:` and `build:link_check` suites in `suites.json`. Any change counts, a stricter one too: the
tool does not guess what is weaker. There is no list of exceptions.

The yes is one line of its own in the message of the commit that makes the change:

```
User-approved: <what the user said>
```

- `approvals` (`guard:ask_user` in a test run) reads the commits since the base again, so `--no-verify` does not hide one. It also fails
  on such a change that is not committed yet. For a commit that is already in, a later commit can carry the yes and name it:
  `User-approved: <commit, 9 characters>: <what the user said>`.
- A merge answers only for what is in none of its parents.
- The rule starts with the commit that added `archlib/ask.py`. A commit on a branch that does not have that file yet is not checked.
- The hook runs the copy of `ask.py` in `HEAD`, so an edit to the check does not decide about itself.
- A check that crashes refuses the commit and says that it crashed, not that it found something. The STOP text is above it only when scripts
  were changed since `HEAD`.
- The hooks carry a version number: raise it in both files with every change. A newer hook than the branch has is fine, because one
  clone's hooks serve all its worktrees.

**This cannot prove that the user said it.** Whoever makes the commit writes the line. That is why the window's Protection tab lists every
such line, for the user to read. Someone who changes the check and the test run together can also switch both off; the changed files are in
git, and nothing else in the repo would tell.

## What protects the code

`checks` and the tab "Protection" list every automatic check: what it protects, when it runs (while typing, on commit, in a test run),
its last result, and what only a real game run can show. There is no list of checks in the tool. It is read from:

- `tools/fastrel/suites.json`: every suite needs a `protects` line, one plain sentence, right below its `id`; `test_arch.py` fails without
  it. The group follows from the id (`GROUPS` in `archlib/checks.py`); `"group": "<key>"` in the suite picks another. `_only_in_game` holds
  the "not protected" list, `build_shards._protects` the texts of checks that only run inside a build.
- every `build.bat` under `mod/`: its row and the number of its tests come by themselves.
- the comments at the top of `tools/hooks/pre-commit` and `commit-msg`, and the `detail` of the watch task in `.vscode/tasks.json`.

Results come from `build/fastrel/last.json`, which every fastrel run in this checkout writes: the newest run and the newest full run,
each with its time, commit and jobs. The tab says so when there is no full run, or when it is for an older commit or changed files. A row
shows the newest result of the two. A check that ran inside a build shows "found a problem" when it did, also when the build only warns.

## Old versions

`snapshot` and the tab "Over time" show the architecture of earlier versions beside today's, with the pictures of "Full map" and the
same numbers. `tools/arch/snapshots/refs.json` says which commits, how each was picked and what it cannot tell. `snapshot make` reads each
commit from git and writes `<id>.json`; nothing in those files is typed by hand. Run it again after the engine learned something new.
To add a version, add an entry and run `snapshot make <id>`. "Now" has no file: it is measured from the working tree.

- DLLs are what the build scripts make. Only source that a build script compiles counts, with what it includes: v2.0.28 still holds
  old copies of moved files, and they are in no DLL.
- "Links between modules" counts a link once (kind, both ends, name). Manifest lines, guard notes and edges inside Engine Fix are not in it.
- Before there was a check for declarations, no link could be declared: the number of undeclared links is "not known", never 0.
- A module is the same one in two versions when it makes the DLL of the same name.
- Lines count hand-written and generated source alike, tests left out; "biggest file" leaves out tables, generated and third-party files.

## What it cannot see

Addresses worked out from other game code or objects at run time, names read from files or from the game (both listed as target unknown), byte patches in generated tables, and which `#if` branch is compiled, except build switches one module's `build.bat` sets.

## How it is built

`archlib/engine.py` is the only link engine. It runs the guards' own code (`test_links.py`, `test_isolation.py`, `fastrel.py`,
`clinc.py`) on a file tree held in memory: the working tree, the staged files or a commit. The guards call it for their last lines. Module facts come
from `owners.json` and the manifests; there is no list of modules in it. `cscan.py` reads the C and C++ text, `where.py` finds the address a hook gets, `report.py` holds every
message, `modlinks.py` the links from mod to mod and their list, `live.py` the watching, `activity.py` who works on what, `server.py` and `ui.html` the window. The window answers on 127.0.0.1 only, needs the random token in
its address, writes nothing, and can only open files of the repo. `ARCH_EDITOR="subl {file}:{line}"` picks another editor, `ARCH_NOTIFY=0`
turns desktop notifications off.

Tests: `py -I tools\arch\tests\test_arch.py` (`-k part-of-a-name` for some, `-v` for the time of each). They run in 6 processes; `-j 1` runs them in one. The page itself is
tested in Edge or Chrome without a window; that test is skipped where neither is installed. Mark a
test that measures time with `@alone`.
