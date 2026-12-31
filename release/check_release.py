"""Release regression check for Nioh3EngineFix (no game needed).

  py -I release\\check_release.py            quick: ini lint, src<->ini keys, profiles, version/copies
  py -I release\\check_release.py --source   the same without the built files: tools\\fastrel\\release.py runs it before it builds
  py -I release\\check_release.py --full     + tests\\test_patterns.py and every tests\\run_*_harness.py
  py -I release\\check_release.py --strict   warnings also fail (use before a final release)
  py -I release\\check_release.py --sc PATH  only the soul-core gate (--br is the old name of this option).
        PATH is Nioh3SoulCores.dll, or a directory that contains it (S25: the forms left Boss Rematch).

Exit 0 = no ERROR (and no WARN with --strict). Prints one line per finding and a summary line.
"""
import hashlib
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MOD = ROOT / "mod" / "Nioh3EngineFix"
sys.path.append(str(MOD / "tests"))
import menu_src  # noqa: E402  where the menu is
BASE = MOD / "Nioh3EngineFix.ini"
SEC_RE = re.compile(r"^\s*\[([^\]]+)\]\s*$")
KEY_RE = re.compile(r"^\s*([A-Za-z0-9_]+)\s*=")

errors, warns = [], []


def err(msg):
    errors.append(msg)
    print("ERROR " + msg)


def warn(msg):
    warns.append(msg)
    print("WARN  " + msg)


def ok(msg):
    print("OK    " + msg)


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def parse_ini(path):
    """Return ({section: set(keys)}, problems) - sections compared case-insensitively like GetPrivateProfile*."""
    lines = path.read_text(encoding="utf-8-sig", errors="replace").split("\n")
    keys, seen_sec, sec, blk = {}, {}, None, set()
    commented = set()
    for n, raw in enumerate(lines, 1):
        line = raw.rstrip("\r")
        bad = [c for c in line if ord(c) < 32 and c != "\t"]
        if bad:
            warn(f"{path.name}:{n} control char {', '.join(hex(ord(c)) for c in bad)} (a '\\x' escape in a path?)")
        if line.lstrip().startswith(";"):
            c = re.match(r"^\s*;\s*([A-Za-z][A-Za-z0-9_]*)\s*=\s*\S", line)
            if c and sec:
                commented.add((sec.lower(), c.group(1).lower()))
            continue
        m = SEC_RE.match(line)
        if m:
            sec = m.group(1).strip()
            low = sec.lower()
            if low in seen_sec:
                warn(f"{path.name}:{n} section [{sec}] repeated (first at line {seen_sec[low]}); Windows reads only the first")
            else:
                seen_sec[low] = n
            keys.setdefault(low, set())
            blk = set()
            continue
        k = KEY_RE.match(line)
        if k and sec:
            kl = k.group(1).lower()
            if kl in blk:
                err(f"{path.name}:{n} key {k.group(1)} twice in one [{sec}] block")
            blk.add(kl)
            keys[sec.lower()].add(kl)
    keys["_commented"] = commented
    return keys


def src_keys(sections):
    """(section, key) pairs the ASI reads, from the call patterns used in src (heuristic)."""
    out = set()
    pair = re.compile(r'L"([A-Za-z]\w*)"\s*,\s*L"([A-Za-z]\w*)"')
    implied = {  # file -> (pattern for single-key wrappers, section)
        "gpuopt.cpp": (r'IniInt\(L"(\w+)"', "gpuopt"),
        "sp.cpp": (r'\bI\(L"(\w+)"', "profiler"),
        "gpuprof.cpp": (r'\bI\(L"(\w+)"', "profiler"),
    }
    src_files = [f for ext in ("cpp", "c", "h") for f in sorted((ROOT / "mod").rglob("*." + ext))
                 if not {"tests", "build", "bin"} & set(f.relative_to(ROOT).parts[:-1])]
    for f in src_files:
        t = f.read_text(encoding="utf-8", errors="replace")
        for s, k in pair.findall(t):
            if s.lower() in sections:
                out.add((s.lower(), k.lower()))
        # keys from string arrays: armK[3] = {L"Tier30", ...}; ... I(L"VRR", armK[i], ...)
        arrays = {n: re.findall(r'L"(\w+)"', body) for n, body in re.findall(r'(\w+)\[\d*\]\s*=\s*\{([^}]*)\}', t)}
        for s, n in re.findall(r'L"([A-Za-z]\w*)"\s*,\s*(\w+)\[', t):
            if s.lower() in sections:
                out.update((s.lower(), k.lower()) for k in arrays.get(n, []))
        if f.name in implied:
            pat, s = implied[f.name]
            out.update((s, k.lower()) for k in re.findall(pat, t))
    return out


def check_keys(ini):
    commented = ini.pop("_commented")
    used = src_keys(set(ini))
    missing = sorted(f"[{s}] {k}" for s, k in used if k not in ini.get(s, set()) and (s, k) not in commented)
    unread = sorted(f"[{s}] {k}" for s in ini for k in ini[s] if (s, k) not in used)
    if missing:
        warn(f"{len(missing)} keys read by src but not in any shipped ini (undocumented; default used): {', '.join(missing)}")
    else:
        ok(f"every key read by src ({len(used)}) is in a shipped ini")
    if unread:
        warn(f"{len(unread)} shipped ini keys not found by the src scan (dead key or menu-table read): {', '.join(unread)}")


def check_ini_defaults():
    # TASK #142228: an updated install keeps its ini; mod/shared/ini_defaults.h moves changed shipped defaults forward from the
    # generated tables. A stale table (source ini / MOD_VERSION changed) or a history without the public Latest release would miss keys.
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_ini_defaults.py"), "--check"], capture_output=True, text=True)
    for line in r.stdout.splitlines():
        if line.startswith("STALE"):
            err("gen_ini_defaults: " + line)
        elif line.startswith("ok"):
            ok("gen_ini_defaults: " + line[3:])
    if r.returncode and "STALE" not in r.stdout:
        err("gen_ini_defaults.py --check failed: " + (r.stderr or r.stdout).strip()[-300:])


def check_patch_notes():
    # TASK #150390 (human #150388): the mod menu Patch notes tab is generated from the release notes; a release without its own
    # entry (MOD_VERSION) or a stale header would ship last release's notes.
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_patch_notes.py"), "--check"], capture_output=True, text=True)
    for line in r.stdout.splitlines():
        if line.startswith("STALE"):
            err("gen_patch_notes: " + line)
        elif line.startswith("ok"):
            ok("gen_patch_notes: " + line[3:])
    if r.returncode and "STALE" not in r.stdout:
        err("gen_patch_notes.py --check failed: " + (r.stderr or r.stdout).strip()[-300:])


def shipped_inis():
    """{ini name: path} of every settings file that ships (gen_modules.py: the manifests and ship.ini files)"""
    sys.path.insert(0, str(ROOT / "release"))
    import gen_modules
    return {n: p for m in gen_modules.modules(ROOT) for n, p in {**m.data, **({m.keys["ini"]: m.src / m.keys["ini"]} if m.ini_in_dll else {})}.items()
            if n.endswith(".ini") and n != "manifest.ini"}


def ini_values(path):
    """{(section, key): value}, names in lower case, a comment behind the value left out"""
    out, sec = {}, None
    for line in path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        m = SEC_RE.match(line)
        if m:
            sec = m.group(1).strip().lower()
        m = re.match(r"^\s*([A-Za-z0-9_]+)\s*=\s*([^;]*)", line)
        if m and sec:
            out.setdefault((sec, m.group(1).lower()), m.group(2).strip())
    return out


def check_profiles():
    """release/profiles.json is the record of what was measured: each key must be in one shipped ini, with the value recorded there."""
    import json
    shipped = {n: ini_values(p) for n, p in shipped_inis().items()}
    for dev, p in json.loads((ROOT / "release" / "profiles.json").read_text(encoding="utf-8")).items():
        if dev.startswith("_"):
            continue
        before = len(errors)
        for o in p["overrides"]:
            got = {n: v[(o["section"].lower(), o["key"].lower())] for n, v in shipped.items() if (o["section"].lower(), o["key"].lower()) in v}
            if not got:
                err(f"profile {dev}: [{o['section']}] {o['key']} is in no shipped ini")
            elif set(got.values()) != {o["value"]}:
                err(f"profile {dev}: [{o['section']}] {o['key']} is recorded as {o['value']}, shipped as {got}")
        if len(errors) == before:
            ok(f"profile {dev}: all {len(p['overrides'])} recorded values are what ships")
        prov = [o["key"] for o in p["overrides"] if o["status"] == "provisional"]
        if prov:
            warn(f"profile {dev}: provisional (needs the final re-test): {', '.join(prov)}")


def check_version(built=True):
    vfile = ROOT / "release" / "VERSION"
    if vfile.is_file():
        ver = vfile.read_text(encoding="utf-8", errors="replace").strip()
        if not re.fullmatch(r"\d+\.\d+\.\d+", ver):
            err(f"release\\VERSION has invalid version {ver!r}")
            return None
        ok(f"release\\VERSION is {ver}")
    else:
        src = (MOD / "src" / "dllmain.cpp").read_text(encoding="utf-8", errors="replace")
        m = re.search(r'#define MOD_VERSION "([^"]+)"', src)
        if not m:
            err("MOD_VERSION not found in src\\dllmain.cpp")
            return None
        ver = m.group(1)
    # 2.0.28+: manifest.ini Version= is read at runtime by EngineFix, Menu, Reports, and Mod Forge (no DLL recompile needed on bump).
    for name, man in (("Nioh3EngineFix", MOD / "manifest.ini"), ("tools\\reports", ROOT / "mod" / "tools" / "reports" / "manifest.ini"),
                      ("tools\\menu", ROOT / "mod" / "tools" / "menu" / "manifest.ini")):
        mv = re.search(r"(?m)^Version=(\S+)", man.read_text(encoding="utf-8", errors="replace")) if man.exists() else None
        if not mv:
            err(f"mod\\{name}\\manifest.ini has no Version=")
        elif mv.group(1) != ver:
            err(f"mod\\{name}\\manifest.ini Version={mv.group(1)} but release\\VERSION is {ver}: bump the manifest too")
        else:
            ok(f"mod\\{name}\\manifest.ini Version matches release\\VERSION {ver}")
    asi = MOD / "bin" / "Nioh3EngineFix.asi"
    if not built:
        pass
    elif not asi.exists():
        err("bin\\Nioh3EngineFix.asi missing (build.bat)")
    else:
        # EngineFix reads Version= from manifest.ini at runtime; only check its own compiled fallback MOD_VERSION matches dllmain.cpp.
        src = (MOD / "src" / "dllmain.cpp").read_text(encoding="utf-8", errors="replace")
        cm = re.search(r'#define MOD_VERSION "([^"]+)"', src)
        cver = cm.group(1) if cm else ver
        b = asi.read_bytes()
        if cver.encode() in b or cver.encode("utf-16-le") in b:
            ok(f"bin asi contains compiled fallback {cver} (runtime version from manifest.ini: {ver})")
        else:
            err(f"bin asi does not contain MOD_VERSION {cver}: stale build (run build.bat after rebasing)")
    modlog_path = ROOT / "MODLOG.md"
    if modlog_path.exists():
        modlog = modlog_path.read_text(encoding="utf-8", errors="replace")
        (ok if ver in modlog else warn)(f"MODLOG.md {'mentions' if ver in modlog else 'has no entry for'} {ver}")
    else:
        ok(f"MODLOG.md not in public tree (skipped for {ver})")
    bini = MOD / "bin" / "Nioh3EngineFix.ini"
    if built and bini.exists() and sha(bini) != sha(BASE):
        warn("bin\\Nioh3EngineFix.ini differs from the source ini (build.bat copies it; rebuild or copy)")
    return ver


def sc_dll_from(spec):
    """A DLL path, or Nioh3SoulCores.dll inside a package / staging / repo directory."""
    if spec.is_file():
        return spec
    for rel in (
        "Nioh3SoulCores.dll",
        "Mods/SoulCores/Nioh3SoulCores.dll",
        "mod/soulcores/build/Nioh3SoulCores.dll",
    ):
        cand = spec / rel
        if cand.is_file():
            return cand
    return spec / "Nioh3SoulCores.dll"


def check_soul_cores(path):
    """ERROR unless this Nioh3SoulCores.dll contains SoulCoreForms (tools plan S25: the forms left Boss Rematch)."""
    if not path.is_file():
        err(f"Soul Cores DLL missing: {path}")
        return
    sys.path.insert(0, str(ROOT / "tools" / "updater"))
    from updater import soul_cores_module
    try:
        soul_cores_module(path)
    except ValueError as exc:
        err(f"{exc} ({path})")
        return
    ok(f"Soul Cores contains SoulCoreForms ({path.name}, {path.stat().st_size} bytes)")


def run_tests():
    tests = MOD / "tests"
    cmds = [("test_patterns.py", r"ALL \d+ SITES OK")] + [(p.name, None) for p in sorted(tests.glob("run_*_harness.py"))]
    for name, must in cmds:
        try:
            r = subprocess.run([sys.executable, "-I", str(tests / name)], cwd=str(MOD), capture_output=True,
                               text=True, timeout=900)
        except subprocess.TimeoutExpired:
            err(f"{name}: timeout")
            continue
        tail = (r.stdout.strip().splitlines() or [""])[-1][:160]
        good = r.returncode == 0 and (must is None or re.search(must, r.stdout))
        (ok if good else err)(f"{name}: rc={r.returncode} | {tail}")
        if not good:
            # Keep the actual assertion/guard refusal, not just a final FAILED
            # line. In particular, sys.exit("reason") is written to stderr.
            for label, output in (("stdout", r.stdout), ("stderr", r.stderr)):
                if output.strip():
                    print(f"      {label} (last 6000 characters):\n{output[-6000:].rstrip()}")


def check_catalog_copy():
    """Audit M4: Mod Forge takes in mod/settings/catalog.json itself; a copy in its folder could only be out of date."""
    copy = ROOT / "launcher" / "shrine" / "catalog.json"
    if not (ROOT / "mod" / "settings" / "catalog.json").is_file():
        err("mod/settings/catalog.json is missing")
    elif copy.exists():
        err("launcher/shrine/catalog.json is a copy of mod/settings/catalog.json: delete it")
    else:
        ok("Mod Forge takes in mod/settings/catalog.json, there is no copy")


def main(argv):
    opt = "--sc" if "--sc" in argv else "--br" if "--br" in argv else None
    if opt:
        i = argv.index(opt)
        if i + 1 >= len(argv):
            err(f"{opt} needs Nioh3SoulCores.dll or the directory that contains it")
        else:
            check_soul_cores(sc_dll_from(pathlib.Path(argv[i + 1])))
        fail = bool(errors)
        print(f"SUMMARY {'FAIL' if fail else 'PASS'}: {len(errors)} error(s), {len(warns)} warning(s)")
        return 1 if fail else 0
    ini = {"_commented": set()}
    for name, path in sorted(shipped_inis().items()):
        one = parse_ini(path)
        ok(f"{name}: {len(one) - 1} sections, {sum(len(v) for k, v in one.items() if k != '_commented')} keys")
        for sec, keys in one.items():
            ini.setdefault(sec, set()).update(keys)
    check_keys(ini)
    check_profiles()
    check_ini_defaults()
    check_patch_notes()
    built = "--source" not in argv
    check_version(built)
    check_catalog_copy()
    if built:
        check_soul_cores(ROOT / "mod" / "soulcores" / "build" / "Nioh3SoulCores.dll")
    if "--full" in argv:
        run_tests()
    strict = "--strict" in argv
    fail = bool(errors) or (strict and bool(warns))
    print(f"SUMMARY {'FAIL' if fail else 'PASS'}: {len(errors)} error(s), {len(warns)} warning(s)"
          + (" [strict]" if strict else ""))
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
