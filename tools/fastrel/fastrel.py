r"""fastrel.py - build and test only what a change touches, in parallel, with the cross-cutting safety checks always on.

    py -I tools\fastrel\fastrel.py plan  [--base REF] [--full]            # what would run, and why (runs nothing)
    py -I tools\fastrel\fastrel.py run   [--base REF] [--full] [--jobs N] [--logs DIR] [--require-dumps]
                                         [--linux-ci-ref BRANCH [--linux-ci-download DIR]]

Selection (default, "affected"):
  * changed files = git diff BASE...HEAD + the uncommitted working tree (BASE defaults to the newest v* tag);
  * a module is affected when a changed file is in its folder, or in the include closure of a source its build.bat compiles,
    or is another file its build.bat names (tools\*.py, data\*.tsv, ...);
  * mod\shared, mod\common and the mod\*.h at the root are like any source: the modules whose include closure (or clinc
    *.inc.json dependency stamps, when built) contains the file are affected; a header no build includes affects none;
  * the build helpers, this tool, or another unmapped file under mod\ means FULL: every module and every suite;
  * ONE MOD: when every changed file is in the folder of one mod that was there before, only that mod is built and only its tests, the mod mix
    cases it is in and every link check run (one_mod). suites.json "one_mod" names each suite left out, the mods it does read and why no other
    one can change its result; a suite that is not in that table runs. The mod mix gets the unchanged DLLs from a green build of the same
    sources in this or another checkout (built_key); what has none is built. Never for a release, --full or a change in shared code;
  * an affected module runs its build.bat (which is also its test gate) and its extra suites from suites.json.
Always, whatever changed (the cross-cutting checks): every any-build pattern test of every module (inside the build.bat of a
module that is being built, standalone otherwise), the updater unit tests (+ the frozen-exe e2e when dist\Nioh3Updater.exe
exists), the Mod Forge Linux tests, the settings catalog check, the publish guard tests. The Mod Forge build + selftest
(launcher\shrine\build.ps1 -Verify) runs when launcher\shrine changed, or with --full.
--full runs every module and every suite.

Execution: jobs run in parallel (--jobs, default min(4, CPUs/2)); a module's extra suites start after its own build (they
compile against its sources and must not race its build\ folder). The MSVC environment comes from tools\msvc\setup_x64.bat
once (every job gets cl on PATH, so harnesses that expect cl work too). QG_BUILD_NOWAIT=1 is set. Stamps (*.inc.json) whose
inputs point into another checkout are deleted before a build (the copied-build stale-stamp trap); after an EngineFix build
the .asi must contain the MOD_VERSION of src\dllmain.cpp.
Pattern tests that SKIP for lack of dumps are reported as SKIP, never as PASS; --require-dumps makes a skip fail.
tools\fastrel\quarantine.json lists known failures with a reason: a quarantined failure is shown as QUARANTINED on every run
and does not fail it; a quarantined test that passes is shown as XPASS (remove it from the list).
Every suite that runs or is left out has its reason in plain words: "suites" in report.json, last.json and plan --json FILE.
build\fastrel\last.json keeps the last run and the last full run of this checkout; `py -I tools\arch\arch.py checks` reads it. A new
suite needs a "protects" text in suites.json (one plain sentence).
--linux-ci-ref BRANCH starts the native Linux Mod Forge workflow (linux-forge-native.yml) on that already-pushed branch
before the local jobs and waits for it at the end, so it runs in parallel with them. This tool never pushes.
Exit 0 = every non-quarantined job passed. Logs and report.json go to --logs (default build\fastrel\<time>).
"""
import argparse
import fnmatch
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
PY = sys.executable
PUBLIC_REPO = "AhmxdNYC/Nioh-3-Engine-Mod-Forge"

# Any change here can reach every module: run everything. (mod/shared, mod/common and the top-level mod/*.h are NOT here: an
# edit there rebuilds the modules whose include closure or compiler dependency stamps contain it - rule 12, tools/README-tools.md.)
SHARED = ("tools/fastrel/", "tools/anybuild_patterns.py", "tools/check_fixed_rvas.py", "tools/fixed_rvas_allow.txt")
# Read by no module build or test.
NO_MODULE = ("docs/", "research/", "symbols/", "examples/", "re/notes", ".github/", "TODO.md", "README.md", "CONTRIBUTING.md",
             "CREDITS.md", "PUBLIC_EXCLUSIONS.md", "LICENSE", "tools/progress/", "data/local/")
SRC_RX = re.compile(r'([A-Za-z0-9_\-.\\/%~"]+\.(?:c|cpp|asm|rc|py|tsv|json|hlsl|h))\b', re.I)
MENU_SRC = "mod/Nioh3EngineFix/tests/menu_src.ini"
INC_RX = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
ASM_INC_RX = re.compile(r'^\s*include\s+([^\s;]+)', re.M | re.I)
# Mod Forge (tools/fastrel-speed). The Windows exe is rebuilt (+ -Verify selftest) whenever launcher\shrine outside linux\ changed;
# the version bump (ForgeAppVersion) is such a change, and it has to be: Mod Forge offers itself an update when the release tag is
# newer than the ForgeAppVersion inside the exe, so an exe from the previous release can never ship under a new tag.
# The Linux tarball = deterministic tar of launcher\shrine sources + the native binary from linux-forge-native.yml (CI on the public
# repo). The native binary bundles every launcher\shrine\linux module + rules.json + catalog.json. When none of those changed except
# the FORGE_VERSION stamp line (report text only; Linux Mod Forge has no update check), the previous release's tarball is reused
# byte for byte and the CI run is skipped (package.py proves it by rebuilding the tar from this tree + the old native = same sha).
LINUX_NATIVE_INPUTS = ("launcher/shrine/linux/", "launcher/shrine/rules.json", "mod/settings/catalog.json", "launcher/forge-core/default_packs.ini",
                       "launcher/shrine/clash.py", "launcher/shrine/modcoexist.py", ".github/workflows/linux-forge-native.yml")
VERSION_STAMPS = {"launcher/shrine/linux/shrine_report.py": re.compile(r'^(FORGE_VERSION = ")\d+\.\d+\.\d+(")', re.M)}
MANIFEST_VER_RX = re.compile(r'(?m)^([ \t]*Version[ \t]*=[ \t]*)\S+([ \t]*)$')
RUNTIME_ONLY_DATA = ("mod/tools/menu/patchnotes.dat",)
RELEASE_META_EXACT = ("release/VERSION", "release/patch_notes.json", "mod/tools/menu/patchnotes.dat")
RELEASE_META_GLOBS = ("release/notes-v*.md",)
SKIP_RX = re.compile(r"dumps not found|SKIP \(dumps|SKIP: dumps|pattern tests skipped|pattern part skipped|anybuild patterns: dumps", re.I)


def rel(p: Path) -> str:
    try:
        return p.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return ""


def git(*args) -> str:
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout


# ---------------------------------------------------------------- module map
def modules() -> dict:
    """mod/<name>/build.bat -> <name>; tools (mod/tools/<name>/build.bat) -> tools/<name>"""
    out = {b.parent.name: b for b in sorted((ROOT / "mod").glob("*/build.bat"))}
    out.update({"tools/" + b.parent.name: b for b in sorted((ROOT / "mod" / "tools").glob("*/build.bat"))})
    return out


def stamp_inputs(bat: Path) -> set:
    """repo-relative (lower-case) files the compiler really opened for this module: the deps of its clinc *.inc.json stamps
    (mod/shared/clinc.py; only modules built through clinc have them, and only after a build). Inputs outside this checkout
    are ignored (a copied build dir)."""
    root = str(ROOT).lower().replace("/", "\\").rstrip("\\") + "\\"
    out = set()
    for st in list(bat.parent.glob("build/**/*.inc.json")) + list(bat.parent.glob("bin/**/*.inc.json")):
        try:
            deps = json.loads(st.read_text(encoding="utf-8")).get("deps", {})
        except (OSError, ValueError):
            continue
        for p in deps:
            pl = str(p).lower().replace("/", "\\")
            if pl.startswith(root):
                out.add(pl[len(root):].replace("\\", "/"))
    return out


def includes(path: Path, seen: set, extra_dirs) -> None:
    """include closure of a C/C++/asm/rc file (quoted includes only; system headers are not ours)"""
    key = str(path)  # the real case (callers pass resolved paths): rel() has to find it again on a case-sensitive disk
    if key in seen or not path.is_file():
        return
    seen.add(key)
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return
    names = INC_RX.findall(text)
    if path.suffix.lower() == ".asm":
        names += ASM_INC_RX.findall(text)
    if path.suffix.lower() == ".rc":
        names += re.findall(r'"([^"\r\n]+\.[A-Za-z0-9]+)"', text)
    for n in names:
        n = n.strip('<>"').replace("\\\\", "/").replace("\\", "/")
        for base in (path.parent, *extra_dirs):
            q = (base / n)
            if q.is_file():
                includes(q.resolve(), seen, extra_dirs)
                break


def module_inputs(name: str, bat: Path) -> set:
    """repo-relative files a module's build reads: its folder, every file its build.bat and its other .bat files (generators such
    as the menu tool's gen_osd_shaders.bat) name, their include closure"""
    mdir = bat.parent
    own = [p for p in mdir.rglob("*") if p.is_file() and "build" not in p.relative_to(mdir).parts[:1]
           and "bin" not in p.relative_to(mdir).parts[:1]]
    files, seen, toks = set(), set(), []
    for b in [bat] + [p for p in own if p.suffix.lower() == ".bat" and p != bat]:
        text = b.read_text(encoding="utf-8", errors="replace")
        loops = {v: items.split() for v, items in re.findall(r"for\s+%%(\w)\s+in\s+\(([^)]*)\)\s+do", text, re.I)}
        for m in SRC_RX.finditer(text):
            tok = m.group(1).strip('"').replace("%~dp0", "").replace("\\", "/")
            var = re.search(r"%%(\w)", tok)
            if var and var.group(1) in loops:  # for %%f in (main sites ...) do cl ... ..\boss_rematch\%%f.cpp
                toks += [tok.replace("%%" + var.group(1), it) for it in loops[var.group(1)]]
            elif "%" not in tok:
                toks.append(tok)
    for tok in toks:
        for base in (mdir, ROOT / "mod" / "Nioh3Training", ROOT):
            q = base / tok
            if q.is_file():
                files.add(q.resolve())
                break
    extra = (mdir, ROOT / "mod", ROOT / "mod" / "shared")
    if Path(MENU_SRC).name in text:  # its test lines compile with these folders as /I
        extra += tuple(ROOT / d for d in menu_folders())
    for f in files:
        includes(f, seen, extra)
    out = {rel(Path(s)) for s in seen} | {rel(f) for f in files}
    out |= {rel(p) for p in own}
    return {o for o in out if o}


# A release is one commit on the public repo, and the history here does not have that commit: this file says which commit of ours it was made from.
SOURCES = ROOT / "release" / "released_sources.json"  # not beside this tool: a change there rebuilds everything (SHARED)
RELEASE_TAG = re.compile(r"v\d+\.\d+\.\d+")


def in_history(ref: str) -> bool:
    return subprocess.run(["git", "merge-base", "--is-ancestor", ref + "^{commit}", "HEAD"], cwd=ROOT, capture_output=True).returncode == 0


def released_sources() -> dict:
    return json.loads(SOURCES.read_text(encoding="utf-8")) if SOURCES.is_file() else {}


def record_source(tag: str, commit: str = "") -> None:
    """release.py, after publishing: the next release is compared with this commit. To be committed."""
    data = {**released_sources(), tag: commit or git("rev-parse", "HEAD").strip()}
    SOURCES.write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8", newline="\n")


def source_of(base: str) -> str:
    """what to compare with for `base`. A release tag that is not in this history would be compared from where the two histories parted, and
    everything since then would count as changed: its recorded commit is taken, and without one this stops. Other refs stay as they are."""
    if not RELEASE_TAG.fullmatch(base) or in_history(base):
        return base
    commit = released_sources().get(base)
    if commit and in_history(commit):
        return commit
    why = f"the commit recorded for it ({commit[:9]}) is not in it either" if commit else f"{rel(SOURCES) or SOURCES} has no commit for it"
    raise SystemExit(f"STOP: {base} is not in the history of this branch, and {why}. So nobody can say what changed since {base}: add the commit it was "
                     "made from to that file, or give another commit with --base (a release has to have it in the file)")


def changed_files(base: str) -> list:
    names = set(git("diff", "--name-only", f"{base}...HEAD").split())
    for ln in git("status", "--porcelain", "--untracked-files=all").splitlines():
        p = ln[3:].strip().strip('"')
        if " -> " in p:
            p = p.split(" -> ", 1)[1]
        names.add(p)
    return sorted(n.replace("\\", "/") for n in names if n and not n.startswith("tools/msvc/"))


def stamp_only(path: str, old: str, new: str) -> bool:
    """True when old -> new differs only in the version stamp line of path (VERSION_STAMPS), line endings ignored"""
    rx = VERSION_STAMPS.get(path)
    if rx is None or old is None or new is None:
        return False
    norm = lambda t: rx.sub(r"\g<1>X\g<2>", t.replace("\r\n", "\n"))
    return norm(old) == norm(new)


def base_text(base: str, path: str):
    r = subprocess.run(["git", "show", f"{base}:{path}"], cwd=ROOT, capture_output=True)
    return r.stdout.decode("utf-8", "replace") if r.returncode == 0 else None


def work_text(path: str):
    p = ROOT / path
    return p.read_text(encoding="utf-8", errors="replace") if p.is_file() else None


def is_forge_source(f: str) -> bool:
    """a file of the Windows Mod Forge or the library under it"""
    return f.startswith(("launcher/shrine/", "launcher/forge-core/")) and not f.startswith("launcher/shrine/linux/")


def manifest_version_only(path: str, old_text, new_text) -> bool:
    """True when a mod's manifest.ini differs only in its Version= line (runtime text; never needs a C++ rebuild)."""
    if not path.startswith("mod/") or not path.endswith("/manifest.ini") or old_text is None or new_text is None:
        return False
    old, new = old_text(path), new_text(path)
    if old is None or new is None:
        return False
    norm = lambda t: MANIFEST_VER_RX.sub(r"\g<1>X\g<2>", t.replace("\r\n", "\n"))
    return old.replace("\r\n", "\n") != new.replace("\r\n", "\n") and norm(old) == norm(new)


def is_release_meta(path: str, old_text=None, new_text=None) -> bool:
    """Release-bookkeeping files (pack version, notes, runtime patchnotes.dat, manifest Version= bumps) that compile into 0 C++ DLLs."""
    if path in RELEASE_META_EXACT or any(fnmatch.fnmatch(path, g) for g in RELEASE_META_GLOBS):
        return True
    if old_text is not None and new_text is not None:
        if manifest_version_only(path, old_text, new_text):
            return True
        if path in VERSION_STAMPS and stamp_only(path, old_text(path), new_text(path)):
            return True
    return False


def forge_list_input(f: str, old_text, new_text) -> bool:
    """a mod's file that changes the list of our mods inside Mod Forge (release/gen_modules.py --forge-py): ship.ini, or the [Mod] block of
    a manifest; its rows are read from the installed manifest, never from Mod Forge. A Version=-only bump does not change the list."""
    if not f.startswith("mod/") or not f.endswith(("/manifest.ini", "/ship.ini")):
        return False
    if manifest_version_only(f, old_text, new_text):
        return False
    block = lambda t: re.findall(r"(?ms)^\[Mod\]\s*?$(.*?)(?=^\[|\Z)", (t or "").replace("\r\n", "\n"))
    return f.endswith("/ship.ini") or block(old_text(f)) != block(new_text(f))


def forge_plan(changed, full_why="", base="", old_text=None, new_text=None) -> dict:
    """windows: 'rebuild' | 'reuse'; linux: 'rebuild' (needs the Linux CI run) | 'reuse' (previous release's tarball)"""
    old_text = old_text or (lambda p: base_text(base, p))
    new_text = new_text or work_text
    win = [f for f in changed if is_forge_source(f)]
    lin = [f for f in changed if f.startswith(LINUX_NATIVE_INPUTS) or forge_list_input(f, old_text, new_text)]
    stamps = [f for f in lin if f in VERSION_STAMPS and stamp_only(f, old_text(f), new_text(f))]
    real = [f for f in lin if f not in stamps]
    if full_why:
        return dict(windows="rebuild", linux="rebuild", why_windows=full_why, why_linux=full_why, stamps=stamps)
    # Windows Mod Forge: always rebuilt (package.py never reuses a previous release's Nioh3ModForge.exe)
    return dict(windows="rebuild", linux="rebuild" if real else "reuse",
                why_windows=", ".join(win[:4]) or "always rebuilt (a previous Nioh3ModForge.exe is never reused)",
                why_linux=", ".join(real[:4]) or ("only the version stamp in " + ", ".join(stamps) if stamps else "no Linux Mod Forge input changed"),
                stamps=stamps)


def default_base() -> str:
    """the last release before HEAD: a tag in this history, or one whose recorded commit is"""
    near = [t for t, commit in released_sources().items() if in_history(commit)]
    r = subprocess.run(["git", "describe", "--tags", "--abbrev=0", "--match", "v*"], cwd=ROOT, capture_output=True, text=True)
    near += [r.stdout.strip()] if r.returncode == 0 else []
    if not near:
        raise SystemExit("STOP: no release in the history of this branch: say with --base what to compare with")
    return min(near, key=lambda t: int(git("rev-list", "--count", f"{source_of(t)}..HEAD")))


# ---------------------------------------------------------------- jobs
class Job:
    def __init__(self, jid, cmd, cwd=ROOT, after=(), kind="test", est=30, timeout=3600, skipcheck=False, shell=False):
        self.id, self.cmd, self.cwd, self.after, self.kind = jid, cmd, Path(cwd), list(after), kind
        self.est, self.timeout, self.skipcheck, self.shell = est, timeout, skipcheck, shell
        self.status, self.secs, self.tail, self.why = "PENDING", 0.0, "", ""
        self.env = None  # per-job environment (a sharded build gets the py shim first on PATH)


def menu_folders() -> list:
    """repo-relative folders of the in-game menu's sources, menu.cpp's first (mod/Nioh3EngineFix/tests/menu_src.ini)"""
    p = ROOT / MENU_SRC
    lines = p.read_text(encoding="utf-8").splitlines() if p.is_file() else []
    at = dict(l.replace(" ", "").split("=", 1) for l in lines if "=" in l and not l.startswith(";"))
    return [at["menu"], at.get("shared", at["menu"] + "/menu")] if at else []


def load_json(name) -> dict:
    p = HERE / name
    return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}


def shown_name(module: str) -> str:
    """a module as the player knows it"""
    text = work_text(f"mod/{module}/manifest.ini") or ""
    m = re.search(r"(?mi)^[ \t]*DisplayName[ \t]*=[ \t]*(.+?)[ \t]*$", text) or re.search(r"(?mi)^[ \t]*Name[ \t]*=[ \t]*(.+?)[ \t]*$", text)
    name = m[1] if m else {"n3engine": "Core"}.get(module, module.split("/")[-1])
    return f"the {name} tool" if module.startswith("tools/") and not m else name


# ---------------------------------------------------------------- a change inside one mod
SAID_ELSEWHERE = re.compile(r"(?i)^(description|version)\s*=|^combo\s*=\s*\w+\s*\|")  # texts of [Mod]: no list of our mods is made from them


def mod_block(text) -> list:
    """what a manifest says about the mod itself, without its texts"""
    block = "\n".join(re.findall(r"(?ms)^\[Mod\]\s*?$(.*?)(?=^\[|\Z)", (text or "").replace("\r\n", "\n")))
    out = [ln.strip() for ln in block.split("\n") if ln.strip() and ln.strip()[0] not in ";#"]
    return [SAID_ELSEWHERE.match(ln)[0] if SAID_ELSEWHERE.match(ln) else ln for ln in out]


def one_mod(changed, mods, old_text=None, allow_release_meta=False) -> str:
    """the folder below mod/ that holds every changed file, when it is a mod that was there before with the same name, partners and shipped
    files; "" = the usual plan. old_text(path): the text at the base; None = a what-if plan, which has none to compare with.
    With allow_release_meta=True (single-mod releases), pack version/notes/manifest Version=-only bookkeeping files do not disqualify one_mod."""
    relevant = [f for f in changed if not (allow_release_meta and is_release_meta(f, old_text, work_text))]
    if not relevant:
        return ""
    tops = {f.split("/")[1] if f.startswith("mod/") and f.count("/") > 1 else "" for f in relevant}
    x = tops.pop() if len(tops) == 1 else ""
    manifest = f"mod/{x}/manifest.ini"
    if x not in mods or not (ROOT / manifest).is_file() or f"mod/{x}/ship.ini" in relevant:
        return ""
    if old_text and manifest in relevant and mod_block(old_text(manifest)) != mod_block(work_text(manifest)):
        return ""
    return x


def reads_of(entry, touched, changed) -> list:
    """the touched modules a suite of the one_mod table does read: named there, or a rule fits. has:FILE = that file is in their folder,
    says:TEXT = that text is in their manifest, changed:FILE = that file of theirs changed"""
    def fits(rule, m):
        if rule.startswith("has:"):
            return any(ROOT.glob(f"mod/{m}/{rule[4:]}"))
        if rule.startswith("says:"):
            return rule[5:].lower() in (work_text(f"mod/{m}/manifest.ini") or "").lower()
        if rule.startswith("changed:"):
            return any(fnmatch.fnmatch(f, f"mod/{m}/{rule[8:]}") for f in changed)
        return rule == m
    return [m for m in sorted(touched) if any(fits(r, m) for r in entry.get("reads", []))]


def mix_cases(touched) -> list:
    """what run_mod_matrix.py --only gets: every case that takes one of these mods away or switches it, and those that take away what it works with"""
    who = {}
    for p in sorted([*(ROOT / "mod").glob("*/manifest.ini"), *(ROOT / "mod" / "tools").glob("*/manifest.ini")]):
        said = [ln.split("=", 1) for ln in p.read_text(encoding="utf-8-sig").splitlines() if "=" in ln and ln.strip()[:1] not in (";", "#")]
        keys = {}
        for k, v in said:
            keys.setdefault(k.strip().lower(), []).append(v.strip())
        with_ = {n.strip() for k in ("uses", "requires") for v in keys.get(k, []) for n in v.split(",")} | {v.split("|")[0].strip() for v in keys.get("combo", [])}
        who[keys["name"][0]] = (p.parent.relative_to(ROOT / "mod").as_posix(), with_ - {""})
    mine = {n for n, (folder, _) in who.items() if folder in touched}
    near = {o for n in mine for o in who[n][1]} | {n for n, (_, w) in who.items() if w & mine}
    out = sorted(mine)
    for n in sorted((near & set(who)) - mine):
        out += [f"tool:{n}", f"tool-gone:{n}"] if who[n][0].startswith("tools/") else [f"no-dll:{n}", f"gone:{n}", f"off:{n}"]
    return out


# ---- built files of an unchanged module: proved by the content of what they are made from, never by a date
BUILT = "build/fastrel/built.json"
NOT_BUILT_FROM = ("mod/tests/", "tools/arch/", "tools/fastrel/", "tools/hooks/", "tools/triage/", "tools/updater/", "tools/setup/", "tools/testmatrix/")


def tree_state() -> dict:
    """{path: git's hash of its content now} of everything a build can read; line endings do not count"""
    where = ("mod", "tools", "data")
    ids = {}
    for ln in git("ls-files", "-s", "-z", "--", *where).split("\0"):
        if ln:
            meta, path = ln.split("\t", 1)
            ids[path] = meta.split()[1]
    dirty = set((git("diff-files", "--name-only", "-z", "--", *where) + git("ls-files", "-o", "--exclude-standard", "-z", "--", *where)).split("\0")) - {""}
    there = sorted(p for p in dirty if (ROOT / p).is_file())
    for p in dirty - set(there):
        ids.pop(p, None)
    if there:
        r = subprocess.run(["git", "hash-object", "--stdin-paths"], cwd=ROOT, input="\n".join(there), capture_output=True, text=True, encoding="utf-8", check=True)
        ids.update(zip(there, r.stdout.split()))
    shim = ROOT / "tools" / "msvc" / "setup_x64.bat"  # not in git: which compiler
    ids["tools/msvc/setup_x64.bat"] = hashlib.sha256(shim.read_bytes()).hexdigest() if shim.is_file() else ""
    return ids


def _is_test_py(path: str) -> bool:
    """True for Python test scripts (never compiled into C++ DLLs unless explicitly named in a build's own inputs)."""
    if not path.endswith(".py"):
        return False
    name = path.rsplit("/", 1)[-1]
    return "/tests/" in path or name.startswith("test_") or name.endswith("_test.py")


def built_key(m, mods, inputs, state) -> str:
    """of everything module m's build can read: the files found for it (module_inputs), all that is in no module's folder (shared code, tools,
    data), and the whole folder of another module that one of its build scripts names"""
    folder = {n: rel(b.parent) + "/" for n, b in mods.items()}
    words = set()
    for f in inputs:
        if f.endswith((".bat", ".py")) and not _is_test_py(f) and (ROOT / f).is_file():
            words |= set(re.findall(r"\w+", (ROOT / f).read_text(encoding="utf-8", errors="replace")))
    away = tuple(d for n, d in folder.items() if n == m or n.split("/")[-1] not in words)
    mine = [f for f in state if f in inputs or not (f.startswith(away + NOT_BUILT_FROM) or f.endswith(".md") or _is_test_py(f))]
    return hashlib.sha256("\n".join(f"{f} {state[f]}" for f in sorted(mine)).encode()).hexdigest()


def built_files(mods) -> dict:
    """module -> the shipped files its build makes"""
    out = {}
    for src in map(Path, release_sources().values()):
        for m, b in mods.items():
            if b.parent in src.parents and (src.suffix in (".dll", ".asi") or src.relative_to(b.parent).parts[0] in ("build", "bin")):
                out.setdefault(m, set()).add(rel(src))
    return out


def file_sha(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else ""


def read_built(root: Path) -> dict:
    try:
        return json.loads((root / BUILT).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def write_built(new: dict) -> None:
    p = ROOT / BUILT
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_text(json.dumps({**read_built(ROOT), **new}, indent=1), encoding="utf-8")
    os.replace(tmp, p)


def checkouts() -> list:
    """this checkout, then every other one of the repo"""
    all_ = [Path(ln[9:]) for ln in git("worktree", "list", "--porcelain").splitlines() if ln.startswith("worktree ")]
    return [ROOT] + [p for p in all_ if p.resolve() != ROOT]


def find_built(need, mods, inputs) -> dict:
    """{module: the checkout whose built files are made from exactly these sources and are still as they were built}"""
    state, files, out = tree_state(), built_files(mods), {}
    keys = {m: built_key(m, mods, inputs[m], state) for m in need}
    for top in checkouts():
        for m, e in (read_built(top) if len(out) < len(keys) else {}).items():
            if m in keys and m not in out and e.get("key") == keys[m] and set(e["files"]) == files.get(m) and all(file_sha(top / f) == h for f, h in e["files"].items()):
                out[m] = top
    return out


def take_built(found: dict) -> None:
    """copies the files find_built() found in another checkout to this one, and proves the copy"""
    new = {}
    for m, top in found.items():
        if top == ROOT:
            continue
        e = read_built(top).get(m, {"files": {"": "?"}})
        for f, h in e["files"].items():
            data = (top / f).read_bytes() if f and (top / f).is_file() else b""
            if hashlib.sha256(data).hexdigest() != h:
                raise SystemExit(f"{top / f} changed while it was copied; run this again")
            (ROOT / f).parent.mkdir(parents=True, exist_ok=True)
            (ROOT / f).write_bytes(data)
        new[m] = e
    if new:
        write_built(new)


def record_built(jobs, mods, before: dict) -> None:
    """after a run: what each green build was made from. before: tree_state() at the start; a source edited since then proves nothing"""
    state, files, new = tree_state(), built_files(mods), {}
    for j in jobs:
        m = j.id.split(":", 1)[1]
        if j.kind != "build" or j.status != "PASS" or m not in files:
            continue
        inputs = module_inputs(m, mods[m])
        key = built_key(m, mods, inputs, state)
        if key == built_key(m, mods, inputs, before) and all((ROOT / f).is_file() for f in files[m]):
            new[m] = dict(key=key, files={f: file_sha(ROOT / f) for f in sorted(files[m])})
    if new:
        write_built(new)


def plan(base: str, full: bool, files=None, forge=False, release_one_mod=False, old_text=None, new_text=None):
    """forge=True (release.py): the Windows Mod Forge build-verify job is planned, package.py packs that exe.
    release_one_mod=True: single-mod releases keep one_mod isolation (ignoring release/VERSION, notes, patchnotes.dat, and Version=-only manifest bumps)."""
    if files is None:
        base = source_of(base)
    mods = modules()
    suites = load_json("suites.json")
    changed = sorted(f.replace("\\", "/") for f in files) if files is not None else changed_files(base)
    inputs = {m: module_inputs(m, b) for m, b in mods.items()}
    stamps = {m: stamp_inputs(b) for m, b in mods.items()}
    _old = old_text or (None if files is not None else (lambda p: base_text(base, p)))
    _new = new_text or work_text
    affected, reasons, unmapped, full_why = set(), {}, [], ""
    code_changed = []
    for f in changed:
        if f in RUNTIME_ONLY_DATA or (_old is not None and manifest_version_only(f, _old, _new)):
            continue  # runtime shipped text/data only: never compiled into any DLL
        code_changed.append(f)
        hit = [m for m, ins in inputs.items() if f in ins or f.lower() in stamps[m]]
        for m in hit:
            affected.add(m)
            reasons.setdefault(m, []).append(f)
        if f.startswith(SHARED):
            full_why = full_why or f"shared code changed: {f}"
        elif f.startswith("mod/") and not hit:
            if f.startswith(("mod/tests/", "mod/settings/")):
                continue  # watched by suites (rematch bridge tests; the settings catalog check runs every time)
            if f.endswith(".h"):
                unmapped.append(f)  # a header no module build includes cannot change any module
                continue
            full_why = full_why or f"{f} is under mod/ but no module build reads it (unmapped: run everything)"
        elif not hit and not f.startswith(("launcher/", "tools/updater/", "release/", "tools/setup/", "mod/")):
            unmapped.append(f)
    if full:
        full_why = full_why or "--full"
    if full_why:
        affected = set(mods)
    launcher = forge or full_why or any(is_forge_source(f) for f in changed)
    one = "" if full_why or (forge and not release_one_mod) else one_mod(changed, mods, _old, allow_release_meta=release_one_mod)
    says, found = {}, {}
    if one and files is None:
        found = find_built(set(built_files(mods)) - affected, mods, inputs)
    jobs = build_jobs(mods, affected, suites, code_changed, full_why, bool(launcher), one, says, found if one and files is None else None)
    # a what-if plan (files given) has no old text to compare a manifest with
    forge_info = forge_plan(changed, full_why, base, old_text=_old or (lambda p: None), new_text=_new if _old is not None else (lambda p: "[Mod]\n?"))
    return dict(base=base, changed=changed, affected=sorted(affected), reasons=reasons, full=full_why, unmapped=unmapped,
                launcher=bool(launcher), forge=forge_info, one_mod=one, taken={m: str(p) for m, p in sorted(found.items())},
                suites=[dict(id=i, runs=r, why=w) for i, (r, w) in says.items()]), jobs


def unbuilt(mods) -> set:
    """modules with a shipped DLL that was never built in this checkout"""
    out = set()
    for src in map(Path, release_sources().values()):
        if src.suffix in (".dll", ".asi") and not src.is_file():
            out |= {m for m, b in mods.items() if b.parent in src.parents}
    return out


def release_sources() -> dict:
    spec = importlib.util.spec_from_file_location("stage_layout2", ROOT / "release" / "stage_layout2.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m.SOURCES


def why_on(s, affected, changed, full, menu_changed) -> str:
    """why this suite is in the plan, in plain words; "" = it is not"""
    also = [a for a in s.get("also", []) if a in affected]  # its own files are in another module's folder, or it reads that one's sources
    if full:
        return full if isinstance(full, str) and full != "--full" else "everything runs"
    if s.get("module") in affected or also:
        m = s["module"] if s.get("module") in affected else also[0]
        return shown_name(m) + (" changed" if any(f.startswith(f"mod/{m}/") for f in changed) else " uses something that changed")
    hit = [f for f in changed if f.startswith(tuple(s.get("watch", [])))]
    if hit:
        m = next((m for m in sorted(affected, key=len, reverse=True) if hit[0].startswith(f"mod/{m}/")), "")
        return f"{shown_name(m) if m else hit[0]} changed"
    if s.get("menu") and menu_changed:
        return "the in-game menu changed"
    return "every change runs it" if s.get("always") else ""


def why_off(s) -> str:
    if s.get("when") == "launcher":
        return "Mod Forge's code did not change"
    return f"{shown_name(s['module'])} did not change" if s.get("module") else "nothing it tests changed"


def build_jobs(mods, affected, suites, changed, full, launcher, one="", says=None, found=None) -> list:
    """one: the only changed mod (one_mod). says: gets {id: (runs, why)}. found: the unchanged modules whose built files are there or can be
    taken (find_built); None = a DLL that is there counts as built"""
    jobs = []
    says = {} if says is None else says
    est = load_json("estimates.json")
    table = suites.get("one_mod", {}) if one else {}
    # a suite that runs every module's DLL together ("all_built") also needs the ones this checkout never built; they are built for
    # it, not affected: package.py does not pack them
    if any(s.get("all_built") and any(f.startswith(tuple(s["watch"])) for f in changed) for s in suites.get("suites", [])):
        built = set(affected) | (unbuilt(mods) if found is None else set(built_files(mods)) - set(found))
    else:
        built = set(affected)
    for m in sorted(built):
        bat = mods[m]
        why = (shown_name(m) + (" changed" if any(f.startswith(f"mod/{m}/") for f in changed) else " uses something that changed") if not full else why_on({}, affected, changed, full, False)) \
            if m in affected else ("the mod mix needs it, and " + ("it was never built here" if found is None else "no checkout has it built from these sources"))
        says[f"build:{m}"] = (True, why)
        jobs.append(Job(f"build:{m}", ["cmd", "/d", "/c", "call", str(bat)], bat.parent, kind="build",
                        est=est.get(f"build:{m}", 60), timeout=5400, skipcheck=True))
    for m, top in sorted((found or {}).items()):
        says[f"build:{m}"] = (False, "did not change, " + ("it is built here" if top == ROOT else f"its built file comes from {top}"))
    menu = "".join(menu_folders()[:1]) + "/"
    menu_changed = any(f.startswith(menu) for f in changed) or any(menu.startswith(rel(mods[m].parent) + "/") for m in affected)
    for s in suites.get("suites", []):
        owner = s.get("module")
        also = [a for a in s.get("also", []) if a in affected]
        why = why_on(s, affected, changed, full, menu_changed)
        if s.get("when") == "launcher" and not launcher:
            why = ""
        says[s["id"]] = (bool(why), why or why_off(s))
        if not why:
            continue
        # an always-on pattern suite is already part of its module's build.bat gate when that module is being built
        if s.get("in_build_of") and s["in_build_of"] in affected:
            says[s["id"]] = (True, f"as a part of building {shown_name(s['in_build_of'])}")
            continue
        entry, more = table.get(s["id"], {}), []
        if entry.get("why") and not reads_of(entry, set(affected) | {one}, changed):
            says[s["id"]] = (False, entry["why"])
            continue
        for a in entry.get("args", []):
            more += mix_cases(set(affected) | {one}) if a == "{cases}" else [a.replace("{folder}", one)]
        if s.get("needs_file") and not (ROOT / s["needs_file"]).exists():
            j = Job(s["id"], [], kind="test")
            j.status, j.why = "SKIP", f"{s['needs_file']} not built"
            says[s["id"]] = (False, j.why)
            jobs.append(j)
            continue
        cmd = [PY if c == "{py}" else c for c in s["cmd"]] + more
        after = [f"build:{owner}"] if owner in affected and s.get("after_build", True) else []
        after += [f"build:{a}" for a in also]
        after += [f"build:{a}" for a in (sorted(mods) if s.get("all_built") else s.get("after_builds", [])) if a in built]
        jobs.append(Job(s["id"], cmd, ROOT / s.get("cwd", "."), after=after, est=est.get(s["id"], s.get("est", 30)),
                        timeout=s.get("timeout", 1800), skipcheck=s.get("pattern", False), shell=s.get("shell", False)))
    return jobs


# ---------------------------------------------------------------- environment and safety
def msvc_env() -> dict:
    env = dict(os.environ, QG_BUILD_NOWAIT="1", PYTHONUTF8="1", N3_NO_REAL_SEND="1")  # no test may reach the real report site
    # zig cc (test_catalog, the Training / meter unit tests) needs a writable cache: without one every zig build fails. A caller's
    # own ZIG_*_CACHE_DIR wins; else one shared cache under build/ (git-ignored), the same for every job of the run.
    zc = str(ROOT / "build" / "zigcache")
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", zc)
    env.setdefault("ZIG_LOCAL_CACHE_DIR", env["ZIG_GLOBAL_CACHE_DIR"])
    shim = ROOT / "tools" / "msvc" / "setup_x64.bat"
    if not shim.is_file():
        print("note: no tools\\msvc\\setup_x64.bat (docs/BUILDING.md); the Performance DLL builds need it")
        return env
    r = subprocess.run(f'cmd /d /c "call "{shim}" >nul && set"', capture_output=True, text=True, shell=True, env=env)
    if r.returncode:
        raise SystemExit("tools\\msvc\\setup_x64.bat failed: " + r.stdout[-500:] + r.stderr[-500:])
    for ln in r.stdout.splitlines():
        if "=" in ln and not ln.startswith("="):
            k, v = ln.split("=", 1)
            env[k] = v
    return env


def foreign_stamps(mod_dir: Path) -> int:
    """delete *.inc.json stamps that record inputs outside this checkout (copied build dirs), so the step really reruns"""
    root = str(ROOT).lower()
    gone = 0
    for st in list(mod_dir.glob("build/**/*.inc.json")) + list(mod_dir.glob("bin/**/*.inc.json")):
        try:
            d = json.loads(st.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        paths = list(d.get("deps", {})) + list(d.get("outs", {}))
        mods_paths = [p for p in paths if "\\mod\\" in p.lower() or "/mod/" in p.lower()]
        if any(not p.lower().startswith(root) for p in mods_paths):
            st.unlink()
            gone += 1
    return gone


def mod_version() -> str:
    vf = ROOT / "release" / "VERSION"
    if vf.is_file():
        v = vf.read_text(encoding="utf-8", errors="replace").strip()
        if re.fullmatch(r"\d+\.\d+\.\d+", v):
            return v
    m = re.search(r'#define MOD_VERSION "([^"]+)"', (ROOT / "mod/Nioh3EngineFix/src/dllmain.cpp").read_text(encoding="utf-8"))
    return m[1] if m else ""


def check_enginefix_version() -> str:
    asi = ROOT / "mod/Nioh3EngineFix/bin/Nioh3EngineFix.asi"
    m = re.search(r'#define MOD_VERSION "([^"]+)"', (ROOT / "mod/Nioh3EngineFix/src/dllmain.cpp").read_text(encoding="utf-8"))
    v = m[1] if m else mod_version()
    if not asi.is_file():
        return "bin\\Nioh3EngineFix.asi missing"
    data = asi.read_bytes()
    if v.encode() not in data and v.encode("utf-16-le") not in data:
        return f"bin\\Nioh3EngineFix.asi does not contain MOD_VERSION {v} (stale build?)"
    return ""


# ---------------------------------------------------------------- build shards (pyshim.py)
def setup_shards(jobs, logs: Path, env: dict) -> list:
    """for each build job with suites.json build_shards: a shard job per listed py check (started first, in parallel) and
    the build's own env with the py shim first on PATH. Returns the new shard jobs (already appended to jobs)."""
    table = {k: v for k, v in load_json("suites.json").get("build_shards", {}).items() if not k.startswith("_")}
    builds = [j for j in jobs if j.kind == "build" and j.id.split(":", 1)[1] in table and j.status == "PENDING"]
    if not builds:
        return []
    realpy = shutil.which("py", path=env.get("PATH"))
    shimdir = logs / "pyshim"
    shimdir.mkdir(parents=True, exist_ok=True)
    exe = shimdir / "py.exe"
    cl = shutil.which("cl", path=env.get("PATH")) or "cl"
    r = subprocess.run([cl, "/nologo", "/O1", "/MT", str(HERE / "pyshim.c"), f"/Fe{exe}", f"/Fo{shimdir}\\"],
                       cwd=shimdir, env=env, capture_output=True, text=True)
    if r.returncode or not exe.is_file() or not realpy:
        print("note: build shards off (no cl or no py launcher): " + (r.stdout + r.stderr)[-300:])
        return []
    est = load_json("estimates.json")
    shards, new = [], []
    for b in builds:
        mod = b.id.split(":", 1)[1]
        for args in table[mod]:
            name = re.sub(r"[^\w.-]+", "_", "_".join(a for a in args if a != "-I"))
            d = logs / "shards" / f"{mod}-{name}"
            if d.exists():
                shutil.rmtree(d)
            d.mkdir(parents=True)
            shards.append(dict(cwd=str(b.cwd), args=args, dir=str(d)))
            jid = shard_id(mod, args)
            j = Job(jid, [PY, "-I", str(HERE / "pyshim.py"), "--run-shard", str(d), str(b.cwd), "--", realpy, *args], b.cwd,
                    est=1000 + est.get(jid, 30), timeout=3600)
            new.append(j)
        b.env = dict(env, PATH=str(shimdir) + os.pathsep + env.get("PATH", ""), FASTREL_SHIM_PY=PY,
                     FASTREL_SHIM_SCRIPT=str(HERE / "pyshim.py"), FASTREL_SHIM_REALPY=realpy,
                     FASTREL_SHARDS=str(logs / "shards.json"))
    (logs / "shards.json").write_text(json.dumps(shards, indent=1), encoding="utf-8")
    jobs.extend(new)
    print(f"build shards: {len(new)} py check(s) of {', '.join(b.id for b in builds)} run in parallel with it (pyshim.py)")
    return new


def finish_shards(jobs) -> None:
    """a shard whose result build.bat never asked for (its build failed first, or build.bat no longer runs that step) must
    not pass silently: its own exit code decides its job"""
    sys.path.insert(0, str(HERE))
    import pyshim
    builds = {j.id: j for j in jobs if j.kind == "build"}
    for j in jobs:
        if not j.id.startswith("shard:"):
            continue
        rc = pyshim.unconsumed(Path(j.cmd[4]))
        if rc is None:
            continue
        b = builds.get("build:" + j.id.split(":")[1])
        if rc != 0:
            j.status, j.why = "FAIL", f"exit {rc} and build.bat never used the result"
        elif b is not None and b.status in ("PASS", "XPASS"):
            j.why = "WARNING: build.bat never asked for this result (remove it from suites.json build_shards?)"
        print(f"{j.status:<11} {j.id} - {j.why or 'not used: its build stopped first'}", flush=True)


# ---------------------------------------------------------------- runner
def run_jobs(jobs, workers, logs: Path, env, quarantine, require_dumps, on_done=None) -> None:
    """on_done(job) is called (from a worker thread) right after each job's status is final"""
    by_id = {j.id: j for j in jobs}
    lock = threading.Lock()
    done = threading.Condition(lock)
    pending = [j for j in jobs if j.status == "PENDING"]

    def ready(j):
        return all(by_id[a].status not in ("PENDING", "RUNNING") for a in j.after if a in by_id)

    def blocked(j):
        return [a for a in j.after if a in by_id and by_id[a].status in ("FAIL", "BLOCKED")]

    def execute(j):
        t0 = time.time()
        log = logs / (re.sub(r"[^\w.-]+", "_", j.id) + ".log")
        why = ""
        if j.kind == "build":
            n = foreign_stamps(j.cwd)
            if n:
                why = f"deleted {n} stamps from another checkout; "
        try:
            with open(log, "w", encoding="utf-8", errors="replace") as fh:
                r = subprocess.run(j.cmd if not j.shell else " ".join(j.cmd), cwd=j.cwd, env=j.env or env, stdout=fh, stdin=subprocess.DEVNULL,
                                   stderr=subprocess.STDOUT, timeout=j.timeout, shell=j.shell)
            rc = r.returncode
        except subprocess.TimeoutExpired:
            rc = -999
        except OSError as e:
            rc = -998
            log.write_text(str(e), encoding="utf-8")
        text = log.read_text(encoding="utf-8", errors="replace")
        j.secs = time.time() - t0
        ask = text.find("STOP: ASK THE USER")  # shown whole: what to ask is in it
        j.tail = "\n".join(text[ask:].strip().splitlines()[:40] if ask >= 0 else text.strip().splitlines()[-6:])
        status = "PASS" if rc == 0 else ("TIMEOUT" if rc == -999 else "FAIL")
        if status == "PASS" and j.id == "build:Nioh3EngineFix":
            bad = check_enginefix_version()
            if bad:
                status, why = "FAIL", why + bad
        if status == "PASS" and j.skipcheck and SKIP_RX.search(text):
            status = "FAIL" if require_dumps else "SKIP"
            why += "pattern checks skipped: no dumps" + (" (--require-dumps)" if require_dumps else "")
        q = quarantine.get(j.id)
        if q and status in ("FAIL", "TIMEOUT"):
            status, why = "QUARANTINED", why + q["reason"]
        elif q and status == "PASS":
            status, why = "XPASS", why + "passes now: remove it from tools/fastrel/quarantine.json"
        j.status, j.why = status, why
        print(f"[{time.strftime('%H:%M:%S')}] {status:<11} {j.id} ({j.secs:.0f} s){' - ' + why if why else ''}", flush=True)
        if on_done:
            on_done(j)

    with ThreadPoolExecutor(max_workers=workers) as ex:
        running = 0

        def finish(fut, j):
            nonlocal running
            with done:
                running -= 1
                done.notify_all()

        with done:
            while pending or running:
                for j in sorted([j for j in pending if ready(j)], key=lambda j: -j.est):
                    if running >= workers:
                        break
                    pending.remove(j)
                    b = blocked(j)
                    if b:
                        j.status, j.why = "BLOCKED", f"needs {', '.join(b)}"
                        print(f"BLOCKED     {j.id} - {j.why}", flush=True)
                        continue
                    j.status = "RUNNING"
                    running += 1
                    fut = ex.submit(execute, j)
                    fut.add_done_callback(lambda f, j=j: finish(f, j))
                if pending or running:
                    done.wait(timeout=1.0)


# ---------------------------------------------------------------- Linux CI
def linux_ci_start(ref: str):
    t0 = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 5))
    subprocess.run(["gh", "workflow", "run", "linux-forge-native.yml", "--ref", ref, "-R", PUBLIC_REPO], check=True)
    for _ in range(30):
        time.sleep(4)
        out = subprocess.run(["gh", "run", "list", "-R", PUBLIC_REPO, "--workflow", "linux-forge-native.yml", "--branch", ref,
                              "--limit", "5", "--json", "databaseId,createdAt"], capture_output=True, text=True).stdout
        runs = [r for r in json.loads(out or "[]") if r["createdAt"] >= t0]
        if runs:
            print(f"Linux CI started: run {runs[0]['databaseId']} on {ref}", flush=True)
            return runs[0]["databaseId"]
    raise SystemExit("Linux CI run did not appear")


def linux_ci_wait(rid, download: str) -> Job:
    j = Job("ci:linux-forge-native", [])
    t0 = time.time()
    r = subprocess.run(["gh", "run", "watch", str(rid), "-R", PUBLIC_REPO, "--exit-status", "--interval", "20"],
                       capture_output=True, text=True)
    j.secs = time.time() - t0
    j.status = "PASS" if r.returncode == 0 else "FAIL"
    if j.status == "PASS" and download:
        d = subprocess.run(["gh", "run", "download", str(rid), "-R", PUBLIC_REPO, "-D", download], capture_output=True, text=True)
        if d.returncode:
            j.status, j.why = "FAIL", "artifact download failed: " + d.stderr.strip()[-200:]
        else:
            j.why = f"artifact in {download}"
    print(f"{j.status:<11} {j.id} (waited {j.secs:.0f} s after the local jobs) {j.why}", flush=True)
    return j


# ---------------------------------------------------------------- main
def show_plan(info, jobs) -> None:
    print(f"base {info['base']}: {len(info['changed'])} changed file(s)")
    if info["full"]:
        print(f"FULL: {info['full']}")
    if info["one_mod"]:
        print(f"ONE MOD: only {shown_name(info['one_mod'])} changed (mod/{info['one_mod']}/)")
    for m in info["affected"]:
        r = info["reasons"].get(m, [])
        print(f"  module {m}" + (f"  <- {', '.join(r[:4])}{' ...' if len(r) > 4 else ''}" if r else ""))
    if info["unmapped"]:
        print("  read by no build or suite: " + ", ".join(info["unmapped"][:8]) + (" ..." if len(info["unmapped"]) > 8 else ""))
    f = info.get("forge")
    if f:
        print(f"Mod Forge Windows exe: {f['windows'].upper()} ({f['why_windows']}); Linux tarball: {f['linux'].upper()}"
              f"{' (Linux CI needed)' if f['linux'] == 'rebuild' else ' (previous release bytes, no Linux CI)'} ({f['why_linux']})")
    says = {s["id"]: s["why"] for s in info["suites"]}
    print(f"{len(jobs)} job(s):")
    for j in jobs:
        after = f" after {', '.join(j.after)}" if len(j.after) < 5 else f" after {len(j.after)} builds"
        print(f"  {j.id:<44} {j.status if j.status != 'PENDING' else ''}{after if j.after else ''} - runs: {says.get(j.id, '')}{(' - ' + j.why) if j.why else ''}")
    off = {}
    for s in info["suites"]:
        if not s["runs"]:
            off.setdefault(s["why"], []).append(s["id"])
    print(f"{sum(map(len, off.values()))} left out:")
    for why, ids in sorted(off.items(), key=lambda x: len(x[1])):
        print(f"  {', '.join(ids[:6])}{f' and {len(ids) - 6} more' if len(ids) > 6 else ''} - skipped: {why}")


def shard_id(mod: str, args) -> str:
    """the job name of one build_shards check of suites.json"""
    return f"shard:{mod}:" + re.sub(r"[^\w.-]+", "_", "_".join(a for a in args if a != "-I"))


def shard_found(j) -> dict:
    """what a build_shards check found itself; its job always passes, because build.bat decides what the result means"""
    if not j.id.startswith("shard:"):
        return {}
    d = Path(j.cmd[4])
    try:
        rc = json.loads((d / "result.json").read_text(encoding="utf-8"))["rc"]
        out = (d / "out.bin").read_bytes().decode("utf-8", "replace")
    except (OSError, ValueError, KeyError):
        return {}
    return dict(found="FAIL" if rc else "SKIP" if SKIP_RX.search(out) else "PASS")


def head_state() -> dict:
    """what a run tested: the commit, and whether files were changed on top of it"""
    return dict(commit=git("rev-parse", "HEAD").strip(), dirty=bool(git("status", "--porcelain").strip()), at=int(time.time()))


def save_last(report: dict, logs: Path) -> None:
    """build/fastrel/last.json: this checkout's last run and its last full run, wherever --logs is (tools/arch: arch.py checks)"""
    p = ROOT / "build" / "fastrel" / "last.json"
    try:
        old = json.loads(p.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        old = {}
    run = {k: report[k] for k in ("commit", "dirty", "at", "base", "full", "wall_s", "jobs", "one_mod", "suites") if k in report}
    run["logs"] = str(logs)
    old["last"] = run
    if run["full"]:
        old["full"] = run
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_text(json.dumps(old, indent=1), encoding="utf-8")
    os.replace(tmp, p)


def show_links(base: str) -> None:
    """the links between modules added since the base, also when everything passed (tools/arch; docs/engineer/ARCH-TOOL.md)"""
    tool = ROOT / "tools" / "arch" / "arch.py"
    if tool.is_file():
        r = subprocess.run([sys.executable, "-I", "-B", str(tool), "diff", base, "--brief"], cwd=ROOT, capture_output=True, text=True,
                           encoding="utf-8", errors="replace")
        print((r.stdout + r.stderr).rstrip())


def main(argv=None) -> int:
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("mode", choices=("plan", "run"))
    a.add_argument("--base", default=None)
    a.add_argument("--full", action="store_true")
    a.add_argument("--files", nargs="*", default=None, help="plan for these changed paths instead of git (what-if)")
    a.add_argument("--json", default=None, metavar="FILE", help="write the plan as data too: what runs, what is left out, each with its reason")
    a.add_argument("--jobs", type=int, default=max(1, min(4, (os.cpu_count() or 2) // 2)))
    a.add_argument("--logs", default=None)
    a.add_argument("--require-dumps", action="store_true")
    a.add_argument("--linux-ci-ref", default=None)
    a.add_argument("--linux-ci-download", default=None)
    a.add_argument("--no-shard", action="store_true", help="run build.bat's slow py checks inside it, one after another")
    o = a.parse_args(argv)
    base = o.base or default_base()
    if o.mode == "run":  # the lists that are made from the mods' folders: nobody edits them by hand
        for g in ("release/gen_modules.py", "tools/gen_our_modules.py"):
            r = subprocess.run([PY, "-I", str(ROOT / g), "--write"], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
            print("".join(f"list made anew, commit it with your change: {ln[8:]}\n" for ln in r.stdout.splitlines() if ln.startswith("updated ")), end="")
            if r.returncode:
                raise SystemExit(r.stdout + r.stderr)
    os.environ["ARCH_BASE"] = base  # the guards name the links added since the same commit as this run
    info, jobs = plan(base, o.full, o.files)
    if o.files is not None and o.mode == "run":
        raise SystemExit("--files is for plan only")
    show_plan(info, jobs)
    if o.json:
        Path(o.json).write_text(json.dumps(info, indent=1), encoding="utf-8")
    if o.mode == "plan":
        return 0
    logs = Path(o.logs) if o.logs else ROOT / "build" / "fastrel" / time.strftime("%Y%m%d-%H%M%S")
    logs.mkdir(parents=True, exist_ok=True)
    quarantine = load_json("quarantine.json").get("jobs", {})
    for jid, q in quarantine.items():
        print(f"quarantine: {jid} - {q['reason']}")
    if o.linux_ci_ref and info["forge"]["linux"] == "reuse":
        print(f"Linux CI not started: the Linux Mod Forge is reused ({info['forge']['why_linux']})")
        o.linux_ci_ref = None
    state = head_state()
    rid = linux_ci_start(o.linux_ci_ref) if o.linux_ci_ref else None
    take_built({m: Path(p) for m, p in info["taken"].items()})
    sources = tree_state()
    env = msvc_env()
    # Tests write fixed file names to the temp folder: two runs at once (two worktrees) would overwrite each other's files.
    tmp = tempfile.mkdtemp(prefix="fastrel-")
    env.update(TEMP=tmp, TMP=tmp)
    if not o.no_shard:
        setup_shards(jobs, logs, env)
    t0 = time.time()
    run_jobs(jobs, o.jobs, logs, env, quarantine, o.require_dumps)
    finish_shards(jobs)
    wall = time.time() - t0
    record_built(jobs, modules(), sources)
    shutil.rmtree(tmp, ignore_errors=True)
    if rid:
        jobs.append(linux_ci_wait(rid, o.linux_ci_download))
    serial = sum(j.secs for j in jobs if not j.id.startswith("ci:"))
    bad = [j for j in jobs if j.status in ("FAIL", "TIMEOUT", "BLOCKED")]
    print("\nSUMMARY")
    for j in sorted(jobs, key=lambda j: j.id):
        print(f"  {j.status:<11} {j.secs:7.0f} s  {j.id}{(' - ' + j.why) if j.why else ''}")
        if j.status in ("FAIL", "TIMEOUT") and j.tail:
            print("      " + j.tail.replace("\n", "\n      "))
    show_links(base)
    print(f"local wall {wall / 60:.1f} min with {o.jobs} workers (serial sum {serial / 60:.1f} min); logs in {logs}")
    report = dict(info, **state, jobs=[dict(id=j.id, status=j.status, secs=round(j.secs, 1), why=j.why, **shard_found(j)) for j in jobs],
                  wall_s=round(wall, 1), serial_s=round(serial, 1), workers=o.jobs)
    (logs / "report.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    save_last(report, logs)
    est = load_json("estimates.json")
    est.update({j.id: round(j.secs) for j in jobs if j.status in ("PASS", "SKIP", "QUARANTINED", "XPASS") and j.secs > 1})
    (logs / "estimates.json").write_text(json.dumps(est, indent=1, sort_keys=True), encoding="utf-8")
    print("FAILED: " + ", ".join(j.id for j in bad) if bad else "ALL PASSED (quarantined failures listed above)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
