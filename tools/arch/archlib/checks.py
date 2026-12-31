"""checks.py - everything that stops a change from breaking the code, for `arch.py checks` and the window's Protection tab.

There is no list of checks here. The rows come from tools/fastrel/suites.json (what each suite protects stands beside it), every
module's build.bat, tools/hooks/pre-commit and .vscode/tasks.json; the results from build/fastrel/last.json, which fastrel.py writes."""
import json
import re
import time
from pathlib import Path

from . import ask
from .report import plural
from .tree import GitError, git

GROUPS = {  # key: (heading, what an id has to look like). First match wins; "group" beside a suite in suites.json overrules it.
    "links": ("Links between mods", r"^guard:(links|arch|isolation|ask_user)"),
    "patterns": ("Finding game code by byte pattern, on any game version", r"^anybuild:|rvas|_(patterns|sites)$"),
    "contracts": ("Fixed contracts between modules", r"^guard:abi"),
    "alone": ("Mods work with others missing or switched off", r"^matrix:"),
    "golden": ("Engine Fix installs the same things as before", r"golden"),
    "privacy": ("Private data and graphics vendor rules", r"^guard:rules"),
    "packaging": ("Packing and installing", r"^release:"),
    "apps": ("Mod Forge and the updater", r"^(forge|updater)"),
    "units": ("Tests of each module", r""),
}
TYPING, COMMIT, RUN = "while typing", "on commit", "test run"
GOOD = ("PASS", "XPASS")
BADLY = ("FAIL", "TIMEOUT", "BLOCKED")


def group_of(cid, own=""):
    return own if own in GROUPS else next(k for k, (_, rx) in GROUPS.items() if re.search(rx, cid))


def text(root, f):
    p = Path(root) / f
    return p.read_text(encoding="utf-8", errors="replace") if p.is_file() else ""


def table(root, f):
    """a json file, // comments allowed (VS Code's); {} when it is not there"""
    t = re.sub(r"^\s*//.*$", "", text(root, f), flags=re.M)
    return json.loads(t) if t.strip() else {}


def inside(root, f):
    """may this file be shown? Only one that is really in the repo"""
    p = (Path(root) / f).resolve()
    return p.is_file() and Path(root).resolve() in p.parents


def title_of(root, folder):
    for name in ("manifest.ini", "manifest.hold.ini"):
        t = text(root, f"{folder}/{name}")
        for key in ("DisplayName", "Name"):
            m = re.search(rf"^{key}=(.+)$", t, re.M)
            if m:
                return m.group(1).strip()
    return folder.rsplit("/", 1)[-1]


def modules(root):
    """{fastrel's module name: folder}: every mod/*/build.bat and mod/tools/*/build.bat"""
    r = Path(root)
    out = {b.parent.name: f"mod/{b.parent.name}" for b in sorted(r.glob("mod/*/build.bat"))}
    out.update({f"tools/{b.parent.name}": f"mod/tools/{b.parent.name}" for b in sorted(r.glob("mod/tools/*/build.bat"))})
    return out


def build_tests(root, folder):
    """the test files a build.bat names, without its rem lines"""
    t = re.sub(r"^\s*(?:rem\b|::).*$", "", text(root, f"{folder}/build.bat"), flags=re.M | re.I)
    return sorted({m.group(1) for m in re.finditer(r"([\w-]*tests?[\\/][\w\\/-]+\.(?:py|cpp|c))\b", t, re.I)}, key=str.lower)


def script_of(suite):
    """(repo path of the script a suite runs, or "")"""
    cwd = suite.get("cwd", "")
    for a in suite.get("cmd", []):
        m = re.search(r"[\w./\\-]+\.(?:py|ps1|c)\b", a)
        if m:
            return (cwd + "/" if cwd else "") + m.group(0).replace("\\", "/")
    if "unittest" in suite.get("cmd", []) and cwd:
        return f"{cwd}/{suite['cmd'][-1]}.py"
    return ""


def hook_checks(root, hook="pre-commit"):
    """[(name, text, line)] of the comment block of a hook in tools/hooks: it says what each check of the hook refuses"""
    out = []
    for n, ln in enumerate(text(root, "tools/hooks/" + hook).splitlines(), 1):
        m = re.match(r"#   (\w+)\s+(\S.*)", ln)
        if m:
            out.append([m.group(1), m.group(2), n])
        elif out and re.match(r"#\s{6,}\S", ln):
            out[-1][1] += " " + ln[1:].strip()
        elif out:
            break
    return out


def hook_state(root):
    try:
        bad = ask.installed_hooks(root)
        here = (Path(root) / git(root, "rev-parse", "--git-path", "hooks/pre-commit").strip()).is_file()
    except (GitError, ask.NoGit):
        return "no git here"
    if not here:
        return "not installed in this clone: run sh tools/hooks/install.sh"
    if bad:
        return "NOT WHOLE, " + "; ".join(x["what"].split(": ", 1)[1] for x in bad) + ": run sh tools/hooks/install.sh"
    return "installed"


def rows(root):
    """[{id, group, protects, when: [...], note, file, line, tests, jobs}] without results. jobs: the names its result can have in a run"""
    root = Path(root)
    suites = table(root, "tools/fastrel/suites.json")
    mods = modules(root)
    hook, tasks = text(root, "tools/hooks/pre-commit"), table(root, ".vscode/tasks.json").get("tasks", [])
    shards = {k: v for k, v in suites.get("build_shards", {}).items() if not k.startswith("_")}
    shard_text = suites.get("build_shards", {}).get("_protects", {})
    lines = text(root, "tools/fastrel/suites.json").splitlines()
    out, used = [], set()

    def line_of(cid):
        return next((n for n, ln in enumerate(lines, 1) if f'"id": "{cid}"' in ln), 1)

    watched = " ".join(" ".join(t.get("args", [])) for t in tasks if "watch" in t.get("args", []))
    for t in tasks:
        if "watch" in t.get("args", []):
            out.append(dict(id="editor: " + t["label"], group="links", protects=t.get("detail", ""), when=[TYPING], note="VS Code task, or arch.py watch in a terminal",
                            file=".vscode/tasks.json", line=1, tests=[], jobs=[]))
    for hook_file, (name, what, n) in [(h, c) for h in ask.HOOKS for c in hook_checks(root, h)]:
        out.append(dict(id="commit: " + name, group="links" if name in ("links", "approval") else "units" if name == "calc" else "privacy",
                        protects="Refuses the commit: " + re.sub(r"\s*\((?:tools|docs)/[^)]*\)", "", what), when=[COMMIT], note="", file="tools/hooks/" + hook_file, line=n, tests=[], jobs=[]))
    for s in suites.get("suites", []):
        cid, script, owner = s["id"], script_of(s), s.get("in_build_of")
        when = [w for w, t in ((TYPING, watched), (COMMIT, hook)) if script and script in t] + [RUN]
        jobs = [cid]
        for args in shards.get(owner, []):
            if script and script.endswith(args[-1].replace("\\", "/")):
                jobs.append(shard_id(owner, args))
                used.add((owner, tuple(args)))
        if owner:
            jobs.append("build:" + owner)
        mod = s.get("module")
        note = "every test run" if s.get("always") else f"when {title_of(root, mods[mod])} changes, and in a full run" if mod in mods else "when files it reads change, and in a full run"
        if s.get("when") == "launcher":
            note = "when Mod Forge changes, and in a full run"
        out.append(dict(id=cid, group=group_of(cid, s.get("group", "")), protects=s.get("protects", ""), when=when, note=note,
                        file=script if inside(root, script) else "tools/fastrel/suites.json", line=1 if inside(root, script) else line_of(cid), tests=[], jobs=jobs))
    for m, checks in shards.items():
        for args in checks:
            if (m, tuple(args)) not in used and m in mods:
                script = next((a for a in args if a.endswith(".py")), "").replace("\\", "/")
                cid = shard_id(m, args)
                out.append(dict(id=cid, group=group_of(cid), protects=shard_text.get(script.rsplit("/", 1)[-1], ""), when=[RUN], note=f"part of the build of {title_of(root, mods[m])}",
                                file=f"{mods[m]}/build.bat", line=1, tests=[], jobs=[cid, "build:" + m]))
    for m, folder in mods.items():
        tests, name = build_tests(root, folder), title_of(root, folder)
        out.append(dict(id="build:" + m, group="units", protects=f"{name} builds and passes the {plural(len(tests), 'test')} in its build." if tests
                        else f"{name} builds. Its build runs no test of its own.", when=[RUN], note=f"when {name} changes, and in a full run",
                        file=f"{folder}/build.bat", line=1, tests=tests, jobs=["build:" + m]))
    return out


def shard_id(mod, args):  # as fastrel.py names the job (test_arch.py holds the two together)
    return f"shard:{mod}:" + re.sub(r"[^\w.-]+", "_", "_".join(a for a in args if a != "-I"))


def last_runs(root):
    try:
        d = json.loads(text(root, "build/fastrel/last.json") or "{}")
    except ValueError:
        d = {}
    return d.get("full"), d.get("last")


def result(row, run):
    """(status, seconds, why) of a row in a run, or None. A check that ran inside a module's build has the build's result"""
    got = {j["id"]: j for j in (run or {}).get("jobs", [])}
    for j in row["jobs"]:
        if j in got:
            g = got[j]
            if j.startswith("shard:") and g["status"] == "PASS":
                if g.get("found") == "SKIP":
                    return "SKIP", g["secs"], "no copy of the game to test against"
                if g.get("found") == "FAIL":  # some steps of a build.bat only warn
                    b = got.get("build:" + j.split(":")[1], {}).get("status", "")
                    return ("FAIL" if b in BADLY else "WARN"), g["secs"], ""
            return g["status"], g["secs"], g.get("why") or (f"ran inside {j}" if j != row["id"] else "")
    return None


def age(root, run):
    """what is different now from what the run tested; "" when nothing is"""
    try:
        head = git(root, "rev-parse", "HEAD").strip()
        dirty = bool(git(root, "status", "--porcelain").strip())
        if head != run["commit"]:
            try:
                n = int(git(root, "rev-list", "--count", f"{run['commit']}..HEAD").strip())
            except GitError:
                n = 0
            return f"It is for an older commit: {plural(n, 'commit')} came after it." if n else "It is for another commit than the one checked out."
        if dirty or run.get("dirty"):
            return "There were uncommitted changes in that run." if run.get("dirty") else "Files were changed since."
    except GitError:
        return "It cannot be compared with the files here: no git."
    return ""


def stamp(run):
    return f"{time.strftime('%Y-%m-%d %H:%M', time.localtime(run['at']))}, commit {run['commit'][:9]}"


def collect(root):
    """everything the CLI and the window show"""
    rs = rows(root)
    full, last = last_runs(root)
    count = dict(passed=0, failed=0, warned=0, skipped=0, none=0)
    for r in rs:
        r["result"] = None
        in_full = result(r, full)
        if RUN in r["when"]:
            s = in_full[0] if in_full else ""
            count["passed" if s in GOOD else "failed" if s in BADLY else "warned" if s == "WARN" else "skipped" if s else "none"] += 1
        for run in (last, full):
            got = result(r, run)
            if got:
                r["result"] = dict(status=got[0], secs=got[1], why=got[2], at=run["at"], commit=run["commit"][:9], ok=got[0] in GOOD, bad=got[0] in BADLY)
                break
    n = sum(RUN in r["when"] for r in rs)
    head = f"{n} checks in a full test run, {len(rs) - n} more while typing and on commit."
    if full:
        extra = [f"{count[k]} {t}" for k, t in (("failed", "failed"), ("warned", "found something but do not stop the build"), ("skipped", "skipped"), ("none", "did not run")) if count[k]]
        state = f"Last full run: {count['passed']} of {n} passed" + (f" ({', '.join(extra)})" if extra else "") + f", {stamp(full)}. " + age(root, full)
    else:
        state = "No full test run in this checkout yet."
    if last and last is not full and (not full or last["at"] > full["at"]):
        bad = sum(j["status"] in BADLY for j in last["jobs"])
        state = state.strip() + f" Newer, only what a change touched: {stamp(last)}, {plural(len(last['jobs']), 'job')}, {bad or 'none'} failed."
    suites = table(root, "tools/fastrel/suites.json")
    return dict(head=head, state=state.strip(), ok=bool(full) and not count["failed"], bad=bool(count["failed"]), count=count, total=n, hook=hook_state(root),
                full=dict(at=full["at"], commit=full["commit"], dirty=full.get("dirty", False), logs=full.get("logs", "")) if full else None,
                groups=[dict(key=k, title=t, rows=[r for r in rs if r["group"] == k]) for k, (t, _) in GROUPS.items()],
                only_in_game=suites.get("_only_in_game", []), not_run=[f"{k}: {v}" for k, v in suites.get("_not_included", {}).items()])


STATUS = {"PASS": "passed", "XPASS": "passed (listed as a known failure)", "FAIL": "FAILED", "TIMEOUT": "FAILED: took too long", "BLOCKED": "did not run: its build failed",
          "SKIP": "skipped", "QUARANTINED": "known failure", "WARN": "found a problem; the build only warns about it"}


def result_text(r):
    x = r["result"]
    if not x:
        return "no result kept" if RUN not in r["when"] else "no run yet"
    return STATUS.get(x["status"], x["status"].lower()) + (f" ({x['why']})" if x["why"] and not x["ok"] else "")
