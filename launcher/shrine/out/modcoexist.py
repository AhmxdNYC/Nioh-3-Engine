"""Mod coexistence for the Nioh 3 game folder (human #195021).

Finds other DLL mods in the game folder (ReShade, RenoDX add-ons, OptiScaler, Special K, other ASI loaders and
ASI mods), works out the clashes with our ASI loader (dinput8.dll = Ultimate ASI Loader, UAL) and fixes the ones
that have a known, reversible fix. Everything it changes is backed up and listed in coexist.json, and --undo puts
the old bytes back. Standard library only; imported by install_mod.py and runnable on its own:

    py modcoexist.py --game-dir "<folder with Nioh3.exe>"            # report only
    py modcoexist.py --game-dir "<...>" --apply --backup-dir <dir>   # report and fix
    py modcoexist.py --game-dir "<...>" --undo <dir>/coexist.json

Why these rules (offline proof in notes/mod-coexist-195021.md):
- Nioh3.exe imports DINPUT8.dll directly, so UAL as dinput8.dll is loaded with the exe. libxess.dll, libxess_fg.dll
  and libxell.dll import dxgi.dll directly, so a dxgi.dll proxy also loads at process start, before NVIDIA
  Streamline (sl.interposer.dll) sets up. d3d12.dll is only delay-loaded (xess) or loaded later through Streamline,
  so a d3d12.dll proxy loads when the game creates its D3D12 device.
- UAL's default (DontLoadFromDllMain=1) waits for the game's own code to call one of the kernel32 functions it
  patched in the import tables; DontLoadFromDllMain=0 loads every ASI inside dinput8.dll's DllMain, before Steam's
  DRM stub has decrypted Nioh3.exe's code. Our ASIs wait for the decrypted code in both modes (CamKi from 1.9.15).
- A user report (#195021): ReShade as dxgi.dll does not hook DLSS-NR (RenoDX); renaming it d3d12.dll fixes that
  but the Skill Mod then only loads with [GlobalSets] DontLoadFromDllMain=0 in dinput8.ini.
- Those two edits run only when that setup is identified: UAL as dinput8.dll, Nioh3SkillMod.asi, ReShade, and a
  RenoDX DLSS-NR add-on. Any other proxy is left alone and named in the report. An INI is rewritten only when its
  encoding round-trips; the BOM and every other line stay, and a duplicate key is skipped.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys

# Proxy names Ultimate ASI Loader (and most DLL mods) can be loaded as. Lower case.
PROXY_NAMES = ("dinput8.dll", "dxgi.dll", "d3d12.dll", "d3d11.dll", "d3d9.dll", "version.dll", "winmm.dll",
               "winhttp.dll", "wininet.dll", "dbghelp.dll", "dsound.dll", "xinput1_3.dll", "xinput1_4.dll",
               "xinput9_1_0.dll", "dinput.dll", "msacm32.dll", "msvfw32.dll")
OUR_ASIS = ("Nioh3EngineFix.asi", "Nioh3BossRematch.asi", "Nioh3Training.asi", "Nioh3CamKiProbe.asi")
ASI_DIRS = ("", "scripts", "plugins", "update")  # UAL loads *.asi from the folder and these subfolders
LOADER_INI_DIRS = ("", "scripts", "plugins", "update")
DONT_KEY = "DontLoadFromDllMain"

# Byte signatures, checked in this order (OptiScaler embeds ReShade strings, so it goes first).
SIGNATURES = (
    ("ual", (b"Ultimate-ASI-Loader", b"IsUltimateASILoader", b"ThirteenAG", "Ultimate ASI Loader".encode("utf-16-le"))),
    ("optiscaler", (b"OptiScaler",)),
    ("specialk", (b"SpecialK", b"Special K")),
    ("reshade", (b"reshade.me", b"crosire", b"ReShade64", "ReShade".encode("utf-16-le"))),
    ("dxvk", (b"dxvk", b"vkd3d")),
)
CHAINABLE = ("reshade", "optiscaler", "specialk", "dxvk")  # known non-UAL proxies that work as <name>Hooked.dll
KIND_NAMES = {"ual": "Ultimate ASI Loader", "optiscaler": "OptiScaler", "specialk": "Special K", "reshade": "ReShade",
              "dxvk": "DXVK/VKD3D", "microsoft": "Microsoft system DLL", "unknown": "unknown DLL"}
RENODX = re.compile(r"(?i)^renodx.*\.addon(64)?$")


def sha256(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def classify(data):
    """Kind of a proxy DLL from its bytes: ual, optiscaler, specialk, reshade, dxvk, microsoft or unknown."""
    for kind, needles in SIGNATURES:
        if any(n in data for n in needles):
            return kind
    if "Microsoft Corporation".encode("utf-16-le") in data:
        return "microsoft"
    return "unknown"


def _ini_text(data):
    """Strict, reversible decoding. A BOM determines UTF-16 byte order. Anything else is refused."""
    if data.startswith((b"\xff\xfe\x00\x00", b"\x00\x00\xfe\xff")):
        raise ValueError("unsupported INI encoding")
    for bom, codec in ((b"\xef\xbb\xbf", "utf-8"), (b"\xff\xfe", "utf-16-le"), (b"\xfe\xff", "utf-16-be"), (b"", "utf-8")):
        if not data.startswith(bom):
            continue
        try:
            text = data[len(bom):].decode(codec)
        except UnicodeDecodeError as error:
            raise ValueError("unsupported INI encoding") from error
        if "\0" in text:
            raise ValueError("unsupported INI encoding")
        return bom, codec, text
    raise ValueError("unsupported INI encoding")


def _ini_bytes(old, section, key, value):
    """Bytes after one key change. Refuses a file whose encoding would not come back unchanged."""
    bom, codec, text = _ini_text(old or b"")
    if old is not None and bom + text.encode(codec) != old:
        raise ValueError("INI encoding does not round-trip")
    return bom + ini_set(text, section, key, value).encode(codec)


def _ini_read(path):
    _, _, text = _ini_text(Path(path).read_bytes())
    out, sec = {}, ""
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line[0] in ";#":
            continue
        if line.startswith("[") and "]" in line:
            sec = line[1:line.index("]")].strip().lower()
            if sec == "globalsets" and sec in out:
                raise ValueError("duplicate GlobalSets section")
            out.setdefault(sec, {})
        elif "=" in line:
            k, v = line.split("=", 1)
            k = k.strip().lower()
            keys = out.setdefault(sec, {})
            if sec == "globalsets" and k == DONT_KEY.lower() and k in keys:
                raise ValueError("duplicate " + DONT_KEY)
            keys[k] = v.split(";", 1)[0].strip()
    return out


def ini_set(text, section, key, value):
    """Set a single value, retaining spelling, spacing, comments and line endings."""
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.splitlines(keepends=True)
    sec, sec_at, key_at = None, None, None
    for i, raw in enumerate(lines):
        line = raw.strip()
        if line.startswith("[") and "]" in line:
            sec = line[1:line.index("]")].strip().lower()
            if sec == section.lower():
                if sec_at is not None:
                    raise ValueError("duplicate " + section + " section")
                sec_at = i
            continue
        if sec == section.lower() and "=" in line and line[:1] not in ";#":
            if line.split("=", 1)[0].strip().lower() == key.lower():
                if key_at is not None:
                    raise ValueError("duplicate " + key)
                key_at = i
    new = f"{key}={value}"
    if key_at is not None:
        prefix, _, tail = lines[key_at].partition("=")
        match = re.fullmatch(r"([ \t]*)([^;\r\n]*?)([ \t]*(?:;[^\r\n]*)?[\r\n]*)", tail)
        if not match:
            raise ValueError("unrecognized INI assignment")
        lines[key_at] = prefix + "=" + match[1] + value + match[3]
    elif sec_at is not None:
        if not lines[sec_at].endswith(("\n", "\r")):
            lines[sec_at] += nl
        lines.insert(sec_at + 1, new + nl)
    else:
        if lines and not lines[-1].endswith(("\n", "\r")):
            lines[-1] += nl
        if lines:
            lines.append(nl)
        lines += [f"[{section}]{nl}", new + nl]
    return "".join(lines)


def scan(game):
    """Everything relevant in the game folder. Pure read."""
    game = Path(game)
    present = {p.name.lower(): p for p in game.iterdir() if p.is_file()} if game.is_dir() else {}
    proxies = {}
    for name in PROXY_NAMES:
        p = present.get(name)
        if p is not None:
            proxies[name] = {"path": p.name, "kind": classify(p.read_bytes()), "sha256": sha256(p)}
    chained = {}
    for name in PROXY_NAMES:
        hooked = name[:-4] + "hooked.dll"
        if hooked in present:
            chained[name] = {"path": present[hooked].name, "kind": classify(present[hooked].read_bytes())}
    asis = []
    for d in ASI_DIRS:
        folder = game / d if d else game
        if folder.is_dir():
            asis += [(Path(d) / p.name).as_posix() for p in sorted(folder.iterdir()) if p.is_file() and p.suffix.lower() == ".asi"]
    addons = sorted(p.name for p in game.iterdir() if p.is_file() and p.suffix.lower() in (".addon", ".addon64")) if game.is_dir() else []
    loader_inis, ini_errors = {}, []

    def read_ini(path):
        name = path.relative_to(game).as_posix()
        try:
            loader_inis[name] = _ini_read(path).get("globalsets", {})
        except (ValueError, OSError) as error:
            ini_errors.append(f"{name}: {error}")

    for name, info in proxies.items():
        if info["kind"] == "ual":
            ini = name[:-4] + ".ini"
            if ini in present:
                read_ini(present[ini])
    for d in LOADER_INI_DIRS:
        p = (game / d / "global.ini") if d else game / "global.ini"
        if p.is_file():
            read_ini(p)
    return {"proxies": proxies, "chained": chained, "asis": asis, "addons": addons,
            "renodx": [a for a in addons if RENODX.match(a)], "loader_inis": loader_inis, "ini_errors": ini_errors,
            "streamline": "sl.interposer.dll" in present, "reshade_ini": "reshade.ini" in present}


def plan(state, loader="dinput8.dll"):
    """Actions and plain-English notices for a scan. Pure function (unit tested).

    Actions: {"op": "ini", "file", "section", "key", "value", "why"}, {"op": "rename"|"copy", "src", "dst", "why"}."""
    actions, notices = [], []
    px = state["proxies"]
    kind = lambda n: px.get(n, {}).get("kind")
    uals = sorted(n for n, i in px.items() if i["kind"] == "ual")
    # 1) Two ASI loaders load every ASI twice (the second copy only skips the import-table hooks).
    extra = [n for n in uals if n != loader]
    if extra:
        notices.append(f"Two ASI loaders: {', '.join([loader] + extra)} are both Ultimate ASI Loader. Every .asi mod can load "
                       f"twice. Keep {loader} and delete {', '.join(extra)} (our installer does not delete other mods' files).")
    # 2) ReShade as dxgi.dll with RenoDX add-ons: move it to d3d12.dll (the fix in #195021), when that name is free.
    reshade_dxgi = kind("dxgi.dll") == "reshade"
    reshade_d3d12 = kind("d3d12.dll") == "reshade"
    skill = any(Path(path).name.lower() == "nioh3skillmod.asi" for path in state["asis"])
    dlss_nr = any(re.fullmatch(r"renodx[-_]dlss[-_]nr\.addon(?:64)?", name, re.I)
                  for name in state["renodx"])
    can_move = reshade_dxgi and "d3d12.dll" not in px
    known_setup = (uals == ["dinput8.dll"] and loader == "dinput8.dll" and skill and dlss_nr
                   and (can_move or (reshade_d3d12 and "dxgi.dll" not in px)))
    if known_setup and not state.get("ini_errors"):
        if can_move:
            actions.append({"op": "rename", "src": px["dxgi.dll"]["path"], "dst": "d3d12.dll",
                            "why": "reported Skill Mod and RenoDX DLSS-NR setup"})
        for f in dont_load_fixes(state["loader_inis"], loader, "0"):
            actions.append({"op": "ini", "file": f, "section": "GlobalSets", "key": DONT_KEY, "value": "0",
                            "why": "reported Skill Mod and RenoDX DLSS-NR setup"})
    elif reshade_dxgi or kind("d3d12.dll"):
        found = []
        if reshade_dxgi:
            found.append("dxgi.dll is ReShade")
        d3d12_kind = kind("d3d12.dll")
        if d3d12_kind:
            found.append("d3d12.dll is " + KIND_NAMES.get(d3d12_kind, d3d12_kind))
        why = []
        if not known_setup:
            why.append("reported mod combination could not be confirmed")
        why.extend(state.get("ini_errors") or [])
        notices.append("Leaving proxy names and loader settings unchanged (" + "; ".join(found) + "): " + "; ".join(why))
    # 4) A foreign dinput8.dll would be replaced by ours. A known other proxy is kept working behind UAL as
    #    dinput8Hooked.dll (UAL loads <name>Hooked.dll as the real DLL); anything else is backed up and named.
    if loader in px and kind(loader) not in ("ual", "microsoft") and loader not in state["chained"]:
        hooked = loader[:-4] + "Hooked.dll"
        if kind(loader) in CHAINABLE:
            actions.append({"op": "copy", "src": px[loader]["path"], "dst": hooked,
                            "why": f"{KIND_NAMES[kind(loader)]} was {loader}; the ASI loader takes that name and loads it as {hooked}"})
        else:
            notices.append(f"{loader} here was not an ASI loader we know; it is replaced by ours and kept in the backup. "
                           f"If another mod needs it, rename that backup to {hooked} next to Nioh3.exe.")
    # 5) Our ASIs in more than one UAL folder load twice.
    for asi in OUR_ASIS:
        where = [a for a in state["asis"] if a.lower().rsplit("/", 1)[-1] == asi.lower()]
        if len(where) > 1:
            notices.append(f"{asi} is in more than one place ({', '.join(where)}); keep only the one next to Nioh3.exe.")
    # 6) OptiScaler and ReShade both present: OptiScaler loads ReShade itself when it is ReShade64.dll.
    kinds = {i["kind"] for i in px.values()}
    if {"optiscaler", "reshade"} <= kinds:
        notices.append("OptiScaler and ReShade are both proxy DLLs. OptiScaler can load ReShade itself: rename ReShade "
                       "to ReShade64.dll so only one of them is the proxy.")
    return actions, notices


def dont_load_fixes(loader_inis, loader, want):
    """Loader ini files to rewrite so UAL sees DontLoadFromDllMain=want: the dll-named ini (created if missing) unless
    it already says want, plus every global.ini that sets a different value. UAL reads all of them."""
    target = loader[:-4] + ".ini"
    key = DONT_KEY.lower()
    target = next((f for f in loader_inis if f.lower() == target), target)
    out = [f for f, gs in loader_inis.items() if f != target and key in gs and gs[key] != want]
    if loader_inis.get(target, {}).get(key) != want:
        out.insert(0, target)
    return out


def _drop_temp(tmp):
    if tmp.exists():
        try:
            tmp.unlink()
        except OSError:
            pass


def _commit_bytes(target, data):
    tmp = target.with_name(target.name + ".coexist.tmp")
    try:
        tmp.write_bytes(data)
        os.replace(tmp, target)
    finally:
        _drop_temp(tmp)


def _commit_copy(src, dst):
    tmp = dst.with_name(dst.name + ".coexist.tmp")
    try:
        shutil.copyfile(src, tmp)
        os.replace(tmp, dst)
    finally:
        _drop_temp(tmp)


def apply(game, actions, backup_dir):
    """Carry out plan() actions with a byte-exact backup. Returns the journal written to backup_dir/coexist.json.

    Every INI rewrite is checked before the first rename or write. A file that cannot be updated safely stops the
    whole change, so a proxy is never renamed and then left with a broken loader INI."""
    game, backup_dir = Path(game), Path(backup_dir)
    ready = []
    for a in actions:
        if a["op"] == "ini":
            target = game / a["file"]
            old = target.read_bytes() if target.is_file() else None
            try:
                new = _ini_bytes(old, a["section"], a["key"], a["value"])
            except ValueError as error:
                raise RuntimeError(f"not changing {a['file']}: {error}") from error
            ready.append((old, new))
        elif a["op"] in ("copy", "rename"):
            src, dst = game / a["src"], game / a["dst"]
            if not src.is_file():
                raise RuntimeError(f"{a['src']} is missing")
            if dst.exists():
                raise RuntimeError(f"{a['dst']} already exists; not {a['op']}ing {a['src']}")
            ready.append((None, None))
        else:
            raise ValueError(a["op"])
    backup_dir.mkdir(parents=True, exist_ok=True)
    journal = {"version": 1, "game": str(game), "utc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "done": []}
    jpath = backup_dir / "coexist.json"

    def save():
        tmp = jpath.with_suffix(".new")
        tmp.write_text(json.dumps(journal, indent=2), encoding="utf-8")
        os.replace(tmp, jpath)

    save()
    for a, (old, new) in zip(actions, ready):
        if a["op"] == "ini":
            target = game / a["file"]
            entry = {"op": "ini", "file": a["file"], "before": None, "created": old is None}
            if old is not None:
                keep = backup_dir / "coexist-before" / a["file"]
                keep.parent.mkdir(parents=True, exist_ok=True)
                keep.write_bytes(old)
                entry["before"] = hashlib.sha256(old).hexdigest()
            _commit_bytes(target, new)
            entry["after"] = hashlib.sha256(new).hexdigest()
        elif a["op"] == "copy":
            src, dst = game / a["src"], game / a["dst"]
            if dst.exists():
                raise RuntimeError(f"{a['dst']} already exists; not copying {a['src']}")
            entry = {"op": "copy", "src": a["src"], "dst": a["dst"], "sha256": sha256(src)}
            _commit_copy(src, dst)
        elif a["op"] == "rename":
            src, dst = game / a["src"], game / a["dst"]
            if dst.exists():
                raise RuntimeError(f"{a['dst']} already exists; not renaming {a['src']}")
            entry = {"op": "rename", "src": a["src"], "dst": a["dst"], "sha256": sha256(src)}
            os.replace(src, dst)
        else:
            raise ValueError(a["op"])
        entry["why"] = a["why"]
        journal["done"].append(entry)
        save()
    return journal


def undo(journal_path):
    """Reverse apply(): only files that still hold the bytes we wrote are touched; others are reported."""
    jpath = Path(journal_path)
    journal = json.loads(jpath.read_text(encoding="utf-8"))
    game, out = Path(journal["game"]), []
    for e in reversed(journal["done"]):
        if e["op"] == "ini":
            target = game / e["file"]
            if not target.is_file() or sha256(target) != e["after"]:
                out.append(f"left {e['file']}: changed since the fix")
                continue
            if e["created"]:
                target.unlink()
            else:
                target.write_bytes((jpath.parent / "coexist-before" / e["file"]).read_bytes())
            out.append(f"restored {e['file']}")
        elif e["op"] == "copy":
            dst = game / e["dst"]
            if dst.is_file() and sha256(dst) == e["sha256"]:
                dst.unlink()
                out.append(f"removed {e['dst']}")
            else:
                out.append(f"left {e['dst']}: changed since the fix")
        else:
            src, dst = game / e["src"], game / e["dst"]
            if not dst.is_file() or src.exists() or sha256(dst) != e["sha256"]:
                out.append(f"left {e['dst']}: changed since the fix")
                continue
            os.replace(dst, src)
            out.append(f"renamed {e['dst']} back to {e['src']}")
    return out


def describe(state):
    """Short plain lines: what is installed next to the mod."""
    lines = []
    for name, i in sorted(state["proxies"].items()):
        lines.append(f"{name}: {KIND_NAMES.get(i['kind'], i['kind'])}")
    for name, i in sorted(state["chained"].items()):
        lines.append(f"{i['path']}: {KIND_NAMES.get(i['kind'], i['kind'])} (chained behind {name})")
    other = [a for a in state["asis"] if a.rsplit("/", 1)[-1] not in OUR_ASIS]
    if other:
        lines.append("other ASI mods: " + ", ".join(other))
    if state["addons"]:
        lines.append("ReShade add-ons: " + ", ".join(state["addons"]))
    return lines


def check_and_fix(game, backup_dir, do_apply=True, log=print, ops=None, report_file=True):
    """install_mod.py entry: scan, plan, apply the actions whose op is in `ops` (all when None) and write
    Nioh3ModCoexist.txt next to the game. Returns (actions, notices) for the selected ops."""
    state = scan(game)
    actions, notices = plan(state)
    if ops is not None:
        actions = [a for a in actions if a["op"] in ops]
    journal = apply(game, actions, backup_dir) if (do_apply and actions and backup_dir) else None
    report = ["Nioh 3 mod coexistence check (" + datetime.datetime.now().strftime("%Y-%m-%d %H:%M") + ")"]
    report += ["Found: " + x for x in describe(state)] or ["Found: no other DLL mods"]
    for a in actions:
        what = (f"set [{a['section']}] {a['key']}={a['value']} in {a['file']}" if a["op"] == "ini"
                else f"{'renamed' if a['op'] == 'rename' else 'copied'} {a['src']} to {a['dst']}")
        report.append(("Fixed: " if journal else "Would fix: ") + what + " - " + a["why"])
    report += ["Note: " + n for n in notices]
    if journal:
        report.append(f"Undo: py modcoexist.py --undo \"{Path(backup_dir) / 'coexist.json'}\"")
    if report_file:
        try:
            (Path(game) / "Nioh3ModCoexist.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
        except OSError:
            pass
    for line in report[1:]:
        log(line)
    return actions, notices


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--game-dir", type=Path)
    ap.add_argument("--apply", action="store_true", help="carry out the fixes (backup in --backup-dir)")
    ap.add_argument("--backup-dir", type=Path)
    ap.add_argument("--undo", type=Path, help="coexist.json from an earlier --apply")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    if a.undo:
        for line in undo(a.undo):
            print(line)
        return 0
    if not a.game_dir or not (a.game_dir / "Nioh3.exe").is_file():
        ap.error("--game-dir must be the folder with Nioh3.exe")
    if a.json:
        state = scan(a.game_dir)
        acts, notes = plan(state)
        print(json.dumps({"state": state, "actions": acts, "notices": notes}, indent=2))
        return 0
    if a.apply and not a.backup_dir:
        ap.error("--apply needs --backup-dir")
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    check_and_fix(a.game_dir, (a.backup_dir / ("coexist-" + stamp)) if a.backup_dir else None, do_apply=a.apply)
    return 0


if __name__ == "__main__":
    sys.exit(main())
