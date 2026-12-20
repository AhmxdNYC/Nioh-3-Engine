"""Offline Windows/Proton installer. Back up current saves before mod activation.

Never restores or deletes saves. Requires Python 3.9+; uses only the standard library.
"""
import argparse
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tarfile
import uuid

# Layout 2 (rewrite): one root loader Nioh3Engine.asi + Common/Core.dll, each feature a module DLL in its folder,
# its ini/data beside it. MODULES must match mod/shared/n3modlist.h kMods (drift-guarded in test_install_mod + test_stage_layout2).
MODULES = (
    ("ColorFilters", "Mods/ColorFilters/Nioh3ColorFilters.dll"),
    ("Weather", "Mods/Weather/Nioh3Weather.dll"),
    ("Diagnostics", "Performance/Diagnostics/Nioh3Diagnostics.dll"),
    ("FramePacing", "Performance/FramePacing/Nioh3FramePacing.dll"),
    ("Streaming", "Performance/Streaming/Nioh3Streaming.dll"),
    ("FpsShaders", "Performance/FpsShaders/Nioh3FpsShaders.dll"),
    ("EngineFix", "Performance/EngineFix/Nioh3EngineFix.dll"),
    ("SoulCores", "Mods/SoulCores/Nioh3SoulCores.dll"),
    ("BossRematch", "Mods/BossRematch/Nioh3BossRematch.dll"),
    ("Trips", "Mods/Tools/Trips/Nioh3Trips.dll"),
    ("BossInsert", "Mods/BossInsert/Nioh3BossInsert.dll"),
    ("EnemyAI", "Mods/EnemyAI/Nioh3EnemyAI.dll"),
    ("StyleMeter", "Mods/StyleMeter/Nioh3StyleMeter.dll"),
    ("FrameMeter", "Mods/FrameMeter/Nioh3FrameMeter.dll"),
    ("DpsMeter", "Mods/DpsMeter/Nioh3DpsMeter.dll"),
    ("ExtraWeapons", "Mods/ExtraWeapons/Nioh3ExtraWeapons.dll"),
    ("ArtsProficiency", "Mods/ArtsProficiency/Nioh3ArtsProficiency.dll"),
    ("Training", "Mods/Training/Nioh3Training.dll"),
    ("CamKi", "Mods/CamKi/Nioh3CamKiProbe.dll"),
    ("Jumpscare", "Mods/Jumpscare/Nioh3Jumpscare.dll"),
    ("Bosses", "Mods/Tools/Bosses/Nioh3Bosses.dll"),
    ("Combat", "Mods/Tools/Combat/Nioh3Combat.dll"),
    ("BossRush", "Mods/BossRush/Nioh3BossRush.dll"),
    ("Frames", "Mods/Tools/Frames/Nioh3Frames.dll"),
    ("Pso", "Mods/Tools/Pso/Nioh3Pso.dll"),  # the Pso tool (Tool=1, hidden): D3D12 PSO hooks for FpsShaders / ColorFilters / EngineFix
)
# Hidden tools (Tool=1, Mods/Tools/<Name>, tools/README-tools.md): the loader always loads them; not in kMods.
TOOLS = (
    ("TokoyamiWatch", "Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll"),  # 2.0.28: was Mods/TokoyamiWatch (a module)
    ("PlayerLog", "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll"),  # 2.0.28: was Mods/PlayerLog (a module); always-on logging
    ("Ktgl", "Mods/Tools/Ktgl/Nioh3Ktgl.dll"),  # 2.0.28: the token-table wrap order (Frame Pacing before Diagnostics)
    ("Present", "Mods/Tools/Present/Nioh3Present.dll"),  # 2.0.28: Present filters + present thread (EngineFix's overlay dispatches)
)
MODULE_DLL = dict(MODULES + TOOLS)
# Files that moved folder: the old copy is retired (backed up) once the new one is installed. The loader also skips a
# Mods/<tool name> manifest (loader.cpp load_tools), so a copy the installer could not retire never runs twice.
RELOCATED = {
    "Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll": "Mods/Tools/TokoyamiWatch/Nioh3TokoyamiWatch.dll",
    "Mods/TokoyamiWatch/manifest.ini": "Mods/Tools/TokoyamiWatch/manifest.ini",
    "Mods/PlayerLog/Nioh3PlayerLog.dll": "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll",
    "Mods/PlayerLog/manifest.ini": "Mods/Tools/PlayerLog/manifest.ini",
}
# Retired modules: no new location. Each old file is backed up and removed whenever present (whatever else the package holds).
# 2.0.28: Nioh3DarkRealm.dll (empty since the Trips tool took its cross-world path, C2) is gone, with any root / ASI-folder .asi
# copy an old layout could have left. Mod Forge (UpdateCheck.cs LegacyAsiRepair) and Nioh3Updater (updater.py) retire the same list.
RETIRED = ("Mods/DarkRealm/Nioh3DarkRealm.dll", "Mods/DarkRealm/manifest.ini", "Mods/DarkRealm/Nioh3DarkRealm.ini",
           "Nioh3DarkRealm.asi", "scripts/Nioh3DarkRealm.asi", "plugins/Nioh3DarkRealm.asi", "update/Nioh3DarkRealm.asi")
# Shipped data beside a module DLL (the module reads it from its own folder).
# Note: manifest.ini is a shipped UI descriptor (updated with the mod), NOT player settings.
MODULE_DATA = {
    "EngineFix": ("Nioh3EngineFix.ini", "manifest.ini"),
    "BossRematch": ("Nioh3BossRematch.ini", "Nioh3BossRematch_bosses.tsv", "manifest.ini"),  # audit #8: its [Hotkey] blocks + Combo=
    "Weather": ("manifest.ini",),
    "SoulCores": ("manifest.ini",),  # S25: its own tab (page.SoulCores); Nioh3SoulCores.ini is player settings, written by the DLL
    "StyleMeter": ("manifest.ini",),
    "DpsMeter": ("manifest.ini",),
    "FrameMeter": ("manifest.ini",),  # tools batch B: its own tab entry / ini (Nioh3FrameMeter.ini is the player's, made by the meter)
    "ExtraWeapons": ("manifest.ini",),
    "ArtsProficiency": ("manifest.ini",),
    "PlayerLog": ("manifest.ini",),
    "EnemyAI": ("manifest.ini",),  # 2.0.28: its own mod (own row / card / tab); Nioh3EnemyAI.ini is the player's, made by the mod
    "BossInsert": ("manifest.ini",),  # 2.0.28: its own mod (own row / card); Nioh3BossInsert.ini is the player's, made by the mod
    "TokoyamiWatch": ("manifest.ini",),
    "Ktgl": ("manifest.ini",),
    "Present": ("manifest.ini",),
    "Training": ("Nioh3Training.ini", "Nioh3Training_action_records.tsv", "Nioh3Training_actionsets.tsv",
                 "Nioh3Training_arenas.tsv", "Nioh3Training_bgm.tsv", "manifest.ini"),  # audit #8: its [Hotkey] blocks
    "CamKi": ("Nioh3CamKiProbe.ini", "manifest.ini"),
    "Jumpscare": ("manifest.ini",),
    "Bosses": ("manifest.ini", "Nioh3Bosses.tsv"),  # the boss table: the same generated file as Training's arena table
    "Combat": ("manifest.ini", "Nioh3Combat_bosses.tsv"),  # its own boss table (audit #26: a tool never reads Training's arena table)
    "Trips": ("manifest.ini", "Nioh3Trips_arenas.tsv", "Nioh3Trips_bgm.tsv"),  # its own arena table + BGM list (same sources as Training's)
    "BossRush": ("manifest.ini", "Nioh3BossRush_bosses.tsv", "Nioh3BossRush_arenas.tsv"),
    "Frames": ("manifest.ini",),  # the Frames tool (Tool=1, hidden; batch B)
    "Pso": ("manifest.ini",),  # the Pso tool (Tool=1, hidden; audit #1 / #3)
}
_UAL_SIGS = (b"Ultimate-ASI-Loader", b"IsUltimateASILoader", b"ThirteenAG", "Ultimate ASI Loader".encode("utf-16-le"))
_GFX_SIGS = (b"OptiScaler", b"reshade.me", b"crosire", b"ReShade64", "ReShade".encode("utf-16-le"), b"SpecialK", b"Special K", b"dxvk", b"vkd3d")
_MS_SIG = "Microsoft Corporation".encode("utf-16-le")


def _preserve_standalone_proxy_before_ual(game: Path, old_dinput: Path, new_ual: Path):
    """If existing dinput8.dll is a standalone proxy mod (e.g. Cancel Mod or nioh3fps) and incoming is UAL,
    preserve it as cancel.asi / nioh3fps.asi (or dinput8Hooked.dll for graphics proxies) so both load!"""
    if not old_dinput.exists() or old_dinput.is_symlink() or not new_ual.exists():
        return None
    new_bytes = new_ual.read_bytes()
    if not any(s in new_bytes for s in _UAL_SIGS):
        return None
    old_bytes = old_dinput.read_bytes()
    if not old_bytes or any(s in old_bytes for s in _UAL_SIGS) or _MS_SIG in old_bytes:
        return None
    if any(s in old_bytes for s in _GFX_SIGS):
        dst = game / "dinput8Hooked.dll"
        if not dst.exists() and not dst.is_symlink():
            dst.write_bytes(old_bytes)
            return dst.name
        return None
    present_lower = {p.name.lower() for p in game.iterdir() if p.is_file()}
    if "cancel.ini" in present_lower or any(k in old_bytes for k in (b"cancel.ini", b"CANCEL-MOD", b"cancel_mod")):
        stem = "cancel"
    elif "nioh3fps.ini" in present_lower or b"nioh3fps" in old_bytes:
        stem = "nioh3fps"
    else:
        stem = "dinput8Proxy"
    for n in range(1, 100):
        cand = f"{stem}.asi" if n == 1 else f"{stem}-{n}.asi"
        active = game / cand
        parked = game / (cand + ".shrine-off")
        if active.exists():
            try:
                if active.read_bytes() == old_bytes:
                    return None
            except OSError:
                pass
            continue
        if parked.exists():
            try:
                if parked.read_bytes() == old_bytes:
                    return None
            except OSError:
                pass
            continue
        active.write_bytes(old_bytes)
        return cand
    return None


def _park_extra_ual_loaders(game: Path) -> list:
    """Two Ultimate ASI Loader copies (dinput8.dll + winmm.dll / version.dll) load every .asi twice. Once ours is
    dinput8.dll, park the others as <name>.shrine-off (rename back to undo); Mod Forge does the same on its auto-fix."""
    dinput = game / "dinput8.dll"
    try:
        if not dinput.is_file() or dinput.is_symlink() or not any(s in dinput.read_bytes() for s in _UAL_SIGS):
            return []
    except OSError:
        return []
    parked = []
    for name in ("winmm.dll", "version.dll"):
        src = game / name
        try:
            if not src.is_file() or src.is_symlink() or src.stat().st_size > 256 * 1024 * 1024:
                continue
            if not any(s in src.read_bytes() for s in _UAL_SIGS):
                continue
            dst = game / (name + ".shrine-off")
            n = 2
            while dst.exists() or dst.is_symlink():
                dst = game / f"{name}.shrine-off.{n}"
                n += 1
            os.replace(src, dst)
            parked.append(name)
        except OSError as err:
            print(f"Warning: could not park extra ASI loader {name}: {err}", file=sys.stderr)
    return parked


ROOT_FILES = ("dinput8.dll", "Nioh3Engine.asi", "Nioh3Engine.ini", "Common/Core.dll",
              "Nioh3 Mod Website.url", "Nioh3Updater.exe", "Nioh3ModForge.exe",
              "Nioh3-Mod-Forge-Linux.tar.gz", "SaveSlots-after-exit.pyz",
              "Restore Vanilla Game.cmd", "Put the mod back.cmd", "restore-vanilla.sh", "put-mod-back.sh")


def extract_linux_mod_forge(tgz_path: Path, game: Path) -> Path:
    """Safely extract Nioh3-Mod-Forge-Linux.tar.gz into <game>/Nioh3ModForge (validated against traversal/links)."""
    dest_root = game / "Nioh3ModForge"
    if dest_root.is_symlink():
        raise RuntimeError("Nioh3ModForge is a symlink; refusing to extract")
    dest_root.mkdir(parents=True, exist_ok=True)
    resolved_dest = dest_root.resolve()
    with tarfile.open(tgz_path, "r:gz") as tf:
        for member in tf.getmembers():
            if member.issym() or member.islnk() or member.isdev():
                raise RuntimeError(f"Unsupported special entry in tarball: {member.name}")
            parts = [p for p in Path(member.name.replace("\\", "/")).parts if p not in ("", ".")]
            if not parts or any(p == ".." for p in parts):
                raise RuntimeError(f"Unsafe tar path: {member.name}")
            if parts[0].lower() == "nioh3-mod-forge-linux":
                parts = parts[1:]
            if not parts:
                continue
            target = (resolved_dest / Path(*parts)).resolve()
            if not (target == resolved_dest or str(target).startswith(str(resolved_dest) + os.sep)):
                raise RuntimeError(f"Tar entry escapes Nioh3ModForge: {member.name}")
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
            elif member.isfile():
                target.parent.mkdir(parents=True, exist_ok=True)
                src = tf.extractfile(member)
                if src is not None:
                    data = src.read()
                    target.write_bytes(data)
                    if target.suffix in (".sh", ".desktop") or target.name in ("shrine_tk.py", "shrine_web.py", "nioh3-mod-forge"):
                        try:
                            target.chmod(target.stat().st_mode | 0o755)
                        except OSError:
                            pass
    return dest_root


def is_player_ini(rel):
    """Player settings .ini (preserved across updates); shipped module manifest.ini is updated with the mod."""
    name = rel.rsplit("/", 1)[-1]
    return name.endswith(".ini") and name != "manifest.ini"


def module_path(module, name):
    return MODULE_DLL[module].rsplit("/", 1)[0] + "/" + name


FILES = ROOT_FILES + tuple(dll for _, dll in MODULES + TOOLS) + tuple(
    module_path(mod, name) for mod, names in MODULE_DATA.items() for name in names)
LOADER = ("Nioh3Engine.asi", "Common/Core.dll")
# Layout-1 root files, keyed by root name -> (module, kind). Acted on only when that module's DLL is installed.
# "player": the player's own settings/data: MOVED (not copied) into the module folder when the module folder has none;
#           when the module folder already has one, that one stays and the root copy goes to the backup.
# "shipped": an old root .asi / shipped data the module folder now holds: moved to the backup (the loader skips a
#           module while its old root .asi exists, loader.cpp #163962, so it must go).
LEGACY = {name.rsplit("/", 1)[1].rsplit(".", 1)[0] + ".asi": (mod, "shipped") for mod, name in MODULES}
LEGACY["Nioh3CamKiProbe.dll"] = ("CamKi", "shipped")  # 1.8.x root loader-module copy
for _mod, _names in MODULE_DATA.items():
    for _n in _names:
        if _n == "manifest.ini":
            continue  # layout-2 only; never existed as a layout-1 root file
        LEGACY[_n] = (_mod, "player" if is_player_ini(_n) else "shipped")
for _mod, _n in (("BossRematch", "Nioh3BossRematch_favorites.txt"), ("BossRematch", "Nioh3BossRematch_arenas.tsv"),
                 ("Training", "Nioh3Training_learned.ini")):
    LEGACY[_n] = (_mod, "player")
# The ASI loader also loads *.asi from these subfolders (Clash.cs AsiDirs). A layout-1 .asi left in one is loaded
# like a root one, so the loader skips that module (#163962) and the player stays on the old build: retire those too.
ASI_SUBDIRS = ("scripts", "plugins", "update")
for _n in [n for n in LEGACY if n.endswith(".asi")]:
    for _d in ASI_SUBDIRS:
        LEGACY[f"{_d}/{_n}"] = (LEGACY[_n][0], "shipped")
# Report #303: a copy of the loader itself in one of those folders is mapped as a second Nioh3Engine.asi. The loader keeps it
# inert (single_instance_calc.h) and moves it aside; the installer/updater retires it too (backed up like the others).
DUPLICATE_LOADERS = tuple(f"{_d}/Nioh3Engine.asi" for _d in ASI_SUBDIRS)


def sha(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def plain(path):
    s = path.lstat()
    if path.is_symlink() or getattr(s, "st_file_attributes", 0) & 0x400:
        raise RuntimeError(f"Links/reparse points are not supported: {path}")
    if not (stat.S_ISREG(s.st_mode) or stat.S_ISDIR(s.st_mode)):
        raise RuntimeError(f"Not a regular file/directory: {path}")


def inventory(root):
    plain(root)
    result = {}
    def scan_error(error):
        raise error
    for folder, dirs, files in os.walk(root, followlinks=False, onerror=scan_error):
        for name in dirs + files:
            plain(Path(folder) / name)
        for name in sorted(files):
            p = Path(folder) / name
            result[p.relative_to(root).as_posix()] = {"size": p.stat().st_size, "sha256": sha(p)}
    return result


def write_receipt(path, data):
    tmp = path.with_suffix(".new")
    with tmp.open("w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)


def exclusive_copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    with src.open("rb") as source, dst.open("xb") as target:
        shutil.copyfileobj(source, target)
        target.flush()
        os.fsync(target.fileno())


def game_running():
    if os.name == "nt":
        r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Nioh3.exe", "/FO", "CSV", "/NH"],
                           capture_output=True, text=True, check=True)
        return any(row and row[0].lower() == "nioh3.exe" for row in csv.reader(r.stdout.splitlines()))
    proc = Path("/proc")
    if not proc.is_dir():
        raise RuntimeError("Cannot verify game is closed on this platform")
    for entry in proc.iterdir():
        if not entry.name.isdigit():
            continue
        try:
            args = (entry / "cmdline").read_bytes().split(b"\0")
            if any(arg.replace(b"\\", b"/").rsplit(b"/", 1)[-1].lower() == b"nioh3.exe" for arg in args):
                return True
        except FileNotFoundError:
            pass  # process exited
        except PermissionError:
            # Refuse rather than silently miss a game process hidden by proc policy.
            raise RuntimeError("Cannot inspect all processes; cannot verify game is closed")
    return False


def overlaps(a, b):
    return a == b or a in b.parents or b in a.parents


def current_hash(path):
    if path.exists() or path.is_symlink():
        plain(path)
        return sha(path)
    return None


def safe_target(game, rel):
    """game / rel, refusing a link or non-folder anywhere on the way (rel comes from FILES/LEGACY only)."""
    target = game
    for part in rel.split("/")[:-1]:
        target = target / part
        if target.exists() or target.is_symlink():
            plain(target)
            if not target.is_dir():
                raise RuntimeError(f"Not a folder: {target}")
    target = game / rel
    if target.exists() or target.is_symlink():
        plain(target)
        if not target.is_file():
            raise RuntimeError(f"Not a file: {target}")
    return target


def plan(package, game, sums):
    """Ops for this install: [{"path", "before", "after", "src"}]. after None = remove (bytes stay in the backup).

    src is where the new bytes come from: ("package", rel) or ("game", root name) for a moved player file.
    Writes come first, removals last, so a failure never loses a player's settings.
    """
    writes, removals = [], []
    offered = set()
    for rel in FILES:
        source = package / rel
        if not source.exists() and not source.is_symlink():
            continue
        plain(source)
        if not source.is_file() or sums.get(rel) != sha(source):
            raise RuntimeError(f"Package checksum missing/mismatched: {rel}")
        offered.add(rel)
    modules = {m for m, dll in MODULES if dll in offered or (game / dll).is_file()}
    moved_into = set()
    for name, (module, kind) in LEGACY.items():
        if module not in modules:
            continue
        old = safe_target(game, name)
        if not old.exists():
            continue
        new_rel = module_path(module, name) if not name.endswith(".asi") and name != "Nioh3CamKiProbe.dll" else None
        if kind == "shipped" and new_rel and new_rel not in offered and not (game / new_rel).is_file():
            continue  # the module still reads this root copy (DataPath falls back to the game root)
        if kind == "player" and not safe_target(game, new_rel).exists():
            writes.append({"path": new_rel, "src": ["game", name], "after": sha(old)})
            moved_into.add(new_rel)
        removals.append({"path": name, "src": None, "after": None})
    for rel in FILES:
        if rel not in offered:
            continue
        target = safe_target(game, rel)
        if is_player_ini(rel) and (target.exists() or rel in moved_into):
            continue  # preserve user settings on update (or the ones moved in from the game root)
        if target.exists() and sha(target) == sums[rel]:
            continue
        writes.append({"path": rel, "src": ["package", rel], "after": sums[rel]})
    installed_loader = all(rel in offered or (game / rel).is_file() for rel in LOADER)
    if not installed_loader or not modules:
        raise RuntimeError("No supported, checksum-verified loader (Nioh3Engine.asi + Common/Core.dll) and module in this package")
    for rel in DUPLICATE_LOADERS:
        if safe_target(game, rel).is_file():
            removals.append({"path": rel, "src": None, "after": None})
    for old, new in RELOCATED.items():
        if (new in offered or (game / new).is_file()) and safe_target(game, old).is_file():
            removals.append({"path": old, "src": None, "after": None})
    for rel in RETIRED:
        if safe_target(game, rel).is_file() and all(r["path"] != rel for r in removals):
            removals.append({"path": rel, "src": None, "after": None})
    for op in writes + removals:
        target = game / op["path"]
        op["before"] = sha(target) if target.exists() else None
    return writes + removals


def install(package, game, saves, backups, running=game_running, fresh_ok=False):
    # fresh_ok: Nioh3-Setup.exe on a game never started yet (no saves to back up, #60944).
    package, game, saves, backups = map(lambda p: Path(p).absolute(), (package, game, saves, backups))
    for root in (package, game, saves):
        plain(root)
        if not root.is_dir():
            raise RuntimeError(f"Directory required: {root}")
    if backups.exists() or backups.is_symlink():
        plain(backups)
    package, game, saves, backups = (p.resolve() for p in (package, game, saves, backups))
    if any(overlaps(a, b) for a, b in ((game, saves), (backups, saves), (backups, game), (package, game), (package, backups), (package, saves))):
        raise RuntimeError("Package, game, save and backup directories must not overlap")
    if not (game / "Nioh3.exe").is_file():
        raise RuntimeError("Select the folder containing Nioh3.exe")
    if running():
        raise RuntimeError("Close Nioh 3 before installing/updating")
    sums = {}
    for line in (package / "SHA256SUMS.txt").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        digest, name = line.split(maxsplit=1)
        name = name.lstrip("*").replace("\\", "/")
        if name in sums:
            raise RuntimeError("Duplicate checksum entry")
        sums[name] = digest.lower()
    ops = plan(package, game, sums)
    backups.mkdir(parents=True, exist_ok=True)
    plain(backups)
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    backup = backups / (stamp + "-" + uuid.uuid4().hex)
    backup.mkdir()  # never reuse an earlier backup
    receipt = {"version": 2, "status": "preparing", "created_utc": stamp,
               "game": str(game), "save_source": str(saves), "save_backup": str(backup / "saves"),
               "restore": "Manual only: close game; preserve current saves separately before copying this saves directory. No automatic save restore.",
               "ops": ops, "installed": [], "rollback": []}
    receipt_path = backup / "receipt.json"
    write_receipt(receipt_path, receipt)
    print(f"Backup/receipt: {backup}", flush=True)
    lock = game / ".nioh3-mod-install.lock"
    locked = False
    release_lock = False
    try:
        with lock.open("x", encoding="utf-8") as f:
            f.write(str(receipt_path)); f.flush(); os.fsync(f.fileno())
        locked = True
        before = inventory(saves)
        if not before and not fresh_ok:
            raise RuntimeError("Save folder is empty; select the existing save root (no silent skip)")
        for name in before:
            exclusive_copy(saves / name, backup / "saves" / name)
        (backup / "saves").mkdir(exist_ok=True)  # fresh_ok with no saves yet
        if inventory(saves) != before or inventory(backup / "saves") != before:
            raise RuntimeError("Saves changed during backup or backup verification failed")
        receipt["saves"] = before
        # Stage and verify every new payload and every original before the first activation.
        for op in ops:
            target = game / op["path"]
            if op["before"] is not None:
                exclusive_copy(target, backup / "mods-before" / op["path"])
                if sha(backup / "mods-before" / op["path"]) != op["before"] or sha(target) != op["before"]:
                    raise RuntimeError("Installed mod changed during backup")
        for op in ops:
            if op["src"] is None:
                continue
            kind, rel = op["src"]
            if kind == "package":
                exclusive_copy(package / rel, backup / "payload" / rel)
                staged_src = backup / "payload" / rel
            else:
                staged_src = backup / "mods-before" / rel  # the moved player file, copied above
            if sha(staged_src) != op["after"]:
                raise RuntimeError(f"Package changed during staging: {op['path']}")
            op["staged"] = staged_src.relative_to(backup).as_posix()
        receipt["status"] = "backup_verified"
        write_receipt(receipt_path, receipt)
        if running() or inventory(saves) != before:
            raise RuntimeError("Game started or saves changed before activation")
        for i, op in enumerate(ops):
            target = game / op["path"]
            safe_target(game, op["path"])
            if current_hash(target) != op["before"]:
                raise RuntimeError("Installed file changed before activation")
            receipt["pending"] = i
            write_receipt(receipt_path, receipt)  # recoverable intent before replace
            if running():
                raise RuntimeError("Game started during activation; remaining files not installed")
            if op["after"] is None:
                target.unlink()
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                staged = target.parent / (".nioh3-install-" + uuid.uuid4().hex + ".tmp")
                try:
                    exclusive_copy(backup / op["staged"], staged)
                    if sha(staged) != op["after"]:
                        raise RuntimeError("Staged payload changed; activation refused")
                    if target.name.endswith(".sh"):
                        staged.chmod(staged.stat().st_mode | 0o755)  # Linux: restore-vanilla.sh / put-mod-back.sh run directly
                    if current_hash(target) != op["before"]:
                        raise RuntimeError("Installed target changed during payload copy")
                    if running():
                        raise RuntimeError("Game started during activation; remaining files not installed")
                    if op["path"].lower() == "dinput8.dll" and target.exists():
                        preserved = _preserve_standalone_proxy_before_ual(game, target, staged)
                        if preserved:
                            receipt["preserved_proxy"] = {"name": preserved, "sha256": op["before"]}
                            print(f"Coexistence: preserved existing dinput8.dll proxy as {preserved}", flush=True)
                    os.replace(staged, target)
                finally:
                    if staged.exists():
                        staged.unlink()
            receipt["installed"].append(i)
            receipt.pop("pending", None)
            write_receipt(receipt_path, receipt)
        if os.name != "nt" and (game / "Nioh3-Mod-Forge-Linux.tar.gz").is_file():
            try:
                extract_linux_mod_forge(game / "Nioh3-Mod-Forge-Linux.tar.gz", game)
            except Exception as err:
                print(f"Warning: could not extract Nioh3ModForge Linux files: {err}", file=sys.stderr)
        extra = _park_extra_ual_loaders(game)
        if extra:
            receipt["parked_loaders"] = extra
            print("Coexistence: parked extra ASI loader " + ", ".join(extra) + " (*.shrine-off); dinput8.dll loads all .asi", flush=True)
        receipt["status"] = "installed"
        write_receipt(receipt_path, receipt)
        release_lock = True
        return backup
    except Exception as error:
        receipt["error"] = str(error)
        # Never restore saves. Mod rollback requires ownership of the exact new bytes.
        done = list(receipt["installed"])
        if receipt.get("pending") is not None and receipt["pending"] not in done:
            done.append(receipt["pending"])
        for i in reversed(done):
            op = ops[i]
            target = game / op["path"]
            try:
                current = current_hash(target)
                if current == op["before"]:
                    continue
                if current != op["after"]:
                    raise RuntimeError("ownership changed; left untouched")
                if running():
                    raise RuntimeError("game running; rollback deferred")
                if op["before"] is None:
                    target.unlink()
                else:
                    original = backup / "mods-before" / op["path"]
                    if sha(original) != op["before"]:
                        raise RuntimeError("original backup corrupt; left untouched")
                    target.parent.mkdir(parents=True, exist_ok=True)
                    staged = target.parent / (".nioh3-rollback-" + uuid.uuid4().hex + ".tmp")
                    try:
                        exclusive_copy(original, staged)
                        if sha(staged) != op["before"]:
                            raise RuntimeError("Rollback copy failed verification; target untouched")
                        if current_hash(target) != op["after"] or running():
                            raise RuntimeError("ownership changed or game running; rollback deferred")
                        os.replace(staged, target)
                    finally:
                        if staged.exists(): staged.unlink()
                receipt["rollback"].append({"file": op["path"], "status": "restored"})
            except Exception as rollback_error:
                receipt["rollback"].append({"file": op["path"], "status": "needs_review", "error": str(rollback_error)})
        receipt["status"] = "failed_needs_review" if any(x["status"] == "needs_review" for x in receipt["rollback"]) else "failed"
        try:
            write_receipt(receipt_path, receipt)
            release_lock = receipt["status"] == "failed"
        except Exception as journal_error:
            print(f"Receipt update failed: {journal_error}; retain {backup}", file=sys.stderr)
        raise
    finally:
        if locked and release_lock:
            # Never remove another owner's replacement lock. Interrupted process
            # leaves its own lock and pending receipt for explicit recovery.
            if lock.is_file() and not lock.is_symlink() and lock.read_text(encoding="utf-8") == str(receipt_path):
                lock.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-dir", required=True, type=Path)
    parser.add_argument("--save-root", type=Path)
    parser.add_argument("--proton-prefix", type=Path, help="The game's compatdata/<appid>/pfx directory")
    parser.add_argument("--backup-root", type=Path)
    parser.add_argument("--package", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()
    saves = args.save_root
    if saves is None and args.proton_prefix:
        saves = args.proton_prefix / "drive_c/users/steamuser/AppData/Local/KoeiTecmo/NIOH3"
    if saves is None and os.name == "nt" and os.environ.get("LOCALAPPDATA"):
        saves = Path(os.environ["LOCALAPPDATA"]) / "KoeiTecmo/NIOH3"
    if saves is None:
        parser.error("Provide --save-root or the game's --proton-prefix; no guessed Steam account/prefix")
    try:
        backup = install(args.package, args.game_dir, saves, args.backup_root or saves.parent / "NIOH3-mod-backups")
        print(f"Installed. Current saves preserved at {backup / 'saves'}; existing INIs kept (moved into the mod folders).")
        return 0
    except Exception as error:
        print(f"Install refused/failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
