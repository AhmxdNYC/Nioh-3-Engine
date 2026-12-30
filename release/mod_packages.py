"""Build, verify, and incrementally update standalone individual mod & pack ZIPs (#226291).

Each shipped mod (Mods/* or Performance/*) and each curated pack gets its own self-contained
downloadable ZIP containing:
  - Core runtime: dinput8.dll, LICENSE-UltimateASILoader.txt, Nioh3Engine.asi, Common/Core.dll
  - Transitive hidden tools required by the mod(s) (Uses= / Requires= in manifest.ini) plus
    Menu (and its UI/Input/GameState/Present/Reports/Trips tools) so the F10 mod menu works standalone
  - The mod(s)' own DLL(s), manifest.ini, default .ini/.ini.default, data tables, and helpers
  - A tailored INSTALL.txt and deterministic SHA256SUMS.txt

Deterministic ZipInfo timestamps ensure unchanged mods/packs produce identical SHA-256 bytes across
releases, so both the fast-path packager (tools/fastrel/package.py) and GitHub publisher
(release/publish_github.py -> rolling pre-release `mods-latest`) reuse unchanged zips without
rebuilding or re-uploading them.

CLI:
  py -I release/mod_packages.py build --from-zip Nioh3-X.Y.Z-manual-setup.zip --out DIR/mods [--version X.Y.Z] [--prev-dir PREV_MODS]
  py -I release/mod_packages.py check DIR/mods
  py -I release/mod_packages.py notes --version X.Y.Z
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO = "AhmxdNYC/Nioh-3-Engine"
MODS_TAG = "mods-latest"
MANIFEST_NAME = "mods-manifest.json"
SUMS_NAME = "SHA256SUMS.txt"
FIXED_DATE = (2020, 1, 1, 0, 0, 0)

# Core files every standalone mod or pack ZIP needs so extracting next to Nioh3.exe works out of the box.
CORE_FILES = (
    "dinput8.dll",
    "LICENSE-UltimateASILoader.txt",
    "Nioh3Engine.asi",
    "Common/Core.dll",
)
# Hidden tools always included so F10 Mod Menu & diagnostics work standalone on any single mod/pack.
ALWAYS_TOOLS = ("Menu", "Reports")

# Curated topic packs matching README.md's sections, in addition to the default packs from
# launcher/forge-core/default_packs.ini ([Nioh 3 Engine Fix] and [Engine Fix Side Mods]).
# Each tuple: (slug, title, description, member_mod_names)
CATEGORY_PACKS = (
    (
        "BossModes",
        "Boss Practice & Fight Modes",
        "Training lab, Boss Rush, Roguelike, Combo Trials, Carnage Select, Enemy Encounters, Jumpscare, and Boss Insert.",
        ("Training", "BossRush", "Roguelike", "ComboTrials", "Carnage", "EnemyAI", "Jumpscare", "BossInsert"),
    ),
    (
        "Combat",
        "Combat Pack",
        "Soul Cores yokai forms, Combat Flow (cancel/Mist/block/Extra Weapons), and Heavier Movement.",
        ("SoulCores", "CombatFlow", "HeavierMovement"),
    ),
    (
        "Meters",
        "Meters & Displays Pack",
        "Frame Meter, DPS Meter, Style Meter, Attack Names, and Arts Proficiency HUD.",
        ("FrameMeter", "DpsMeter", "StyleMeter", "AttackNames", "ArtsProficiency"),
    ),
    (
        "Visuals",
        "Visuals & Camera Pack",
        "Outfits, Combat Colors, Color Filters & Look, Weather & Time of Day, and Camera Customization.",
        ("Outfits", "CombatColors", "ColorFilters", "Weather", "CamKi"),
    ),
    (
        "QoL",
        "Quality of Life Pack",
        "Save Slots, Less Waiting (skip intros/prompts), Audio, and Mod Combos.",
        ("Saves", "SkipLoadPrompt", "Audio", "ModCombos"),
    ),
)

DEFAULT_PACK_SLUGS = {
    "Nioh 3 Engine Fix": ("EngineFix", "Performance pack: Engine Fix, Fast Loading & Streaming, Frame Pacing & 120 FPS, Shader Optimizer & VRS, and Freeze Diagnostics."),
    "Engine Fix Side Mods": ("SideMods", "All gameplay, combat, boss modes, meters, visual, and quality-of-life side mods in one pack."),
}


def _load_sibling(name: str, rel_path: str):
    spec = importlib.util.spec_from_file_location(name, ROOT / rel_path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _sha_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for blk in iter(lambda: f.read(1 << 20), b""):
            h.update(blk)
    return h.hexdigest()


def _link_or_copy(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists():
        dst.unlink()
    try:
        os.link(src, dst)
    except OSError:
        shutil.copy2(src, dst)


def _mod_display_name(mod) -> str:
    return mod.keys.get("displayname") or mod.keys.get("tab") or re.sub(r"(?<=[a-z0-9])(?=[A-Z])", " ", mod.name)


def _mod_description(mod) -> str:
    return mod.keys.get("description") or f"{_mod_display_name(mod)} mod for Nioh 3."


def _parse_dep_list(raw: str) -> list[str]:
    return [x.strip() for x in (raw or "").split(",") if x.strip()]


def resolve_tools(mod_names: list[str], by_name: dict) -> list[str]:
    """Transitive closure of hidden Tool=1 modules needed by mod_names (plus ALWAYS_TOOLS)."""
    needed = set()
    stack = list(ALWAYS_TOOLS)
    for mn in mod_names:
        m = by_name.get(mn)
        if m:
            stack.extend(_parse_dep_list(m.keys.get("requires", "")))
            stack.extend(_parse_dep_list(m.keys.get("uses", "")))
    while stack:
        cur = stack.pop()
        if cur in needed:
            continue
        m = by_name.get(cur)
        if not m or not m.tool:
            continue
        needed.add(cur)
        stack.extend(_parse_dep_list(m.keys.get("requires", "")))
        stack.extend(_parse_dep_list(m.keys.get("uses", "")))
    return sorted(needed)


def catalog(repo: Path = ROOT) -> dict:
    """Return the complete catalog of packs and individual mods derived from manifests + default_packs.ini."""
    gm = _load_sibling("gen_modules_mp", "release/gen_modules.py")
    shipped = [m for m in gm.every_module(repo) if m.shipped]
    by_name = {m.name: m for m in shipped}
    user_mods = [m for m in shipped if not m.tool and not m.hidden]
    user_mod_names = {m.name for m in user_mods}

    packs = []
    seen_slugs = set()

    # 1. Default packs from launcher/forge-core/default_packs.ini
    for pname, items in gm.default_packs(shipped, repo):
        slug, desc = DEFAULT_PACK_SLUGS.get(
            pname,
            (re.sub(r"[^A-Za-z0-9]+", "", pname), f"{pname} pack."),
        )
        members = []
        for item in items:
            base = item.split("/", 1)[0]
            if base in user_mod_names and base not in members:
                members.append(base)
        if not members or slug in seen_slugs:
            continue
        seen_slugs.add(slug)
        packs.append({
            "kind": "pack",
            "slug": slug,
            "file": f"Nioh3-Pack-{slug}.zip",
            "title": pname,
            "description": desc,
            "modules": members,
            "tools": resolve_tools(members, by_name),
        })

    # 2. Category packs matching README.md
    for slug, title, desc, raw_members in CATEGORY_PACKS:
        members = [n for n in raw_members if n in user_mod_names]
        if not members or slug in seen_slugs:
            continue
        seen_slugs.add(slug)
        packs.append({
            "kind": "pack",
            "slug": slug,
            "file": f"Nioh3-Pack-{slug}.zip",
            "title": title,
            "description": desc,
            "modules": members,
            "tools": resolve_tools(members, by_name),
        })

    # 3. One standalone ZIP per shipped non-tool mod
    mods = []
    for m in sorted(user_mods, key=lambda x: x.name.lower()):
        mods.append({
            "kind": "mod",
            "slug": m.name,
            "file": f"Nioh3-Mod-{m.name}.zip",
            "title": _mod_display_name(m),
            "description": _mod_description(m),
            "modules": [m.name],
            "tools": resolve_tools([m.name], by_name),
        })

    return {"packs": packs, "mods": mods, "by_name": by_name}


def _install_txt(entry: dict, version: str) -> bytes:
    what = "mod pack" if entry["kind"] == "pack" else "standalone mod"
    mod_list = ", ".join(entry["modules"])
    lines = [
        f"{entry['title']} ({what}) - Nioh 3 Engine v{version}",
        "",
        entry["description"],
        f"Included: {mod_list}",
        "",
        "This zip is self-contained: it includes the ASI loader (dinput8.dll), Nioh3Engine.asi,",
        "Common/Core.dll, the F10 in-game mod menu, and all helper tools this download needs.",
        "",
        "Install (Windows):",
        "  1. Close Nioh 3.",
        "  2. Extract EVERY file and folder from this zip into your Nioh 3 game folder (next to Nioh3.exe).",
        "     (If you already have Nioh 3 Mod Forge installed, you can also drag and drop this zip into it.)",
        "  3. Start Nioh 3 and press F10 (or Start x3 on controller) to open the mod menu.",
        "",
        "Install (Linux / Steam Deck / ROG Ally - Proton):",
        "  1. Extract EVERY file and folder from this zip into your Nioh 3 game folder (next to Nioh3.exe).",
        '  2. Set Steam launch options to:  WINEDLLOVERRIDES="dinput8=n,b" %command%',
        "",
        "Want automatic updates, all mods, presets, and outfit management?",
        f"Download Nioh 3 Mod Forge / Setup from: https://github.com/{REPO}/releases/latest",
        "Play offline. Do not combine with Lyall's Nioh3Fix.",
        "",
    ]
    return "\n".join(lines).encode("utf-8")


def _package_members(entry: dict, by_name: dict, pool: dict[str, bytes], version: str) -> dict[str, bytes]:
    """Collect exact {zip_rel_path: bytes} for one mod or pack ZIP from the verified full-install pool."""
    files = {}
    for rel in CORE_FILES:
        if rel not in pool:
            raise ValueError(f"{entry['file']}: missing required core file {rel} in source pool")
        files[rel] = pool[rel]
    for mod_name in list(entry["modules"]) + list(entry["tools"]):
        m = by_name[mod_name]
        for rel in sorted(m.files()):
            if rel not in pool:
                raise ValueError(f"{entry['file']}: missing module file {rel} in source pool")
            files[rel] = pool[rel]
    files["INSTALL.txt"] = _install_txt(entry, version)
    return files


def _content_key(files: dict[str, bytes]) -> str:
    """Order-independent hash of member names + raw bytes (excluding version-tagged INSTALL.txt? No:
    INSTALL.txt excludes version? Better: keep INSTALL.txt version-agnostic in the key? Wait — if
    INSTALL.txt carries vX.Y.Z, every zip would rebuild on every version bump! So keep INSTALL.txt
    version-free so UNCHANGED mods/packs stay 100% BYTE-IDENTICAL across releases!)"""
    h = hashlib.sha256()
    for name in sorted(files):
        h.update(name.encode("utf-8"))
        h.update(b"\0")
        h.update(_sha(files[name]).encode("ascii"))
        h.update(b"\n")
    return h.hexdigest()


def _install_txt_stable(entry: dict) -> bytes:
    """Version-free INSTALL.txt so unchanged individual mods & packs keep the exact same SHA-256 across releases."""
    what = "mod pack" if entry["kind"] == "pack" else "standalone mod"
    mod_list = ", ".join(entry["modules"])
    lines = [
        f"{entry['title']} ({what}) - Nioh 3 Engine",
        "",
        entry["description"],
        f"Included: {mod_list}",
        "",
        "This zip is self-contained: it includes the ASI loader (dinput8.dll), Nioh3Engine.asi,",
        "Common/Core.dll, the F10 in-game mod menu, and all helper tools this download needs.",
        "",
        "Install (Windows):",
        "  1. Close Nioh 3.",
        "  2. Extract EVERY file and folder from this zip into your Nioh 3 game folder (next to Nioh3.exe).",
        "     (If you already have Nioh 3 Mod Forge installed, you can also drag and drop this zip into it.)",
        "  3. Start Nioh 3 and press F10 (or Start x3 on controller) to open the mod menu.",
        "",
        "Install (Linux / Steam Deck / ROG Ally - Proton):",
        "  1. Extract EVERY file and folder from this zip into your Nioh 3 game folder (next to Nioh3.exe).",
        '  2. Set Steam launch options to:  WINEDLLOVERRIDES="dinput8=n,b" %command%',
        "",
        "Want automatic updates, all mods, presets, and outfit management?",
        f"Download Nioh 3 Mod Forge / Setup from: https://github.com/{REPO}/releases/latest",
        "Play offline. Do not combine with Lyall's Nioh3Fix.",
        "",
    ]
    return "\n".join(lines).encode("utf-8")


def _write_deterministic_zip(dst: Path, files: dict[str, bytes]) -> str:
    """Write a deterministic zip (fixed timestamps, sorted entries, internal SHA256SUMS.txt) and return its sha256."""
    all_files = dict(files)
    all_files[SUMS_NAME] = "".join(
        f"{_sha(data)}  {name}\n" for name, data in sorted(all_files.items())
    ).encode("utf-8")
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(dst.name + ".tmp")
    try:
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for name in sorted(all_files):
                zi = zipfile.ZipInfo(filename=name, date_time=FIXED_DATE)
                zi.compress_type = zipfile.ZIP_DEFLATED
                zi.external_attr = 0o644 << 16
                z.writestr(zi, all_files[name])
        with zipfile.ZipFile(tmp) as z:
            if z.testzip() is not None:
                raise ValueError(f"CRC check failed on {dst.name}")
        os.replace(tmp, dst)
    finally:
        if tmp.exists():
            tmp.unlink()
    return _sha_file(dst)


def _load_prev_index(prev_dir: Path | None) -> dict[str, dict]:
    """Load previous mods-manifest.json from prev_dir (if present and valid) -> {filename: entry}."""
    if not prev_dir:
        return {}
    p = Path(prev_dir) / MANIFEST_NAME
    if not p.is_file():
        return {}
    try:
        doc = json.loads(p.read_text(encoding="utf-8"))
        out = {}
        for section in ("packs", "mods"):
            for item in doc.get(section, ()):
                if item.get("file") and item.get("content_key") and item.get("sha256"):
                    out[item["file"]] = item
        return out
    except (OSError, ValueError):
        return {}


def build_from_pool(
    pool: dict[str, bytes],
    out_dir: Path,
    version: str,
    prev_dir: Path | None = None,
    repo: Path = ROOT,
    log=print,
) -> dict:
    """Build all individual mod & pack ZIPs into out_dir, reusing unchanged ZIPs from prev_dir when possible."""
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    cat = catalog(repo)
    by_name = cat["by_name"]
    prev_idx = _load_prev_index(prev_dir)

    rebuilt, reused = [], []
    sums = {}
    manifest_packs, manifest_mods = [], []

    for section, dest_list in ((cat["packs"], manifest_packs), (cat["mods"], manifest_mods)):
        for entry in section:
            files = {}
            for rel in CORE_FILES:
                if rel not in pool:
                    raise ValueError(f"{entry['file']}: missing required core file {rel} in source pool")
                files[rel] = pool[rel]
            for mod_name in list(entry["modules"]) + list(entry["tools"]):
                m = by_name[mod_name]
                for rel in sorted(m.files()):
                    if rel not in pool:
                        raise ValueError(f"{entry['file']}: missing module file {rel} in source pool")
                    files[rel] = pool[rel]
            files["INSTALL.txt"] = _install_txt_stable(entry)

            ck = _content_key(files)
            dst = out_dir / entry["file"]
            prev_item = prev_idx.get(entry["file"])
            prev_file = (Path(prev_dir) / entry["file"]) if prev_dir else None

            if (
                prev_item
                and prev_item.get("content_key") == ck
                and prev_file is not None
                and prev_file.is_file()
                and _sha_file(prev_file) == prev_item["sha256"]
            ):
                _link_or_copy(prev_file, dst)
                zip_sha = prev_item["sha256"]
                reused.append(entry["file"])
            else:
                zip_sha = _write_deterministic_zip(dst, files)
                rebuilt.append(entry["file"])

            sums[entry["file"]] = zip_sha
            dest_list.append({
                "slug": entry["slug"],
                "title": entry["title"],
                "description": entry["description"],
                "file": entry["file"],
                "sha256": zip_sha,
                "size": dst.stat().st_size,
                "content_key": ck,
                "modules": entry["modules"],
                "tools": entry["tools"],
                "url": f"https://github.com/{REPO}/releases/download/{MODS_TAG}/{entry['file']}",
            })

    manifest_doc = {
        "schema": 1,
        "version": version,
        "tag": MODS_TAG,
        "repo": REPO,
        "packs": manifest_packs,
        "mods": manifest_mods,
    }
    manifest_bytes = (json.dumps(manifest_doc, indent=2) + "\n").encode("utf-8")
    (out_dir / MANIFEST_NAME).write_bytes(manifest_bytes)
    sums[MANIFEST_NAME] = _sha(manifest_bytes)

    (out_dir / SUMS_NAME).write_text(
        "".join(f"{sums[n]}  {n}\n" for n in sorted(sums)),
        encoding="utf-8",
        newline="\n",
    )
    if log:
        log(
            f"mod packages ({out_dir.name}): {len(manifest_packs)} packs + {len(manifest_mods)} mods "
            f"({len(rebuilt)} rebuilt, {len(reused)} reused)"
        )
    return {"rebuilt": rebuilt, "reused": reused, "sums": sums, "manifest": manifest_doc}


def build_from_zip(
    manual_zip: Path,
    out_dir: Path,
    version: str = "",
    prev_dir: Path | None = None,
    repo: Path = ROOT,
    log=print,
) -> dict:
    """Build all individual mod & pack ZIPs directly from a finished manual-setup/full-install ZIP."""
    manual_zip = Path(manual_zip)
    if not version:
        m = re.search(r"Nioh3-(\d+\.\d+\.\d+)-", manual_zip.name)
        version = m.group(1) if m else "0.0.0"
    with zipfile.ZipFile(manual_zip) as z:
        pool = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
    return build_from_pool(pool, out_dir, version=version, prev_dir=prev_dir, repo=repo, log=log)


def check_dir(mods_dir: Path, repo: Path = ROOT) -> list[str]:
    """Verify every ZIP, internal SHA256SUMS, outer SHA256SUMS, and manifest in mods_dir. Returns problems ([] = ok)."""
    mods_dir = Path(mods_dir)
    bad = []
    sums_path = mods_dir / SUMS_NAME
    man_path = mods_dir / MANIFEST_NAME
    if not sums_path.is_file():
        return [f"missing {sums_path}"]
    if not man_path.is_file():
        return [f"missing {man_path}"]
    sums = {
        ln.split(None, 1)[1].lstrip("*").strip(): ln.split()[0]
        for ln in sums_path.read_text(encoding="utf-8").splitlines()
        if ln.strip()
    }
    doc = json.loads(man_path.read_text(encoding="utf-8"))
    expected_files = {item["file"] for item in doc.get("packs", ()) + doc.get("mods", ())} | {MANIFEST_NAME}
    for miss in sorted(expected_files - set(sums)):
        bad.append(f"missing from {SUMS_NAME}: {miss}")

    cat = catalog(repo)
    expected_cat_files = {e["file"] for e in cat["packs"] + cat["mods"]}
    for miss in sorted(expected_cat_files - expected_files):
        bad.append(f"catalog package missing from {MANIFEST_NAME}: {miss}")

    sl = _load_sibling("stage_layout2_mp", "release/stage_layout2.py")
    for name, want_sha in sorted(sums.items()):
        p = mods_dir / name
        if not p.is_file():
            bad.append(f"missing file: {name}")
            continue
        got_sha = _sha_file(p)
        if got_sha != want_sha:
            bad.append(f"outer sha256 mismatch: {name}")
        if not name.endswith(".zip"):
            continue
        with zipfile.ZipFile(p) as z:
            if z.testzip() is not None:
                bad.append(f"corrupt zip: {name}")
                continue
            members = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
        for req in (*CORE_FILES, "INSTALL.txt", SUMS_NAME):
            if req not in members:
                bad.append(f"{name}: missing {req}")
        inner_sums = {
            ln.split(None, 1)[1].lstrip("*").strip(): ln.split()[0]
            for ln in members.get(SUMS_NAME, b"").decode("utf-8", "replace").splitlines()
            if ln.strip()
        }
        for mn, data in members.items():
            if mn != SUMS_NAME and inner_sums.get(mn) != _sha(data):
                bad.append(f"{name}: inner sha256 mismatch on {mn}")
            if sl.NOT_FOR_PLAYERS.search(mn):
                bad.append(f"{name}: banned file {mn}")
    return bad


def release_notes_markdown(version: str, repo: Path = ROOT) -> str:
    """Markdown body for the rolling `mods-latest` GitHub pre-release."""
    cat = catalog(repo)
    base = f"https://github.com/{REPO}/releases/download/{MODS_TAG}"
    lines = [
        f"Standalone **individual mod** and **pack** downloads, automatically synced from **v{version}**.",
        "",
        "Every ZIP is self-contained (includes `dinput8.dll`, `Nioh3Engine.asi`, `Common/Core.dll`, the **F10** mod menu, and any helper tools it uses).",
        f"Want the full installer, automatic updates, and Mod Forge? Grab the [latest release](https://github.com/{REPO}/releases/latest).",
        "",
        "## Packs",
        "",
        "| Pack | Download | What's inside |",
        "|---|---|---|",
    ]
    for p in cat["packs"]:
        lines.append(f"| **{p['title']}** | [{p['file']}]({base}/{p['file']}) | {p['description']} |")
    lines += [
        "",
        "## Individual mods",
        "",
        "| Mod | Download | What it does |",
        "|---|---|---|",
    ]
    for m in cat["mods"]:
        lines.append(f"| **{m['title']}** | [{m['file']}]({base}/{m['file']}) | {m['description']} |")
    lines.append("")
    return "\n".join(lines)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    b = sub.add_parser("build", help="build all individual mod & pack ZIPs from a manual-setup/full-install ZIP")
    b.add_argument("--from-zip", required=True, type=Path)
    b.add_argument("--out", required=True, type=Path)
    b.add_argument("--version", default="")
    b.add_argument("--prev-dir", type=Path, default=None)

    c = sub.add_parser("check", help="verify every ZIP and manifest in a staged mods/ folder")
    c.add_argument("dir", type=Path)

    n = sub.add_parser("notes", help="print markdown release notes for mods-latest")
    n.add_argument("--version", required=True)

    args = ap.parse_args(argv)
    if args.cmd == "build":
        build_from_zip(args.from_zip, args.out, version=args.version, prev_dir=args.prev_dir)
        bad = check_dir(args.out)
        if bad:
            print(f"FAIL {args.out}: {len(bad)} problem(s)\n  " + "\n  ".join(bad), file=sys.stderr)
            return 1
        return 0
    if args.cmd == "check":
        bad = check_dir(args.dir)
        if bad:
            print(f"FAIL {args.dir}: {len(bad)} problem(s)\n  " + "\n  ".join(bad), file=sys.stderr)
            return 1
        print(f"PASS {args.dir}: all individual mod & pack ZIPs verified")
        return 0
    if args.cmd == "notes":
        print(release_notes_markdown(args.version))
        return 0
    return 2


if __name__ == "__main__":
    sys.exit(main())
