r"""run_mod_matrix.py - any mod can be off or missing and nothing else breaks (rules 12 / 13), on the real built files. Not a game test.

    py -I mod\tests\mod_matrix\run_mod_matrix.py [--jobs N] [--only TEXT ...] [--keep] [--list]

Build the modules first (fastrel does): it takes exactly the files a release ships (release/stage_layout2.py SOURCES), stages them
in build\mod_matrix\<case>\ and starts the stand-in game there (mm_game.cpp) inside a closed box (mm_box.cpp: cannot write outside
its folder, no network, no visible window, no helper programs). Every case is its own process with a time limit.

Cases
  all            every mod and Tool present and on. The reference for all others. Run twice: what differs between the two is a failure.
  core alone     only the loader and Core.
  tools only     the loader, Core and the hidden Tools: no mod installed. A Tool rests until a mod uses it, so here it needs to load,
                 publish and answer, not to log or hold what it does for a user.
  no-dll:<Mod>   only that mod's DLL is gone (its manifest, ini and data stay).
  gone:<Mod>     that mod's whole folder is gone (nobody may read another mod's files).
  off:<Mod>      [Mods] <Mod>=0 at start.
  tool:<Tool>    that hidden Tool's DLL is gone.      tool-gone:<Tool>   its whole folder is gone.
  live:<A,B..>   everything present; each named mod is switched off and on again while running, as the Mods page does.

--hold NAME takes in a module that is on hold (manifest.hold.ini, built and tested but in no release list) as if it shipped;
--without NAME leaves a mod out of every case, for a held module that replaces a part of it. Example, the Menu tool in place of Engine
Fix's menu: --hold Menu --without EngineFix. That is a try-out: the run without options is the one that guards a release.

Checked in every case, against "all"
  * the process ends by itself with code 0: no crash, no time-out, the game thread keeps making frames, the exit does not hang;
  * the loader finishes; every other mod loads, its Nioh3Mod_Init returns the same value;
  * every other mod's services, pages, sections and per-frame ticks are there with the same version; each is used once the way its
    host does it (a page is opened and must show rows, a section is counted and read);
  * no page or section shows fewer rows. Two pages change with what is missing and are compared row by row (row_rules.py): Mod Combos loses
    exactly the combos of a mod whose folder is gone, Boss Rush without the Bosses tool has to say so in its title, Start, Run arena and
    in place of its bosses;
  * every mod's start-up gets as far: its log holds at least half of its usual start-up lines (what it says may differ);
  * every [Mods] switch still has the value the player gave it (live: cases aside, they flip it themselves);
  * every module that runs wrote its start line once, with its version and whether it is on, in the log its manifest names (Log=, LogIn=;
    mod/shared/start_line.h). There is no mod without a log;
  * nobody publishes a service that another module already has;
  * no new ERR line, no new fault inside one of our DLLs, no tick switched off by Core;
  * a mod that asked Core for a service that is now gone says so in the log its manifest names: a line of its own, not in "all", that names the Tool or service.
    The loader must also name what is off or missing.
Not proven here: see NOT_PROVEN below (printed on every run).
There is no list of accepted failures. A failure is a bug in a mod, or in this test.
"""
import argparse
import collections
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / "build" / "mod_matrix"
NOT_PROVEN = """NOT proven by this test (no game code in the stand-in game, every byte pattern misses as on an unknown game version):
  - patches and hooks: whether they are found, written, or work together, and what a mod does once they are in;
  - anything drawn: the menu, meters, overlay, loading screens, shaders (nothing is presented);
  - fights, trips, summons, saves, controller input, frame times and real start-up timing;
  - Linux / Proton, and other people's mods."""
# later than the game version the mods know: "a newer game version" for every mod, whatever day this is built
STAMP = 0x6B223E95 + 0x200000


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


RULES = load(HERE / "row_rules.py", "row_rules")
COMBOS = []  # every shipped manifest's combos (row_rules.manifest_combos)
LOGS = {}  # name -> (its log in the game folder, version), from its manifest


def log_of(folder, keys):
    """the log a manifest names, from the game folder (n3manifest.h: Log= default <Dll>.log, LogIn= default the mod's folder)"""
    return ("" if keys.get("login", "").lower() == "root" else folder + "/") + (keys.get("log") or keys["dll"][:-4] + ".log")


def own_lines(name, rel, lines):
    """what this module wrote in its log: the whole file, or its own lines in Core's log. lines = {file: lines}"""
    ls = next((v for f, v in lines.items() if f.lower() == rel.lower()), [])
    return [ln for ln in ls if re.search(rf"\] {name}: ", ln)] if rel.lower() == "nioh3engine.log" else ls


def start_problem(name, rel, version, lines, on):
    """"" when the module wrote its start line there exactly once and it is true"""
    got = [m for ln in own_lines(name, rel, lines) if (m := re.search(rf"(?:^|\s){name} (.+?) started, (on|off)\b", ln))]
    if not got:
        return f"{name} wrote no start line ('{name} {version} started, on') in {rel}, the log its manifest names"
    if len(got) > 1:
        return f"{name} wrote its start line {len(got)} times in {rel}"
    if got[0][1] != version or got[0][2] != ("on" if on else "off"):
        return f"{name}: its start line says '{got[0][1]} {got[0][2]}', its manifest and switch say '{version} {'on' if on else 'off'}'"
    return ""


def mods_and_tools(layout):
    """name -> its DLL in the game folder, from every module's own manifest.ini (release/gen_modules.py)"""
    sources, found = layout.SOURCES, layout.gen_modules.modules()
    mods = {m.name: f"{m.folder}/{m.dll}" for m in found if not m.tool}
    tools = {m.name: f"{m.folder}/{m.dll}" for m in found if m.tool}
    COMBOS[:] = [RULES.manifest_combos((m.src / "manifest.ini").read_text(encoding="utf-8-sig")) for m in found]
    LOGS.update({m.name: (log_of(m.folder, m.keys), m.keys.get("version", "")) for m in found})
    left = {r for r in sources if r.endswith(".dll")} ^ {*mods.values(), *tools.values(), "Common/Core.dll"}
    if left or not mods or not tools:
        sys.exit(f"the manifests and the release file list disagree: {sorted(left)}")
    gone = [f"{r} <- {p}" for r, p in sources.items() if not Path(p).is_file()]
    if gone:
        sys.exit("not built / not shipped (build every module first):\n  " + "\n  ".join(gone))
    return mods, tools


def take_hold(layout, names, sources, mods, tools):
    """a module on hold joins the shipped ones, its manifest under the name the loader reads"""
    held = {layout.gen_modules.mod_keys(p).get("name"): p for d in ("*", "tools/*") for p in (ROOT / "mod").glob(f"{d}/manifest.hold.ini")}
    for n in names:
        if n not in held:
            sys.exit(f"--hold {n}: no such module on hold (there are: {', '.join(sorted(held)) or 'none'})")
        m = layout.gen_modules.read_module(held[n], ROOT)
        if not m.built.is_file():
            sys.exit(f"--hold {n}: not built: {m.built}")
        sources.update({rel: str(src) for rel, src in m.files().items()})
        (tools if m.tool else mods)[n] = f"{m.folder}/{m.dll}"


def leave_out(names, sources, mods, tools):
    for n in names:
        if n not in mods:
            sys.exit(f"--without {n}: no such mod")
        where = mods.pop(n).rsplit("/", 1)[0] + "/"
        for rel in [x for x in sources if x.startswith(where)]:
            del sources[rel]


# ---------------------------------------------------------------- build
def build():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = [HERE / "mm_box.cpp", HERE / "mm_game.cpp"]
    deps = srcs + [Path(__file__), ROOT / "mod/n3engine/src/core_api.h", *(ROOT / "mod/shared/abi").glob("*.h")]
    key = hashlib.sha256(b"".join(p.read_bytes() for p in deps)).hexdigest()
    stamp = OUT / "built.txt"
    if stamp.is_file() and stamp.read_text() == key and (OUT / "mm_box.exe").is_file() and (OUT / "mm_game.exe").is_file():
        return
    stamp.unlink(missing_ok=True)
    shim = ROOT / "tools/msvc/setup_x64.bat"
    lines = ["@echo off"]
    if not shutil.which("cl"):
        lines.append(f'call "{shim}" >nul || exit /b 1')
    for s, libs in ((srcs[0], "kernel32.lib user32.lib advapi32.lib"), (srcs[1], "kernel32.lib user32.lib")):
        lines.append(f'cl /nologo /O1 /MT /EHsc /std:c++17 /W4 /WX /D_CRT_SECURE_NO_WARNINGS "{s}" /Fo"{OUT}\\\\" /Fe"{OUT / (s.stem + ".exe")}" /link {libs} || exit /b 1')
    cmd = OUT / "build.cmd"
    cmd.write_text("\n".join(lines) + "\n")
    r = subprocess.run(["cmd", "/d", "/c", str(cmd)], capture_output=True, text=True, errors="replace")
    if r.returncode:
        sys.exit("the harness did not compile\n" + r.stdout[-4000:] + r.stderr[-2000:])
    exe = OUT / "mm_game.exe"
    b = bytearray(exe.read_bytes())
    pe = int.from_bytes(b[0x3C:0x40], "little")
    b[pe + 8:pe + 12] = STAMP.to_bytes(4, "little")
    exe.write_bytes(b)
    stamp.write_text(key)


# ---------------------------------------------------------------- one case
Case = collections.namedtuple("Case", "name kind who")  # who: the mod / Tool taken away, or the tuple switched live


def stage(case, sources, mods, tools):
    d = OUT / "cases" / re.sub(r"[^\w.-]+", "_", case.name)
    shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True)
    # low integrity, inherited by everything made below: the boxed case may write here and nowhere else
    # (setting the label takes "full control", which an inherited "modify" right does not include)
    for a in (["/grant", f"{os.environ['USERNAME']}:(OI)(CI)F"], ["/setintegritylevel", "(OI)(CI)L"]):
        r = subprocess.run(["icacls", str(d), *a], capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError("icacls: " + r.stdout + r.stderr)
    dll = {**mods, **tools}.get(case.who) if isinstance(case.who, str) else None
    for rel, src in sources.items():
        if case.kind == "core" and rel not in ("Nioh3Engine.asi", "Common/Core.dll"):
            continue
        if case.kind == "tools" and any(rel.startswith(m.rsplit("/", 1)[0] + "/") for m in mods.values()):
            continue
        if case.kind == "no-dll" and rel == dll:
            continue
        if case.kind == "gone" and rel.startswith(dll.rsplit("/", 1)[0] + "/"):
            continue
        t = d / rel
        t.parent.mkdir(parents=True, exist_ok=True)
        if rel.endswith((".dll", ".asi")):
            os.link(src, t)  # the built file itself (the box cannot write to it); no copies on the disk
        else:
            shutil.copyfile(src, t)
    os.link(OUT / "mm_game.exe", d / "Nioh3.exe")
    ini = "[Mods]\n" + "".join(f"{m}={0 if case.kind == 'off' and m == case.who else 1}\n" for m in mods)
    (d / "Nioh3Engine.ini").write_text(ini)
    for h in ("Local", "Roaming", "Temp"):
        (d / "home" / h).mkdir(parents=True)
    return d


Run = collections.namedtuple("Run", "case dir end code ms cpu rep log lines")


def norm(s):
    """a log line without its time and numbers, to tell a new line from a known one"""
    s = re.sub(r"^\[?[\d:. ]+\]?\s*", "", s)
    return re.sub(r"0x[0-9a-fA-F]+|\b[0-9A-F]{6,}\b|\d+", "#", s).strip()


def log_lines(p, d):
    """a log file's lines, with this case's own folder written as <game> (its name says which mod is missing)"""
    t = p.read_text(encoding="utf-8", errors="replace")
    for x in (str(d), d.as_posix()):
        t = re.sub(re.escape(x), "<game>", t, flags=re.I)
    return t.splitlines()


def owner_of_log(rel, mods, tools):
    """which mod writes this log: by the DLL's name, else by the folder"""
    names = {**mods, **tools}
    for n, dll in names.items():
        if rel.rsplit("/", 1)[-1].lower().startswith(dll.rsplit("/", 1)[1][:-4].lower()):
            return n
    return next((n for n, dll in names.items() if rel.startswith(dll.rsplit("/", 1)[0] + "/")), None)


def milestones(a, b):
    """log -> the start-up lines both reference runs have: how far that mod gets"""
    out = {}
    for rel, (n, *_) in ((r[0], r[1:]) for r in a.rep["log"]):
        if rel == "Nioh3Engine.log" or rel not in b.lines:
            continue
        there = {key(ln) for ln in b.lines[rel]}
        ks = list(dict.fromkeys(k for ln in a.lines[rel][:int(n)] if "<game>" not in ln and len(k := key(ln)) > 8 and k in there))
        if ks:
            out[rel] = ks
    return out


def key(ln):
    """mm_game.cpp Key"""
    return re.sub(r"[^g-zG-Z]", "", ln)


def run_case(case, sources, mods, tools, expect, miles={}):
    d = stage(case, sources, mods, tools)
    live = case.who if case.kind == "live" else ()
    (d / "mm_case.txt").write_text("deadline 40000\n" + "".join(f"expect {e}\n" for e in expect) + "".join(f"live {m}\n" for m in live) +
                                   "".join(f"mile {f}\t{k}\n" for f, ks in miles.items() for k in ks), encoding="ascii")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("STEAM", "FASTREL"))}
    env.update(USERPROFILE=str(d / "home"), LOCALAPPDATA=str(d / "home/Local"), APPDATA=str(d / "home/Roaming"),
               TEMP=str(d / "home/Temp"), TMP=str(d / "home/Temp"), N3_NO_REAL_SEND="1")
    limit = 90 + 20 * len(live)
    r = subprocess.run([str(OUT / "mm_box.exe"), str(d / "Nioh3.exe"), str(limit * 1000)], capture_output=True, text=True, env=env,
                       cwd=d, stdin=subprocess.DEVNULL)
    m = re.search(r"end=(\w+) code=(\w+) ms=(\d+)(?: cpu=(\d+))?(.*)", r.stdout)
    cpu = int(m[4] or 0) if m else 0
    end, code, ms = (m[1] + m[5], int(m[2], 16), int(m[3])) if m else ("box: " + r.stdout + r.stderr, -1, 0)
    rep = collections.defaultdict(list)
    f = d / "mm_report.txt"
    for ln in (f.read_text(encoding="utf-8", errors="replace").splitlines() if f.is_file() else []):
        p = ln.split("\t")
        rep[p[0]].append(p[1:])
    eng = d / "Nioh3Engine.log"
    log = log_lines(eng, d) if eng.is_file() else []
    lines = {}  # file -> lines, every log a mod wrote
    for p in d.rglob("*"):
        if p.is_file() and p.suffix.lower() in (".log", ".txt") and p.name not in ("mm_case.txt", "mm_report.txt"):
            lines[p.relative_to(d).as_posix()] = log_lines(p, d)
    return Run(case, d, end, code, ms, cpu, rep, log, lines)


# ---------------------------------------------------------------- what a run shows
def published(run):
    return {m[1]: (m[2], m[3]) for ln in run.log if (m := re.search(r"service '([^']+)' (v\d+) \(\d+ bytes\) published by (\S+)", ln))}


def loaded(run):
    out = {}
    for ln in run.log:
        if m := re.search(r"Loader: (?:tool )?(\w+) loaded(.*)", ln):
            out[m[1]] = m[2].strip()
    return out


def startup(run):
    """Core's log up to the moment the harness began to open pages: later lines are answers to that"""
    return run.log[:int(run.rep["started"][0][0])] if run.rep["started"] else run.log


def ticks(run):
    return collections.Counter((m[1], m[2]) for ln in startup(run) if (m := re.search(r"tick: (.+?) order (-?\d+) -> handle [1-9]", ln)))


def users(run):
    """(service, who holds it) once start-up is over"""
    held = set()
    for ln in startup(run):
        if m := re.search(r"service '([^']+)' (acquired|released) by (\S+) ->", ln):
            (held.add if m[2] == "acquired" else held.discard)((m[1], m[3]))
    return held


CRASH_NOUN = re.compile(r"\bcrash (?:record|report|dump)s?\b", re.I)
PROBLEM = re.compile(r"\b(?:error|exception|fault\w*|fatal|\w*violation|crash\w*|fail\w*|cannot|can't|could\s?n[o']t|missing|refused|not)\b", re.I)


def guessed_from_a_name(f, ln):
    """a mod's own log guesses the level from the words, and "crash" counts as one: a line that only names the crash record is no error.
    Core's log carries the level the caller chose, so there every [err] counts."""
    text = re.sub(r"^\[?[\d:. ]+\]?\s*(?:\[\w+\])*", "", ln)
    return f != "Nioh3Engine.log" and bool(CRASH_NOUN.search(text)) and not PROBLEM.search(CRASH_NOUN.sub("", text))


def check_level_rule():
    armed = "[01:33:30.478] [enginefix][err][crash] PERFSNAP: armed (last 10 s fps / 1% low / CPU-GPU bound in every report and crash record)"
    own = "Performance/EngineFix/Nioh3EngineFix.log"
    assert guessed_from_a_name(own, armed) and not guessed_from_a_name("Nioh3Engine.log", armed)
    for bad in ("the game crashed", "could not write the crash record", "crash report: write failed", "crash in Nioh3EngineFix.dll", "error 5"):
        assert not guessed_from_a_name(own, "[01:33:30.478] [enginefix][err][crash] " + bad), bad


def errors(run):
    out = {}
    for f, ls in run.lines.items():
        for ln in ls:
            if re.search(r"\[err\]", ln, re.I) and not guessed_from_a_name(f, ln) or re.search(r"\bfaulted\b|unhandled exception", ln, re.I):
                out.setdefault((f, norm(ln)), ln)
    return out


def faults(run):
    return collections.Counter({(r[0], r[1], r[2]): 1 for r in run.rep["fault"]})


def probes(run, phase=""):
    """service / page / section -> its probe result in that phase"""
    out = {}
    for r in run.rep["svc"]:
        if r[0] == phase:
            out[r[1]] = r[2]
    for k in ("page", "section"):
        for r in run.rep[k]:
            if r[0] == phase and r[3] != "0":
                out[r[1]] = f"does not answer (code {r[3]})"
    return out


def shown_rows(run, phase=""):
    out = collections.defaultdict(list)
    for r in run.rep["row"]:
        if r[0] == phase:
            out[r[1]].append(r[3].split("|")[0])
    return out


def rows(run, phase=""):
    return collections.defaultdict(list, {s: [norm(x) for x in v] for s, v in shown_rows(run, phase).items()})


def owner_dll(name, mods, tools):
    return {**mods, **tools}[name].rsplit("/", 1)[1]


def check(run, base, base2, mods, tools, shipped):
    """the list of what broke, each by name"""
    c, bad = run.case, []
    if run.end != "exit" or run.code != 0:
        last = " / ".join("\t".join([k] + v[-1]) for k, v in run.rep.items() if k in ("fatal", "loader"))
        bad.append(f"the process {'crashed or failed' if run.end == 'exit' else run.end} (code 0x{run.code:08X} after {run.ms} ms) {last}")
    late = []
    for h in run.rep["late"]:
        if c.who == "Menu" and any(p in h[0] for p in RULES.MENU_PAGES):
            continue  # it never comes without that tool
        late.append(f"never seen in Core's log: {h[0]}")
    for h in run.rep["stopped"]:
        late.append(f"{owner_of_log(h[0], mods, tools)}: its start-up stopped early, less than half of its usual lines are in {h[0]}")
    for h in run.rep["hang"]:
        bad.append(f"the game thread stopped {h[0]}: {h[1]}")
    if not run.rep["end"] or run.rep["end"][0] != ["0"] or not run.rep["loader"] or run.rep["loader"][0][0] != "done":
        bad.append("the run did not finish its checks")
    if not run.rep["exiting"] and not bad:
        bad.append("the run did not reach a normal exit")
    if bad:  # everything else would only repeat that the process is gone
        if run.rep["at"]:
            bad.append("last fault: " + run.rep["at"][-1][0])
        if m := [ln for ln in run.log if "Loader: " in ln]:
            bad.append("the loader's last line: " + m[-1].strip()[:200])
        for t in run.rep["thread"]:
            bad.append(f"thread {t[0]} was at {t[1][:300]}")
        return bad
    if c.kind == "core":
        want = f"done: 0 of {shipped} modules loaded"
        if not any(want in ln for ln in run.log):
            bad.append(f"the loader did not say '{want}'")
        for e in errors(run).values():
            bad.append("error line: " + e)
        foreign = sorted(f"{x} ({who})" for x, (_, who) in published(run).items() if who != "Core")  # Core's own services are there
        if foreign or run.rep["module"] != [["Nioh3Engine.asi"]]:
            bad.append("something loaded with no mod installed: " + ", ".join(foreign + [m[0] for m in run.rep["module"] if m != ["Nioh3Engine.asi"]]))
        return bad
    # the player's switches are the player's: no mod turns itself (or another one) on or off
    ini = (run.dir / "Nioh3Engine.ini").read_text(encoding="utf-8", errors="replace")
    for m in mods:
        want, v = "0" if c.kind == "off" and m == c.who else "1", re.search(rf"^{m}\s*=\s*(\S*)", ini, re.M)
        if c.kind != "live" and (not v or v[1] != want):
            bad.append(f"[Mods] {m} was {want} and is {v[1] if v else 'gone'} after the start")
    if run is base:  # what a release must ship: with everything present nobody may miss one of our own files
        for f, ls in run.lines.items():
            bad += [f"{f} misses one of our files: {ln.strip()[:300]}" for ln in ls if "<game>" in ln and re.search(r"not found|missing|could not|cannot", ln, re.I)]
        bad += [f"two modules publish one service: {ln.strip()[:300]}" for ln in run.log if re.search(r"service '.*' from .* refused", ln)]
    bad += late
    away = {c.who} if c.kind in ("no-dll", "gone", "off") else set(mods) if c.kind == "tools" else set()
    pub, pub0 = published(run), published(base)
    names = {**mods, **tools}
    # who still has to be there. A meter that is off is loaded asleep: it may keep its services, it does not have to
    for n in names:
        if n in away:
            continue
        a, b = loaded(run).get(n), loaded(base).get(n)
        if a is None:
            bad.append(f"{n} did not load")
        elif a != b:
            bad.append(f"{n} starts differently: '{a}', with everything present '{b}'")
        if owner_dll(n, mods, tools).lower() not in {m[0].lower() for m in run.rep["module"]}:
            bad.append(f"{n}: its DLL is not in the process at the end")
    for n in loaded(run):  # a mod loaded switched off says so; one that is not loaded at all is named by the loader
        if n in LOGS and (p := start_problem(n, *LOGS[n], run.lines, n != c.who or c.kind != "off")):
            bad.append(p)
    bad += [f"{r[1]}{f' [{r[0]}]' if r[0] else ''}: an entry is missing or answers wrong (code {r[2]}, mm_game.cpp)" for r in run.rep["entry"] if r[2] != "0"]
    ok0 = probes(base)
    for phase in [""] + [f"{w}:{m}" for m in (c.who if c.kind == "live" else ()) for w in ("off", "on")]:
        got, tag = probes(run, phase), f" [{phase}]" if phase else ""
        quiet = away | ({phase[4:]} if phase.startswith("off:") else set())
        for s, (ver, who) in sorted(pub0.items()):
            if who in quiet or c.who == "Menu" and s in RULES.MENU_PAGES:
                continue
            if s not in pub:
                bad.append(f"LOST {s} ({who} no longer publishes it)")
            elif pub[s] != (ver, who):
                bad.append(f"{s}: {pub[s]}, with everything present {(ver, who)}")
            elif got.get(s) != ok0.get(s):
                bad.append(f"{s} ({who}){tag}: {got.get(s)}, with everything present {ok0.get(s)}")
        r0, r1 = rows(base), rows(run, phase)
        for s, (ver, who) in sorted(pub0.items()):
            if who not in quiet and r0.get(s) and not r1.get(s) and s in pub:
                bad.append(f"{s} ({who}){tag}: shows no rows, with everything present {len(r0[s])}")
            elif who not in quiet and s in pub and s == "page.ModCombos":
                was = r0[s]
                if c.who == "Menu":  # its own rows go first; the combos are then compared as strictly as in every other case
                    was = RULES.without_menu_rows(s, was)
                    bad += [f"{s} ({who}){tag}: {x}" for x in RULES.menu_rows(s, r0[s], r1[s])]
                bad += [f"{s} ({who}){tag}: {x}" for x in RULES.combo_page(was, r1[s], COMBOS, c.who if c.kind == "gone" else None, norm)]
            elif who not in quiet and s in pub and s == "page.BossRush" and c.who == "Bosses":
                bad += [f"{s} ({who}){tag}: {x}" for x in RULES.rush_page(shown_rows(base)[s], shown_rows(run, phase)[s], norm)]
            elif who not in quiet and s in pub and s == "page.HudLayout" and c.kind in ("no-dll", "gone", "tools"):
                bad += [f"{s} ({who}){tag}: {x}" for x in RULES.hud_page(r0[s], r1[s], away)]
            elif who not in quiet and s in pub and c.who == "Menu" and s in RULES.MENU_ROWS:
                bad += [f"{s} ({who}){tag}: {x}" for x in RULES.menu_rows(s, r0[s], r1[s])]
            elif who not in quiet and s in pub and len(r1.get(s, [])) < len(r0.get(s, [])):
                bad.append(f"{s} ({who}){tag}: lost rows: {[x for x in r0[s] if x not in r1[s]][:5]}")
    for l in run.rep["live"]:
        if l[2] != ("1" if l[1] == "on" else "0"):
            bad.append(f"live switch {l[0]} {l[1]}: Core's flag stayed {l[2]}")
    lost_svcs = {s for s, (_, w) in pub0.items() if w in away}
    for s, u in sorted(users(base) - users(run)):
        if s not in lost_svcs and u.split(".")[0] not in away and c.kind != "tools":
            bad.append(f"{u} no longer holds the '{s}' service it uses with everything present")
    # a Tool nobody uses any more rests: it drops its tick when the last user of its services is the mod that is away
    used = {pub0[s][1] for s, _ in users(run) if s in pub0}
    rests = {pub0[s][1] for s, _ in users(base) if s in pub0} - used
    for (o, order), n in sorted((ticks(base) - ticks(run)).items()):
        if o.split(".")[0] not in away | rests:
            bad.append(f"LOST per-frame tick of {o} (order {order})")
    t = run.rep["tick"]
    if t and (t[0][0] != "1" or int(t[0][2]) < 50):
        bad.append(f"Core's per-frame tick does not run (state {t[0][0]}, {t[0][2]} frames)")
    e0 = {k for r in (base, base2) for k in errors(r)}
    for k, ln in errors(run).items():
        # Core's log carries the level the caller chose; in the mods' own logs it is guessed from the words, so there only a new one counts
        if k not in e0 or k[0] == "Nioh3Engine.log":
            bad.append(f"error line in {k[0]}: {ln.strip()[:300]}")
    f0 = {k for r in (base, base2) for k in faults(r)}
    for k in faults(run):
        if k[0].lower().startswith("nioh3") or k[0] == "Core.dll" or k[0] == "?":
            if k not in f0:
                bad.append(f"fault {k[2]} in {k[0]} +{k[1]}")
    if c.kind == "tools":
        if not any(f"done: 0 of {shipped} modules loaded" in ln for ln in run.log):
            bad.append("the loader did not say that no mod is there")
        bad += silent(run, base, base2, pub0, away, mods, tools)
    elif away:
        what = "missing" if c.kind != "off" else "off|dormant"
        if c.who in mods or c.kind == "no-dll":
            if not any(re.search(rf"Loader: (tool )?{c.who}\b.*\b({what})\b", ln) for ln in run.log):
                bad.append(f"the loader does not say that {c.who} is {c.kind}")
        bad += silent(run, base, base2, pub0, away, mods, tools)
    return bad


def silent(run, base, base2, pub0, away, mods, tools):
    """mods that asked for a service that went away with `away` and never say so"""
    known = {norm(ln) for r in (base, base2) for ls in r.lines.values() for ln in ls}
    dll2mod = {owner_dll(n, mods, tools).lower(): n for n in {**mods, **tools}}
    lost, bad = {s: who for s, (_, who) in pub0.items() if who in away and s not in published(run)}, []
    need = collections.defaultdict(set)
    for dll, svc, got, refused in run.rep["asked"]:
        if svc in lost and int(got) == 0 and int(refused) and dll.lower() in dll2mod and not svc.startswith(("page.", "section.")):
            need[dll2mod[dll.lower()]].add(svc)
    for user, svcs in sorted(need.items()):
        own = own_lines(user, LOGS[user][0], run.lines)
        new = [ln for ln in own if norm(ln) not in known]
        for s in sorted(svcs):
            words = {s, lost[s]} | ({"summon"} if s == "summon" else set())
            if not any(re.search(r"\b" + re.escape(w), ln, re.I) for w in words for ln in new):
                bad.append(f"{user} asked for the '{s}' service of {lost[s]}, got nothing and does not say so in its log")
    return bad


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--jobs", type=int, default=max(4, min(18, (os.cpu_count() or 4) * 3 // 2)), help="cases at the same time (they mostly wait)")
    ap.add_argument("--only", nargs="*", default=None, help="run only the cases whose name contains one of these (plus the reference)")
    ap.add_argument("--keep", action="store_true", help="keep every case folder (failed ones are always kept)")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--hold", nargs="*", default=[], metavar="NAME", help="take in these modules that are on hold (manifest.hold.ini)")
    ap.add_argument("--without", nargs="*", default=[], metavar="NAME", help="leave these mods out of every case")
    o = ap.parse_args()
    t0 = time.time()
    layout = load(ROOT / "release/stage_layout2.py", "stage_layout2")
    sources = layout.SOURCES
    mods, tools = mods_and_tools(layout)
    shipped = len(mods)  # the loader counts against its own list
    take_hold(layout, o.hold, sources, mods, tools)
    leave_out(o.without, sources, mods, tools)
    cases = [Case("core alone", "core", None), Case("tools only", "tools", None)]
    for m in mods:
        cases += [Case(f"no-dll:{m}", "no-dll", m), Case(f"gone:{m}", "gone", m), Case(f"off:{m}", "off", m)]
    for t in tools:
        cases += [Case(f"tool:{t}", "no-dll", t), Case(f"tool-gone:{t}", "gone", t)]
    ml = list(mods)
    n = 4
    cases += [Case("live:" + ",".join(ml[i:i + n]), "live", tuple(ml[i:i + n])) for i in range(0, len(ml), n)]
    if o.only:
        cases = [c for c in cases if any(x.lower() in c.name.lower() for x in o.only)]
        if not cases:
            sys.exit("--only matches no case")
    if o.list:
        print("\n".join(c.name for c in cases))
        return 0
    check_level_rule()
    build()
    shutil.rmtree(OUT / "cases", ignore_errors=True)
    print(f"{len(mods)} mods, {len(tools)} Tools, {len(cases) + 2} cases, {o.jobs} at a time")
    failed, loads = {}, []

    def report(run, bad):
        loads.append((run.rep["loader"][0] if run.rep["loader"] else ["no answer", "0"], run.case.name))
        print(f"{'FAIL' if bad else 'ok  '} {run.case.name} ({run.ms / 1000:.1f} s, cpu {run.cpu / 1000:.1f} s)", flush=True)
        for b in bad:
            print("       - " + b, flush=True)
        if bad:
            failed[run.case.name] = bad
        elif not o.keep:
            shutil.rmtree(run.dir, ignore_errors=True)

    ex = ThreadPoolExecutor(o.jobs)
    a, b = (ex.submit(run_case, Case(f"all ({i})", "all", None), sources, mods, tools, []) for i in (1, 2))
    a, b = a.result(), b.result()
    report(a, check(a, a, b, mods, tools, shipped))
    report(b, check(b, a, a, mods, tools, shipped))
    pub = published(a)
    print("  published: " + ", ".join(f"{s} ({w})" for s, (_, w) in sorted(pub.items())))

    miles = milestones(a, b)

    def expect(c):
        gone = {c.who} if c.kind in ("no-dll", "gone", "off") else set(mods) if c.kind == "tools" else set()
        if c.kind == "core":
            return ["Loader: done: "], {}
        return [f"service '{s}' " for s, (_, w) in pub.items() if w not in gone], {} if c.kind == "tools" else {f: k for f, k in miles.items() if owner_of_log(f, mods, tools) not in gone}

    futs = [ex.submit(run_case, c, sources, mods, tools, *expect(c)) for c in cases]
    for f in futs:
        r = f.result()
        report(r, check(r, a, b, mods, tools, shipped))
    ex.shutdown()
    slow = max((int(r[1]), n) for r, n in loads)
    kinds = collections.Counter(r[0] for r, _ in loads)
    print(f"loader: slowest {slow[0] / 1000:.1f} s ({slow[1]}); " + ", ".join(f"{n} {k}" for k, n in sorted(kinds.items())))
    print(NOT_PROVEN)
    print(f"{time.time() - t0:.0f} s")
    if failed:
        print(f"FAILED: {len(failed)} of {len(cases) + 2} cases (their folders stay in {OUT / 'cases'})")
        return 1
    print(f"ALL {len(cases) + 2} CASES OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
