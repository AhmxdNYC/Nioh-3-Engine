r"""golden_ef.py - safety net for splitting Engine Fix's dllmain.cpp. Runs the BUILT Nioh3EngineFix.asi; reads no source text.

    py -I mod/Nioh3EngineFix/tests/golden_ef.py regen              build, rewrite every golden, print what changed
    py -I mod/Nioh3EngineFix/tests/golden_ef.py check [part ...]   compare (parts: install config matrix; default all)

Options: --no-build (regen: use the .asi that is there), --only NAME[,NAME] (some scenarios / fixtures / keys), --jobs 1|2.

install  the real install worker against a decrypted dump mapped at the game's address (golden_host.cpp): every write in order
         with its address and content, the log around it, threads, cave contents, page protections, switch words. A log line that
         says a feature did not go in fails, regen or check, unless golden/install_off_reasons.json says why it is right
config   old ini files in; the resolved settings, the migration writes and the rewritten ini out (no dump needed)
matrix   everything on, then each fix off alone: only what golden/matrix_rules.json declares for that key may change

Bytes are stored as a hash (or as jump/call opcodes plus a cave name), never as the game's own code. A missing dump prints
"SKIP: dumps not found" and fastrel reports SKIP, not PASS. Dumps: the paths the any-build tests use, or NIOH3_DUMP_30002 / _30001.
"""
import concurrent.futures
import difflib
import fnmatch
import hashlib
import json
import msvcrt
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
from _harness import msvc_prefix  # noqa: E402
import golden_off  # noqa: E402

T = ROOT / "tests"
G = T / "golden"
OUT = ROOT / "build" / "golden"
ASI = ROOT / "bin" / "Nioh3EngineFix.asi"
SHIPPED = ROOT / "Nioh3EngineFix.ini"
MENU_SHIPPED = ROOT.parent / "tools" / "menu" / "Nioh3Menu.ini"  # golden_host.cpp publishes what the Menu tool would from it
CONFIG_OBJ = r"build\ef_config.obj"  # the object that holds efconfig::Load()
DUMPS = {
    "3.00.02": (os.environ.get("NIOH3_DUMP_30002") or r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe", 90681344),
    "3.00.01": (os.environ.get("NIOH3_DUMP_30001") or r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe", 90677248),
}
REGEN = "py -I mod/Nioh3EngineFix/tests/golden_ef.py regen"
say = threading.Lock()


class Bad(Exception):
    pass


# ---------------------------------------------------------------- ini building
# one-time migrations already done (a 0 in the ini is then the player's own choice and must stick)
STAMPS = {("Patches", k): "9" for k in (
    "VrrOnlineSaveFixV SpinCutDefaultV RedFlagCleanV WalkFixDefaultV LoadFixDefaultV StreamFixDefaultV MWDefaultV AWDefaultV "
    "WaitsDefaultV HoldKeyGapDefaultV CpuFixDefaultV PLDefaultV PerfDefaultV TGDefaultV FewCoreOptDefaultV DSDefaultV").split()}
STAMPS.update({("Perf", "VrsHandheldDefaultV"): "9", ("Perf", "VrsGuardFixV"): "9", ("Perf", "VrsL2DefaultV"): "9",
               ("Debug", "DredDefaultV"): "9", ("Tuning", "GpuUpAutoCapV"): "9"})


def ini_items(text):
    sec = ""
    for ln in text.splitlines():
        ln = ln.split(";", 1)[0].strip() if not ln.strip().lower().startswith(("url", "crashurl", "reporturl")) else ln.strip()
        if ln.startswith("["):
            sec = ln.strip("[]")
        elif "=" in ln:
            k, v = ln.split("=", 1)
            yield sec, k.strip(), v.strip()


def ini_file(path):
    return {(s, k): v for s, k, v in ini_items(path.read_text(encoding="utf-8-sig"))}


class Ini(str):
    """the text of Nioh3EngineFix.ini; .menu is the text of Nioh3Menu.ini (a plain str = no Nioh3Menu.ini)"""
    menu = ""


def ini_text(items):
    menu_keys = set(ini_file(MENU_SHIPPED))
    files = ({}, {})
    for (s, k), v in items.items():
        files[(s, k) in menu_keys].setdefault(s, []).append(f"{k} = {v}")
    own, menu = ("".join(f"[{s}]\n" + "\n".join(ls) + "\n\n" for s, ls in secs.items()) for secs in files)
    text = Ini(own)
    text.menu = menu
    return text


def shipped():
    own, menu = ini_file(SHIPPED), ini_file(MENU_SHIPPED)
    both = sorted(set(own) & set(menu))
    if both:
        raise Bad(f"in both Nioh3EngineFix.ini and Nioh3Menu.ini: {both}")
    return {**own, **menu}


# [Patches] numbers that are sizes and limits, not switches
TUNING = set("WorkerCap FileLingerMax FileLingerFree FWP_SpinUs FWP_SleepUs PJ_MaxMB PJ_QuietMs PJ_KeepMax PL_MaxMB RCMB RCKB RCMaxReadKB AQThreads "
             "PFThreads PFLeadMB PFTraces PFMatchPct GIMergeQualify MeshletCap VRROnline LoadOnlyCpuFixes".split())
OTHER_SWITCHES = [("General", k) for k in (
    "PadListGuard PadMapLock AiChainGuard AiTimer120 FullRate120 AiStepReal AiApproachReal AiClock120 GroupTimer120 "
    "MotionGuard ResInfoGuard BannerGuard DeviceResetGuard AssertGuard BitFlipGuard UiNodeGuard GadgetListGuard HoldKeyGap ControllerFeatures ReBarNotice").split()]
OTHER_SWITCHES += [("Perf", k) for k in "FgSpinTrim InputHistCache IATS CharHelpWait".split()]
OTHER_SWITCHES += [("Debug", k) for k in "PresentModeLog ResetLog SkipDebugString HitchLog".split()]
OTHER_SWITCHES += [("ExtraPerf", "Enabled"), ("Menu", "Enabled"), ("Overlay", "FpsCounter"), ("VRR", "HitStopFix"), ("VRR", "RealTick"),
                   ("Update", "Check"), ("Report", "AiLog")]


def switches():
    return [(s, k) for s, k in shipped() if s == "Patches" and k not in TUNING] + OTHER_SWITCHES


def everything(on):
    it = shipped()
    it.update(STAMPS)
    for sk in switches():
        it[sk] = "1" if on else "0"
    if on:
        # values where "on" is not 1; M2S and FgAsync are the alternatives of M2 and FgUiWait and have their own scenario
        it.update({("Patches", "WorkerCap"): "8", ("Patches", "RC"): "2", ("Patches", "LW"): "2", ("Patches", "M2S"): "0", ("Patches", "FgAsync"): "0",
                   ("Patches", "FewCoresOnly"): "0", ("Patches", "VRROnline"): "1", ("General", "HoldKeyGap"): "3",
                   ("VRR", "Tier120Floor"): "90", ("VRR", "DtSmooth"): "3", ("VRR", "GovTrace"): "1", ("GpuOpt", "Barriers"): "1",
                   ("Patches", "MeshletCap"): "4"})
    else:
        it.update({("Patches", "MeshletCap"): "0"})
    return it


def with_(base, **kw):
    it = dict(base)
    for k, v in kw.items():
        s, key = k.split("__")
        it[(s, key)] = v
    return it


def alternatives():
    return with_(everything(True), Patches__FgAsync="1", Patches__M2S="1", Patches__M2="0", Patches__AW="2", Patches__FWP="1", Patches__FgQueue="2",
                 Patches__WorkerCap="0", Patches__KidstsCap="4", VRR__StockSites="P9,P2")


INSTALL = {  # name: (what, dump, ini, host arguments)
    "default": ("the shipped ini, 8 cores / 16 CPUs, Windows", "3.00.02", shipped, []),
    "everything_on": ("every switch on (M2S and FgAsync: see alternatives)", "3.00.02", lambda: everything(True), []),
    "alternatives": ("everything on, with the second choice where two fixes exclude each other: FgAsync, M2S, AW = 2 with FWP, FgQueue = 2, "
                     "KidstsCap = 4, two stock VRR sites", "3.00.02", alternatives, []),
    "everything_off": ("every switch 0, old migrations already done", "3.00.02", lambda: everything(False), []),
    "module_off": ("[General] Enabled = 0", "3.00.02", lambda: with_(shipped(), General__Enabled="0"), []),
    "wine": ("the shipped ini under Wine / Proton", "3.00.02", shipped, ["--wine"]),
    "few_cores": ("the shipped ini on 4 cores / 4 CPUs", "3.00.02", shipped, ["--cores", "4", "--threads", "4"]),
    "alone": ("the shipped ini without Core.dll", "3.00.02", shipped, ["--alone"]),
    "loadonly": ("the shipped ini with the loading-only CPU fixes on", "3.00.02", lambda: with_(shipped(), Patches__LoadOnlyCpuFixes="1"), []),
    "unknown_build": ("the shipped ini, 3.00.02 code under a build stamp the mod has never seen", "3.00.02", shipped, ["--stamp", "6BFFFFF1"]),
    "build_30001": ("the shipped ini on the older 3.00.01 build", "3.00.01", shipped, []),
}


# ---------------------------------------------------------------- building the tools
def run_cmd(cmd, log):
    r = subprocess.run('cmd /d /s /c "' + msvc_prefix() + cmd + '"', cwd=ROOT, capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL)
    log.write_text(r.stdout + r.stderr, encoding="utf-8")
    if r.returncode:
        raise Bad(f"tool build failed, see {log}\n" + (r.stdout + r.stderr)[-3000:])


def link_objects():
    """the last link line of build.bat: (objects, libraries, /MERGE options)"""
    text = (ROOT / "build.bat").read_text(encoding="utf-8", errors="replace")
    at = text.rfind(r"/OUT:bin\Nioh3EngineFix.asi")
    if at < 0:
        raise Bad("build.bat has no link line for bin\\Nioh3EngineFix.asi")
    words, line = [], ""
    for ln in text[at:].splitlines():
        line += ln.rstrip().rstrip("^") + " "
        if not ln.rstrip().endswith("^"):
            break
    words = line.split("||")[0].split()
    return [w for w in words if w.lower().endswith((".obj", ".res"))], [w for w in words if w.lower().endswith(".lib")], [w for w in words if w.startswith("/MERGE")]


def fingerprint(paths, extra=""):
    h = hashlib.sha256(extra.encode())
    for p in paths:
        st = os.stat(p)
        h.update(f"{p}|{st.st_size}|{st.st_mtime_ns}\n".encode())
    return h.hexdigest()


class locked:
    """one golden_ef at a time in build/golden: fastrel runs the three parts side by side"""
    def __enter__(self):
        OUT.mkdir(parents=True, exist_ok=True)
        self.f = open(OUT / "lock", "a+b")
        for _ in range(600):
            try:
                self.f.seek(0)
                return msvcrt.locking(self.f.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError:
                time.sleep(1)
        raise Bad("another golden_ef has held build/golden/lock for 10 minutes")

    def __exit__(self, *_):
        self.f.seek(0)
        msvcrt.locking(self.f.fileno(), msvcrt.LK_UNLCK, 1)
        self.f.close()


def once(name, inputs, cmd, product):
    """run cmd unless product is there and was made from the same inputs and command"""
    stamp = OUT / (name + ".stamp")
    fp = fingerprint(inputs, cmd)
    if product.exists() and stamp.exists() and stamp.read_text() == fp:
        return
    stamp.unlink(missing_ok=True)
    run_cmd(cmd, OUT / (name + ".log"))
    stamp.write_text(fp)


def build_host():
    exe = OUT / "golden_host.exe"
    inputs = [T / "golden_host.cpp"] + [ROOT.parent / p for p in ("n3engine/src/core_api.h", "shared/abi/present_abi.h", "shared/ef_ctx_keys.h", "shared/abi/start_abi.h")]
    once("host", inputs, r"cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE tests\golden_host.cpp /Fobuild\golden\ "
         r"/Febuild\golden\golden_host.exe /link dbghelp.lib shell32.lib advapi32.lib user32.lib winhttp.lib", exe)
    return exe


def build_config_dll():
    objs, libs, merge = link_objects()
    if CONFIG_OBJ not in objs:
        raise Bad(f"{CONFIG_OBJ} is not on build.bat's link line: point golden_config.cpp and CONFIG_OBJ at the new home of efconfig::Load")
    objs.remove(CONFIG_OBJ)
    d = OUT / "cfg"
    d.mkdir(parents=True, exist_ok=True)
    rsp = d / "link.rsp"
    rsp.write_text("\n".join(["/nologo /DLL /DEBUG:FULL /MACHINE:X64", r"/OUT:build\golden\cfg\Nioh3EngineFix.asi", r"/PDB:build\golden\cfg\Nioh3EngineFix.pdb",
                              *merge, r"build\golden\cfg\golden_config.obj", *objs, *libs]), encoding="ascii")
    # every object is newer than its sources after build.bat, so the objects (and the replaced one) stand for the sources
    inputs = [T / "golden_config.cpp"] + [ROOT / o for o in objs] + [ROOT / CONFIG_OBJ]
    once("config", inputs, r"cl /nologo /c /Z7 /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W3 /permissive- /DNDEBUG /DUNICODE /D_UNICODE "
         r"/Fobuild\golden\cfg\golden_config.obj tests\golden_config.cpp && link @build\golden\cfg\link.rsp", d / "Nioh3EngineFix.asi")
    return d / "Nioh3EngineFix.asi", d


def data_symbols(path):
    """extern "C" variables of one object file: {name: size}. They are the words the assembly caves read, so they keep their names."""
    b = path.read_bytes()
    big = b[:4] == b"\0\0\xff\xff"
    if big:
        nsec, symoff, nsym = struct.unpack_from("<III", b, 44)
        sec0, rec, off_sec, fmt = 56, 20, 12, "<i"
    else:
        machine, nsec, _t, symoff, nsym, opt, _c = struct.unpack_from("<HHIIIHH", b, 0)
        if machine != 0x8664:
            return {}
        sec0, rec, off_sec, fmt = 20 + opt, 18, 12, "<h"
    secs = [struct.unpack_from("<8sIIIIIIHHI", b, sec0 + 40 * i) for i in range(nsec)]
    strings = symoff + nsym * rec
    syms, i = [], 0
    while i < nsym:
        p = symoff + i * rec
        value, = struct.unpack_from("<I", b, p + 8)
        num, = struct.unpack_from(fmt, b, p + off_sec)
        cls, aux = b[p + rec - 2], b[p + rec - 1]
        if b[p:p + 4] == b"\0\0\0\0":
            o, = struct.unpack_from("<I", b, p + 4)
            name = b[strings + o:b.index(b"\0", strings + o)].decode("latin1")
        else:
            name = b[p:p + 8].rstrip(b"\0").decode("latin1")
        syms.append((num, value, cls, name))
        i += 1 + aux
    out = {}
    ends = {}
    for num, value, cls, name in syms:
        if num > 0:
            ends.setdefault(num, set()).add(value)
    for num, value, cls, name in syms:
        if cls != 2 or name[:1] in "?_$.@" or "$" in name:
            continue
        if num == 0 and value:
            out[name] = value  # common block
        elif 0 < num <= nsec and secs[num - 1][9] & 0x80000000 and not secs[num - 1][9] & 0x20000000:
            nxt = min([v for v in ends[num] if v > value] + [secs[num - 1][3]])
            out[name] = nxt - value
    return out


def write_vars(part):
    names = {}
    for o in link_objects()[0]:
        if o.endswith(".obj"):
            for n, size in data_symbols(ROOT / o).items():
                names[n] = max(size, names.get(n, 0))
    f = OUT / f"vars-{part}.txt"
    f.write_text("".join(f"{n} {s}\n" for n, s in sorted(names.items()) if 0 < s <= 64), encoding="ascii")
    return f


# ---------------------------------------------------------------- running and normalising
def run_host(kind, name, asi, symdir, ini, args, exe="golden_host.exe"):
    d = OUT / "run" / kind / name
    for _ in range(40):
        shutil.rmtree(d, ignore_errors=True)
        if not d.exists():
            break
        time.sleep(0.25)
    for s in ("mod", "game", "home", "temp"):
        (d / s).mkdir(parents=True)
    shutil.copy(asi, d / "mod")
    f = d / "mod" / "Nioh3EngineFix.ini"
    f.write_bytes("\r\n".join(ini.splitlines()).encode("utf-8") + b"\r\n")
    if getattr(ini, "menu", ""):
        m = d / "game" / "Mods" / "Tools" / "Menu" / "Nioh3Menu.ini"
        m.parent.mkdir(parents=True)
        m.write_bytes("\r\n".join(ini.menu.splitlines()).encode("utf-8") + b"\r\n")
    env = {k: v for k, v in os.environ.items() if k.upper() in ("SYSTEMROOT", "WINDIR", "PATH", "COMSPEC", "NUMBER_OF_PROCESSORS", "SYSTEMDRIVE")}
    env.update(USERPROFILE=str(d / "home"), APPDATA=str(d / "home"), LOCALAPPDATA=str(d / "home"), TEMP=str(d / "temp"), TMP=str(d / "temp"))
    out = d / "out.txt"
    cmd = [str(OUT / exe), "--asi", str(d / "mod" / asi.name), "--dir", str(d), "--symdir", str(symdir), "--out", str(out), *args]
    for _ in range(12):  # 77: something else already sits at the game's address in that process; a new process gets a new layout
        out.unlink(missing_ok=True)
        r = subprocess.run(cmd, cwd=d, env=env, capture_output=True, text=True, errors="replace", timeout=900, stdin=subprocess.DEVNULL)
        if r.returncode != 77:
            break
    lines = out.read_text(encoding="utf-8", errors="replace").splitlines() if out.exists() else []
    if r.returncode:
        raise Bad(f"{kind}/{name}: golden_host exit {r.returncode} {r.stderr.strip()}\n" + "\n".join(lines[-8:]))
    refused = [ln for ln in lines if ln.startswith("CALL\tREFUSED")]
    if refused:
        raise Bad(f"{kind}/{name}: the mod tried something a test must not do: " + "; ".join(refused[:5]))
    return lines, f


JUMPS = {0xE8, 0xE9, 0xEB, 0x90, 0xCC, 0x66, 0x0F, 0x1F, 0x00, 0x40, 0x44, 0x80, 0x84}
HEXRUN = re.compile(r"\b[0-9A-Fa-f]{2}(?: [0-9A-Fa-f]{2}){5,}\b")
# words that hold a handle, a tick count or a time-stamp-counter rate: only "set" is stable
VOLATILE = re.compile(r"(_event|_ev|_handle|Handle|_tsc|_quantum|_cycles|_t0|_last|_slow)$")


def fnv(text):
    return hashlib.sha256(text.encode()).hexdigest()[:12]


def content(view):
    """a write in readable form without game bytes: jump / call / nop bytes and cave names stay, anything else becomes a hash"""
    view = re.sub(r"\{(?:\?[^}]*|asi:[^}]*)\}", "{own function}", view)
    plain = [t for t in re.sub(r"\{[^}]*\}", "", view).split()]
    if "{" in view and all(int(t, 16) in JUMPS for t in plain):
        return re.sub(r"(CC )+CC|CC(?= CC)", "CC..", view)
    names = re.findall(r"\{[^}]*\}", view)
    return "#" + fnv(re.sub(r"\{[^}]*\}", "{}", view)) + (" " + " ".join(names) if names else "")


def norm_log(t, run_dir):
    t = t.replace(str(run_dir), "<dir>").replace(str(run_dir).replace("\\", "/"), "<dir>").rstrip()
    t = re.sub(r"Nioh3EngineFix \d[\w.]* \(built [^)]*\)", "Nioh3EngineFix <version> (built <date>)", t)
    t = re.sub(r"(install diagnostics|thread lifetime): .*", r"\1: <counts>", t)
    t = re.sub(r"game drive .*", "game drive <drive>", t)
    t = re.sub(r"\d+ attempt\(s\)", "<n> attempt(s)", t)
    t = re.sub(r"^\[enginefix\]", "", t)
    return HEXRUN.sub(lambda m: "#" + fnv(m.group(0).upper()), t)


def site_names():
    p = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
    return {s["id"]: s["group"] for s in p["sites"]}


class Trace:
    """one normalised run: lines (for the install golden) and units (for the matrix)"""

    def __init__(self, raw, run_dir):
        self.lines, self.state, self.caves, self.prot, self.threads = [], {}, [], [], 0
        self.writes, self.groups, self.calls, self.keys = [], {}, [], {}
        group_of, site, last = site_names(), {}, {}
        for ln in raw:
            m = re.match(r"LOG\t.*?\s(\S+)\s+OK at RVA ([0-9A-F]+)", ln)
            if m and m.group(1) in group_of:
                site[int(m.group(2), 16)] = m.group(1)
        self.site = site
        for ln in raw:
            f = ln.split("\t")
            if f[0] == "LOG":
                m = re.search(r"RVA ([0-9A-F]+)\s+patched: ([0-9A-F ]+)$", ln.rstrip())
                if m:
                    if last.get(int(m.group(1), 16)) != m.group(2).replace(" ", ""):
                        raise Bad(f"the log says {m.group(1)} holds {m.group(2).strip()}, the image does not: {ln}")
                    ln = ln[:ln.index("patched:")] + "patched: as written"
                t = norm_log(ln[4:], run_dir)
                self.lines.append("log    " + t)
                m = re.search(r"\] (.+?): applied \((\d+) site", t)
                if m:
                    self.groups[m.group(1)] = m.group(2)
            elif f[0] in ("W", "LATE"):
                rva = int(f[1], 16)
                last[rva] = f[3]
                sid = site.get(rva)
                who = f"  [{group_of[sid]}/{sid}]" if sid else ""
                c = content(f[4])
                self.lines.append(f"{'write' if f[0] == 'W' else 'LATE '}  +{rva:X} {f[2]} bytes {c}{who}")
                self.writes.append((rva, c))
            elif f[0] == "CALL":
                self.lines.append("call   " + " ".join(f[1:]))
                self.calls.append(" ".join(f[1:]))
            elif f[0] == "THREAD":
                self.threads += 1
                self.lines.append("thread")
            elif f[0] == "PHASE":
                self.lines.append("phase  " + f[1])
            elif f[0] == "STATE":
                v = re.sub(r"\?[^ ]*|asi:[^ ]*", "own-function", f[2])
                self.state[f[1]] = "<set>" if VOLATILE.search(f[1]) else v
            elif f[0] == "CAVE":
                self.caves.append(" ".join(f[1:]))
            elif f[0] == "PROT":
                self.prot.append(f"+{f[1]} {f[2]}")
            elif f[0] == "INI" and f[1] == "read" and len(f) > 5:
                self.keys[f"{f[2]} [{f[3]}] {f[4]}"] = f[5].replace(str(run_dir), "<dir>")

    def text(self, what, dump, keys):
        out = [f"# {what}", f"# game dump {dump[0]}, sha256 {dump[1][:16]}", f"# made by {REGEN}; do not edit", "", "## install, in order"]
        out += self.lines
        out += ["", "## memory near the game (caves): number, size, hash"] + self.caves
        out += ["", "## pages whose protection is not what it was"] + self.prot
        out += ["", "## words the caves read"] + [f"{k} = {v}" for k, v in sorted(self.state.items())]
        if keys:
            out += ["", "## settings read"] + [f"{k} = {v}" for k, v in sorted(self.keys.items())]
        t = "\n".join(out) + "\n"
        for m in HEXRUN.finditer(t):
            if any(int(x, 16) not in JUMPS for x in m.group(0).split()):
                raise Bad(f"raw bytes would land in a golden: {m.group(0)[:60]}")
        return t


_sha = {}


def dump_info(ver):
    path, size = DUMPS[ver]
    p = pathlib.Path(path)
    if not p.exists():
        return None
    if ver not in _sha:
        h = hashlib.sha256()
        with open(p, "rb") as fh:
            while True:
                b = fh.read(1 << 22)
                if not b:
                    break
                h.update(b)
        _sha[ver] = (ver, h.hexdigest(), str(p))
    return _sha[ver]


# ---------------------------------------------------------------- comparing
class Report:
    def __init__(self, regen):
        self.regen, self.bad, self.skipped, self.n = regen, [], [], 0

    def golden(self, path, text):
        self.n += 1
        old = path.read_text(encoding="utf-8") if path.exists() else ""
        name = path.relative_to(G).as_posix()
        if old == text:
            return
        diff = list(difflib.unified_diff(old.splitlines(), text.splitlines(), f"golden/{name}", f"now/{name}", lineterm="", n=2))
        with say:
            if self.regen:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8", newline="\n")
                if not old:
                    print(f"NEW {name}: {len(text.splitlines())} lines")
                    return
                print(f"\nCHANGED {name}")
            else:
                self.bad.append(name)
                print(f"\nFAIL {name}: " + ("differs from the golden" if old else "no golden yet"))
            print("\n".join(diff[:120]) + (f"\n... {len(diff) - 120} more diff lines" if len(diff) > 120 else ""))

    def fail(self, name, why):
        with say:
            self.bad.append(name)
            print(f"\nFAIL {name}: {why}")

    def skip(self, name, why):
        with say:
            self.skipped.append(name)
            print(f"SKIP: dumps not found - {name} NOT checked ({why})")


def each(jobs, items, fn, rep):
    def one(it):
        try:
            fn(it)
        except Bad as e:
            rep.fail(str(it), str(e))
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        list(ex.map(one, items))


def trace(kind, name, ini, dump, args, vars_file):
    raw, _ = run_host(kind, name, ASI, ROOT / "build", ini, ["--dump", dump[2], "--vars", str(vars_file), *args])
    return Trace(raw, OUT / "run" / kind / name)


def part_install(rep, only, jobs):
    vars_file = write_vars("install")
    reasons = golden_off.load()

    def one(name):
        what, ver, make, args = INSTALL[name]
        dump = dump_info(ver)
        if not dump:
            return rep.skip(f"install/{name}", DUMPS[ver][0])
        it = make()
        text = trace("install", name, ini_text(it), dump, args, vars_file).text(f"{name}: {what}", dump, name in ("default", "everything_on"))
        path = G / "install" / f"{name}.txt"
        if not rep.regen and path.exists():
            m = re.search(r"sha256 (\w+)", path.read_text(encoding="utf-8")[:600])
            if m and m.group(1) != dump[1][:16]:
                return rep.fail(f"install/{name}", f"{dump[2]} is not the dump this golden was made from")
        rep.golden(path, text)
        for why in golden_off.complaints(name, text, reasons):  # also while regenerating: a feature that is off by mistake is not recorded quietly
            rep.fail(f"install/{name}", why)
    each(jobs, [n for n in INSTALL if not only or n in only], one, rep)


# ---------------------------------------------------------------- config
def fixture(name):
    return (G / "ini" / f"{name}.ini").read_text(encoding="utf-8")


CONFIG = {  # name: (what, ini text, host arguments)
    "shipped": ("the shipped ini, fresh install", lambda: ini_text(shipped()), []),
    "empty": ("an empty ini: the built-in defaults", lambda: "", []),
    "v1.8.24": ("an ini from 1.8.24", lambda: fixture("v1.8.24"), []),
    "v1.8.54": ("an ini from 1.8.54", lambda: fixture("v1.8.54"), []),
    "v1.8.72": ("an ini from 1.8.72", lambda: fixture("v1.8.72"), []),
    "v1.8.98": ("an ini from 1.8.98", lambda: fixture("v1.8.98"), []),
    "v1.9.10": ("an ini from 1.9.10", lambda: fixture("v1.9.10"), []),
    "v1.9.33": ("an ini from 1.9.33", lambda: fixture("v1.9.33"), []),
    "v2.0.12": ("an ini from 2.0.12", lambda: fixture("v2.0.12"), []),
    "v2.0.17": ("an ini from 2.0.17", lambda: fixture("v2.0.17"), []),
    "v1.8.24_wine": ("an ini from 1.8.24 on Proton", lambda: fixture("v1.8.24"), ["--wine"]),
    "all_zero_new": ("every switch 0, no migration done yet", lambda: ini_text({k: v for k, v in everything(False).items() if k not in STAMPS}), []),
    "all_zero_kept": ("every switch 0 after the migrations: a player's own 0 must stick", lambda: ini_text(everything(False)), []),
    "all_on_new": ("every switch on, no migration done yet (red flags go off)", lambda: ini_text({k: v for k, v in everything(True).items() if k not in STAMPS}), []),
    "vrr_suspended": ("VRR = 0 saved while an online session had suspended it", lambda: ini_text(with_(shipped(), Patches__VRR="0")), []),
    "vrr_off_kept": ("VRR = 0 after that migration", lambda: ini_text(with_(shipped(), Patches__VRR="0", Patches__VrrOnlineSaveFixV="1")), []),
    "handheld": ("integrated GPU", lambda: ini_text(shipped()), ["--uma", "1"]),
    "handheld_wine": ("integrated GPU on Proton", lambda: ini_text(shipped()), ["--wine", "--uma", "1"]),
    "gpu_unknown": ("no D3D12 device yet", lambda: ini_text(shipped()), ["--uma", "-1"]),
    "vrs_guard": ("World shading 2 without the guard bits", lambda: ini_text(with_(shipped(), Perf__VrsCeiling="2", Perf__VrsWideExclude="6")), []),
    "wine": ("the shipped ini on Proton", lambda: ini_text(shipped()), ["--wine"]),
    "few_cores": ("4 cores / 4 CPUs", lambda: ini_text(shipped()), ["--cores", "4", "--threads", "4"]),
    "loadonly": ("the loading-only CPU fixes on, GF and W6 off", lambda: ini_text(with_(shipped(), Patches__LoadOnlyCpuFixes="1", Patches__GF="0", Patches__W6="0")), []),
    "controller_off": ("[General] ControllerFeatures = 0", lambda: ini_text(with_(shipped(), General__ControllerFeatures="0", Patches__X1="1")), []),
    "too_low": ("every number -1000", lambda: ini_text({k: ("-1000" if re.fullmatch(r"-?\d+", v) else v) for k, v in {**shipped(), **STAMPS}.items()}), []),
    "too_high": ("every number 1000000", lambda: ini_text({k: ("1000000" if re.fullmatch(r"-?\d+", v) else v) for k, v in {**shipped(), **STAMPS}.items()}), []),
    "garbage": ("every number replaced by a word", lambda: ini_text({k: ("abc" if re.fullmatch(r"-?\d+", v) else v) for k, v in {**shipped(), **STAMPS}.items()}), []),
}


def part_config(rep, only, jobs):
    with locked():
        dll, sym = build_config_dll()

    def resolve(name):
        what, make, args = CONFIG[name]
        ini = make()
        raw, f = run_host("config", name, dll, sym, ini, ["--config", *args])
        d = OUT / "run" / "config" / name
        cfg, reads, writes = {}, {}, []
        for ln in raw:
            p = ln.split("\t")
            if p[0] == "CFG":
                cfg[p[1]] = p[2] if len(p) > 2 else ""
            elif p[0] == "INI" and p[1] == "write":
                writes.append(" ".join(p[2:]))
            elif p[0] == "INI" and p[1] == "read":
                reads[f"[{p[3]}] {p[4]}"] = " ".join(p[5:])
        if len(cfg) < 50:
            raise Bad(f"only {len(cfg)} settings came back")
        before = ini.splitlines()
        after = f.read_bytes().decode("utf-8", "replace").splitlines()
        delta = [x for x in difflib.unified_diff(before, after, lineterm="", n=0) if not x.startswith(("---", "+++", "@@"))]
        return what, cfg, reads, writes, delta, [norm_log(ln[4:], d) for ln in raw if ln.startswith("LOG\t")]

    names = [n for n in CONFIG if not only or n in only]
    base = resolve("shipped")

    def one(name):
        what, cfg, reads, writes, delta, log = base if name == "shipped" else resolve(name)
        out = [f"# {name}: {what}", f"# made by {REGEN}; do not edit", ""]
        if name == "shipped":
            out += ["## resolved settings"] + [f"{k} = {v}" for k, v in sorted(cfg.items())]
            out += ["", "## settings read: key, value"] + [f"{k} = {v}" for k, v in sorted(reads.items())]
        else:
            out += ["## resolved settings that differ from shipped"]
            out += [f"{k} = {cfg.get(k, '(gone)')}   (shipped {base[1].get(k, '(none)')})" for k in sorted(set(cfg) | set(base[1])) if cfg.get(k) != base[1].get(k)]
            odd = sorted(set(reads) ^ set(base[2]))
            out += ["", "## keys read here but not for shipped, or the other way round"] + [("+ " if k in reads else "- ") + k for k in odd]
        out += ["", "## writes to the ini, in order"] + writes
        out += ["", "## the ini file afterwards"] + delta
        out += ["", "## log"] + log
        rep.golden(G / "config" / f"{name}.txt", "\n".join(out) + "\n")
    each(jobs, names, one, rep)


# ---------------------------------------------------------------- matrix
def units(t):
    near = lambda s: re.sub(r"near\d+\+[0-9A-F]+", "near", s)
    u = {f"group:{g}": n for g, n in t.groups.items()}
    w = {}
    for rva, c in t.writes:
        w.setdefault(rva, []).append(near(c))
    group_of = site_names()
    for rva, cs in w.items():
        sid = t.site.get(rva)
        u[f"write:{group_of[sid]}/{sid}" if sid else f"write:+{rva:X}"] = " then ".join(cs)
    for k, v in t.state.items():
        u[f"state:{k}"] = near(v)
    for c in t.calls:
        k = "call:" + c.split(" ")[0]
        u[k] = (u[k] + "; " if k in u else "") + c
    u["threads"] = str(t.threads)
    return u


def log_delta(base, now):
    """log lines that differ, without the lines that only repeat what the writes already say"""
    def keep(t):
        return [ln[7:] for ln in t.lines if ln.startswith("log ") and " OK at RVA " not in ln and "patched: as written" not in ln
                and "near page at" not in ln]
    near = lambda s: re.sub(r"near\d+\+[0-9A-F]+", "near", s)
    d = difflib.unified_diff([near(x) for x in keep(base)], [near(x) for x in keep(now)], lineterm="", n=0)
    return ["log " + x[0] + " " + x[1:240] for x in d if x[:1] in "+-" and x[:3] not in ("+++", "---")]


def order(t, common):
    return [r for r, _ in t.writes if r in common]


def part_matrix(rep, only, jobs):
    dump = dump_info("3.00.02")
    if not dump:
        return rep.skip("matrix", DUMPS["3.00.02"][0])
    vars_file = write_vars("matrix")
    rules = json.loads((G / "matrix_rules.json").read_text(encoding="utf-8")) if (G / "matrix_rules.json").exists() else {"keys": {}}
    base_ini = everything(True)
    base = trace("matrix", "_base", ini_text(base_ini), dump, [], vars_file)
    ub = units(base)
    rows, logs, lock = {}, {}, threading.Lock()
    keys = [(s, k) for s, k in switches() if base_ini[(s, k)] != "0"]

    def one(sk):
        name = f"{sk[0]}.{sk[1]}"
        if only and name not in only and sk[1] not in only:
            return
        t = trace("matrix", name, ini_text({**base_ini, sk: "0"}), dump, [], vars_file)
        u = units(t)
        ch = {}
        for k in sorted(set(u) | set(ub)):
            if u.get(k) != ub.get(k):
                ch[k] = "gone" if k not in u else ("new" if k not in ub else "changed")
        common = {r for r, _ in t.writes} & {r for r, _ in base.writes}
        if order(t, common) != order(base, common):
            ch["order"] = "changed"
        delta = log_delta(base, t)
        shutil.rmtree(OUT / "run" / "matrix" / name, ignore_errors=True)
        with lock:
            rows[name] = ch
            logs[name] = delta
    each(jobs, keys, one, rep)

    declared = rules["keys"]
    undeclared = []
    for name, ch in rows.items():
        r = declared.get(name, {})
        own, deps = r.get("own", []), r.get("dependants", {})
        for u in ch:
            if not any(fnmatch.fnmatchcase(u, p) for p in own) and not any(fnmatch.fnmatchcase(u, p) for p in deps):
                undeclared.append(f"{name} off also changes {u} ({ch[u]})")
        for p in list(own) + list(deps):
            if not any(fnmatch.fnmatchcase(u, p) for u in ch):
                undeclared.append(f"{name}: declared {p}, but nothing like it changed")
        for p, why in deps.items():
            if not why.strip():
                undeclared.append(f"{name}: dependant {p} has no reason")
    if not only:
        gone = {u for ch in rows.values() for u in ch if u.startswith("group:")}
        for g in sorted(set(k for k in ub if k.startswith("group:")) - gone - set(rules.get("always", {}))):
            undeclared.append(f"{g} is installed whatever the settings say (no key turns it off): declare it under \"always\" with the reason")
        for g in sorted(set(rules.get("always", {})) & gone):
            undeclared.append(f"{g} is declared always-on, but a key turns it off")
        for n in sorted(set(declared) - set(rows)):
            undeclared.append(f"{n} is declared but is no longer a switch")
    if undeclared:
        rep.fail("matrix rules", "undeclared effects (a real side effect is a bug; an intended one goes into tests/golden/matrix_rules.json "
                 "with its reason)\n  " + "\n  ".join(undeclared[:200]))
    if only:
        for n in sorted(rows):
            print(f"{n} = 0\n  " + "\n  ".join([f"{u}  {how}" for u, how in rows[n].items()] + logs[n]))
        return
    out = ["# everything on, then one switch off at a time: what changes", f"# game dump {dump[0]}, sha256 {dump[1][:16]}", f"# made by {REGEN}; do not edit"]
    for n in sorted(rows):
        out += ["", f"## {n} = 0"] + [f"{u}  {how}" for u, how in rows[n].items()] + logs[n]
        if not rows[n] and not logs[n]:
            out.append("(nothing at install)")
    rep.golden(G / "matrix.txt", "\n".join(out) + "\n")


# ---------------------------------------------------------------- main
def main():
    a = sys.argv[1:]
    jobs, only, build = 2, set(), True
    pos = []
    while a:
        x = a.pop(0)
        if x == "--jobs":
            jobs = max(1, min(2, int(a.pop(0))))
        elif x == "--only":
            only = set(a.pop(0).split(","))
        elif x == "--no-build":
            build = False
        else:
            pos.append(x)
    parts = {"install": part_install, "config": part_config, "matrix": part_matrix}
    if not pos or pos[0] not in ("check", "regen") or any(p not in parts for p in pos[1:]):
        print(__doc__)
        return 2
    regen = pos[0] == "regen"
    if regen and build:
        print("building the module ...", flush=True)
        r = subprocess.run(["cmd", "/d", "/c", "call", str(ROOT / "build.bat")], cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True, text=True,
                           errors="replace", env=dict(os.environ, QG_BUILD_NOWAIT="1"))
        if r.returncode:
            print(r.stdout[-4000:] + r.stderr[-2000:])
            print("FAIL: the module does not build, goldens left alone")
            return 1
    if not ASI.exists() or not (ROOT / "build" / "Nioh3EngineFix.pdb").exists():
        print(f"FAIL: {ASI} or its .pdb is missing - run build.bat first")
        return 1
    OUT.mkdir(parents=True, exist_ok=True)
    rep = Report(regen)
    t0 = time.time()
    try:
        with locked():
            build_host()
        for p in pos[1:] or list(parts):
            t1 = time.time()
            parts[p](rep, only, jobs)
            print(f"{p}: {time.time() - t1:.0f} s", flush=True)
    except Bad as e:
        rep.fail("golden_ef", str(e))
    if rep.bad:
        print(f"\nFAIL: {len(rep.bad)} of {rep.n} goldens / checks: {', '.join(rep.bad)}")
        if not regen:
            print(f"If every change above is intended: {REGEN}")
        return 1
    if rep.skipped:
        print(f"\nSKIP: dumps not found - {len(rep.skipped)} checks did NOT run, {rep.n} goldens match ({time.time() - t0:.0f} s)")
        return 0
    print(f"\n{'rewrote / kept' if regen else 'OK'}: {rep.n} goldens{'' if regen else ' match'} ({time.time() - t0:.0f} s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
