"""Clean install (Nioh3-Setup): our old files leave the game folder for a dated backup, then the mod goes into Nioh3Engine/.

plan(game) sorts what an older (classic) install left into: ours -> <game>/Nioh3Engine/Backup/<date>/ (moved, never deleted);
the player's data and outfits, and other authors' mods our loader runs (a folder with a manifest.ini) -> the new folders;
everything else is not touched. Only names we shipped or write ourselves count as ours. A journal in the backup lists every
move before the first one, so a failure - or a power cut, at the next start - puts every file back. Standard library only.
"""
import datetime
import json
import os
from pathlib import Path
import re
import shutil
import stat

import engine_layout
import install_mod

BACKUPS = "Backup"
JOURNAL = "moved.json"
NOTE = "READ ME - old mod files.txt"
PARKED = r"(?:\.(?:mod-off|shrine-off|shrine-vanilla-off)(?:\.\d+)?)?"
# Ours, but not in this version: 2.0.31 and before had an Enemy AI part, versions to try had both.
NOT_SHIPPED = ("EnemyAI", "Roguelike")
# Everything we write starts with one of these, then the name ends or goes on with . _ - (Nioh3Training_learned.ini, ...).
STEMS = tuple(sorted({Path(dll).stem for dll in install_mod.MODULE_DLL.values()}
                     | {"Nioh3" + old for old, _ in install_mod.REPLACED} | {"Nioh3" + old for old in NOT_SHIPPED}
                     | {"Nioh3Engine", "Nioh3ModForge", "Nioh3Updater", "Nioh3Outfits", "Nioh3ModEvents",
                        "Nioh3CrashReports", "Nioh3Reports", "Nioh3FightRecorder"}, key=len, reverse=True))
_STEM = re.compile("(?:" + "|".join(map(re.escape, STEMS)) + r")(?=$|[._-])", re.I)
_CODE = re.compile("(?:" + "|".join(map(re.escape, STEMS)) + r")\.(?:asi|dll)" + PARKED, re.I)
ROOT_NAMES = {n.lower() for n in install_mod.ROOT_FILES if "/" not in n} | {
    "nioh3-old-asi-backup", "nioh3-update-backups", "nioh3-update-result.json", "update-linux.sh", "update nioh3 mod.bat",
    "install-mod.cmd", "install-mod.sh", "license-ultimateasiloader.txt",
    ".forge-run-updater.cmd", ".forge-selfupdate.cmd", ".nioh3-updater-exit.txt", ".nioh3-updater.lock", "forge-version.txt",
    "nioh3modcoexist.txt", "nioh3-emergency-capture.cmd"}
ROOT_NAMES -= {"dinput8.dll"}
# Plain names other mods use too: ours only when the text says so.
DOCS = {"install.txt", "sha256sums.txt", "user_guide.md", "first_time_install.md", "install_mod.py", "engine_layout.py"}
FORGE = re.compile(r"\.?shrine-.*|\.Nioh3(?:ModForge|Updater)\.exe\..*\.old|Nioh3-Emergency-Report-.*\.txt", re.I)
IN_OUR_FOLDERS = {"manifest.ini", "depths_test_results.tsv"}  # plain names of ours beside a module's DLL
# Kept for the new install (moved): outfits, names, icons, saved profiles, and the game's own shader files we replaced.
CARRY = ("shrine-skins", "Nioh3Outfits.state", "shrine-names.json", "shrine-icons.json",
         ".shrine-packs.json", ".shrine-pack-files.tsv", "shrine-layout.json", "shrine-profiles", "Nioh3Mod_shader_dx12")
# The player's own data (copied; the original goes to the backup): best scores, records, lists, favorites, learned moves, learned shaders.
DATA = (
    ("Mods/StyleMeter/Nioh3StyleMeter_scores.tsv", "Mods/StyleMeter/Nioh3StyleMeter_scores.tsv"),
    ("Nioh3Training_scores.tsv", "Mods/StyleMeter/Nioh3StyleMeter_scores.tsv"),  # up to 2.0.27
    ("Mods/BossRush/Nioh3BossRush_records.tsv", "Mods/BossRush/Nioh3BossRush_records.tsv"),
    ("Mods/BossRematch/Nioh3BossRematch_rush_records.tsv", "Mods/BossRush/Nioh3BossRush_records.tsv"),  # up to 2.0.27
    ("Mods/BossRush/Nioh3BossRush_lists.txt", "Mods/BossRush/Nioh3BossRush_lists.txt"),
    ("Mods/BossRematch/Nioh3BossRematch_bossrush.txt", "Mods/BossRush/Nioh3BossRush_lists.txt"),  # up to 2.0.27
    ("Mods/Tools/Bosses/Nioh3Bosses_favorites.txt", "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt"),  # one list since the Bosses and Training mods
    ("Mods/BossRematch/Nioh3BossRematch_favorites.txt", "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt"),  # up to 2.0.30: see install_mod.favorites()
    ("Nioh3BossRematch_favorites.txt", "Mods/Tools/Bosses/Nioh3Bosses_favorites.txt"),  # layout 1
    ("Mods/BossRush/Nioh3BossRematch_arenas.tsv", "Mods/BossRush/Nioh3BossRematch_arenas.tsv"),  # arena points the player recorded
    ("Mods/BossRematch/Nioh3BossRematch_arenas.tsv", "Mods/BossRush/Nioh3BossRematch_arenas.tsv"),  # up to 2.0.30: Boss Match, now a part of Boss Rush
    ("Nioh3BossRematch_arenas.tsv", "Mods/BossRush/Nioh3BossRematch_arenas.tsv"),  # layout 1
    ("Mods/Tools/Bosses/Nioh3Bosses_rules.ini", "Mods/Tools/Bosses/Nioh3Bosses_rules.ini"),  # the Fight options
    ("Mods/Training/Nioh3Training_learned.ini", "Mods/Training/Nioh3Training_learned.ini"),
    ("Nioh3Training_learned.ini", "Mods/Training/Nioh3Training_learned.ini"),  # layout 1
    ("Mods/Tools/Combat/Nioh3Combat_learned.ini", "Mods/Tools/Combat/Nioh3Combat_learned.ini"),
    ("Mods/Training/Nioh3Training_learned.ini", "Mods/Tools/Combat/Nioh3Combat_learned.ini"),  # up to 2.0.27: its [BossHomeHp]
    ("Nioh3Training_learned.ini", "Mods/Tools/Combat/Nioh3Combat_learned.ini"),  # layout 1
)
# Learned shaders (Engine Fix PJ, one file per kind of graphics card, up to 64 MB): without them the first sessions stutter again. The
# start-up library next to them (pl_*, up to 1 GB) is not taken along: the next start makes a new one.
LEARNED = "Performance/EngineFix/Nioh3EngineFix_pj"
LEARNED_OLD = "Nioh3EngineFix_pj"  # layout 1
# Folders below Mods/ and Performance/ that are ours, by every release's file list.
OUR_FOLDERS = {rel.rsplit("/", 1)[0].lower() for rel in
               (*install_mod.MODULE_DLL.values(), *install_mod.RELOCATED, *install_mod.RETIRED) if rel.count("/") >= 2} | {"mods/" + old.lower() for old in NOT_SHIPPED}
TREES = ("Mods/Tools", "Mods", "Performance")


def _long(path):
    """The backup adds to the path: go past Windows' 260 characters."""
    text = str(path)
    if os.name != "nt" or text.startswith("\\\\?\\"):
        return text
    return "\\\\?\\UNC\\" + text[2:] if text.startswith("\\\\") else "\\\\?\\" + text


def _exists(path):
    return os.path.lexists(_long(path))


def _is_link(path):
    s = os.lstat(_long(path))
    return stat.S_ISLNK(s.st_mode) or bool(getattr(s, "st_file_attributes", 0) & 0x400)


def _ours_by_name(name):
    if re.search(r"\.(?:asi|dll)" + PARKED + "$", name, re.I):
        return bool(_CODE.fullmatch(name))  # active code only under its exact name: Nioh3Training-x.asi may be someone's mod
    return bool(_STEM.match(name))


def _is_doc_of_ours(path):
    try:
        with open(_long(path), "rb") as f:
            head = f.read(65536)
    except OSError:
        return False
    return any(s in head for s in (b"Nioh3EngineFix", b"Nioh3Engine.asi", b"Nioh3ModForge", b"AhmxdNYC/Nioh-3-Engine"))  # also how the new name begins, Nioh-3-Engine-Mod-Forge


def root_is_ours(path):
    """A file or folder directly in the game folder."""
    name = path.name
    if name.lower() == engine_layout.FOLDER.lower():
        return False  # the new home
    if name.lower() in DOCS:
        return path.is_file() and _is_doc_of_ours(path)
    if re.fullmatch(r"dinput8\.dll\.(?:mod-off|shrine-vanilla-off)", name, re.I):
        return any(s in path.read_bytes() for s in install_mod._UAL_SIGS)
    return name.lower() in ROOT_NAMES or bool(FORGE.fullmatch(name)) or _ours_by_name(name)


def link_text(path):
    """What to do about a link; Setup stops there, before it changes anything."""
    try:
        to = str(os.readlink(_long(path))).removeprefix("\\\\?\\")
    except OSError:
        to = "another place"
    return (f"{path} is a link to {to}. Setup does not move files through links, so nothing was changed. Please do this and run Setup again:\n"
            f"  1. Close the game and Mod Forge.\n"
            f"  2. Delete the link {path} (only the link; the files it points to stay).\n"
            f"  3. Copy what it pointed to ({to}) to that place, as normal files.\n"
            f"To keep the mods on another drive, type that folder when Setup asks for the Mods folder.")


def _walk(folder):
    """Every file below folder; links are refused (moving them could point them elsewhere)."""
    for here, dirs, files in os.walk(_long(folder)):
        for n in dirs + files:
            if _is_link(os.path.join(here, n)):
                raise RuntimeError(link_text(Path(folder) / os.path.relpath(os.path.join(here, n), _long(folder))))
        for n in files:
            yield Path(folder) / os.path.relpath(os.path.join(here, n), _long(folder))


def find(game):
    """What lies in a classic install, as paths relative to the game folder: {"ours", "carry", "others", "stay"}.
    ours -> backup, carry -> engine root (moved), others = other authors' files -> new Mods/Performance, stay = left alone."""
    game = Path(game)
    out = {"ours": [], "carry": [], "others": [], "stay": []}
    for p in sorted(game.iterdir()):
        if p.name.lower() in ("mods", "performance", "common"):
            if _is_link(p):
                raise RuntimeError(link_text(p))
        elif p.name in CARRY:
            out["carry"].append(p.name)
        elif root_is_ours(p):
            out["ours"].append(p.name)
    for sub in install_mod.ASI_SUBDIRS:
        if (game / sub).is_dir():
            out["ours"] += [f"{sub}/{p.name}" for p in sorted((game / sub).iterdir()) if p.is_file() and _CODE.fullmatch(p.name)
                            and re.search(r"\.asi", p.name, re.I)]
    if (game / "Common").is_dir():
        out["ours"] += [f"Common/{p.name}" for p in sorted((game / "Common").iterdir())
                        if p.is_file() and re.fullmatch(r"Core\.dll.*", p.name, re.I)]
    for tree in TREES:
        base = game / tree
        if not base.is_dir():
            continue
        for p in sorted(base.iterdir()):
            rel = f"{tree}/{p.name}"
            if rel in TREES:
                continue
            if p.is_dir() and tree == "Mods" and FORGE.fullmatch(p.name):  # outfit copies of an older Mod Forge
                out["ours"].append(rel)
            elif p.is_file():
                (out["ours"] if _ours_by_name(p.name) else out["stay"]).append(rel)
            elif rel.lower() in OUR_FOLDERS:
                for f in _walk(p):
                    r = f.relative_to(game).as_posix()
                    below = r[len(rel) + 1:]
                    ours = _ours_by_name(below.split("/")[0]) or below.lower() in IN_OUR_FOLDERS or bool(FORGE.fullmatch(below.split("/")[0]))
                    out["ours" if ours else "others"].append(r)
            elif (p / "manifest.ini").is_file():  # another author's mod for our loader
                out["others"] += [f.relative_to(game).as_posix() for f in _walk(p)]
            else:
                out["stay"].append(rel)  # e.g. files for the Loose File Loader, which reads <game>/mods
    return out


def data_files(game):
    """(old path, new path) of the player's own data; the first one that is there wins."""
    learned = [(f"{folder}/{p.name}", f"{LEARNED}/{p.name}") for folder in (LEARNED, LEARNED_OLD)
               for p in sorted((Path(game) / folder).glob("pj_*.bin"))]
    return [*DATA, *learned]


def has_old_install(game):
    """True when the classic layout (or what is left of one) is in the game folder."""
    game = Path(game)
    if install_mod.has_install(game):
        return True
    return any((game / rel.rsplit("/", 1)[0]).is_dir() and (game / rel).is_file() for rel in install_mod.MODULE_DLL.values())


def _journals(game):
    return sorted((Path(game) / engine_layout.FOLDER / BACKUPS).glob("*/" + JOURNAL))


def _save(path, value):
    tmp = str(path) + ".new"
    with open(_long(tmp), "w", encoding="utf-8") as f:
        json.dump(value, f, indent=1)
        f.flush()
        os.fsync(f.fileno())
    os.replace(_long(tmp), _long(path))


def _copy_favorites(src, dst):
    os.makedirs(_long(Path(dst).parent), exist_ok=True)
    with open(_long(src), "rb") as f:
        data = install_mod.favorites(f.read())
    tmp = str(dst) + ".nioh3-new"
    with open(_long(tmp), "wb") as f:
        f.write(data)
    os.replace(_long(tmp), _long(dst))


def _copy(src, dst):
    os.makedirs(_long(Path(dst).parent), exist_ok=True)
    tmp = str(dst) + ".nioh3-new"
    shutil.copy2(_long(src), _long(tmp))
    if install_mod.sha(Path(_long(tmp))) != install_mod.sha(Path(_long(src))):
        os.unlink(_long(tmp))
        raise RuntimeError(f"Copy check failed: {src}")
    os.replace(_long(tmp), _long(dst))


def _tidy_up(folders, stop):
    """Remove folders that are empty now, deepest first, never `stop` or above."""
    todo = set()
    for f in folders:
        while f != stop and stop in f.parents:
            todo.add(f)
            f = f.parent
    for f in sorted(todo, key=lambda p: len(p.parts), reverse=True):
        try:
            os.rmdir(_long(f))
        except OSError:
            pass


def undo(journal_path, game):
    """Put every file of an unfinished clean install back. Repeatable. Returns what could not be put back."""
    journal_path, game = Path(journal_path), Path(game)
    journal = json.loads(journal_path.read_text(encoding="utf-8"))
    left = []
    for op in reversed(journal["ops"]):
        src, dst = Path(op["src"]), Path(op["dst"])
        try:
            if op["do"] == "copy":
                if _exists(dst):
                    os.unlink(_long(dst))
            elif _exists(dst):
                if _exists(src):
                    if op["name"].lower() != "nioh3engine.asi":  # written again by the install that stopped
                        raise RuntimeError("a file with that name is there again")
                    os.unlink(_long(src))
                os.makedirs(_long(src.parent), exist_ok=True)
                os.replace(_long(dst), _long(src))
        except (OSError, RuntimeError) as e:
            left.append(f"{op['name']}: {e} (kept in {dst})")
    journal["state"] = "undone" if not left else "undone, see left"
    journal["left"] = left
    _save(journal_path, journal)
    engine = game / engine_layout.FOLDER
    if not left:
        for name in (JOURNAL, NOTE, "dinput8.dll"):
            if _exists(journal_path.parent / name):
                os.unlink(_long(journal_path.parent / name))
    mods = Path(journal["mods"])
    dirs = {Path(op["dst"]).parent for op in journal["ops"]} | {mods / f[len("mods/"):] for f in OUR_FOLDERS if f.startswith("mods/")}
    _tidy_up({d for d in dirs if mods in d.parents}, mods)
    for here, _, _ in os.walk(_long(engine), topdown=False):  # what the new install had made is empty now
        try:
            os.rmdir(here)
        except OSError:
            pass
    return left


def recover(game):
    """A clean install that was cut off (power, crash) is undone. True when there was one."""
    done = False
    for j in _journals(game):
        journal = json.loads(j.read_text(encoding="utf-8"))
        if journal.get("state") != "moving":
            continue
        if engine_layout.detect(game).tidy and not (Path(game) / ".nioh3-mod-install.lock").exists():
            journal["state"] = "done"  # the new install had finished; only this last note was missing
            _save(j, journal)
            continue
        engine = Path(game) / engine_layout.FOLDER
        for rel in (engine_layout.ENGINE_INI, "Common/Core.dll"):  # half an install: without these two it does not count as one
            if (engine / rel).is_file():
                os.unlink(engine / rel)
        left = undo(j, game)
        if left:
            raise RuntimeError("An earlier clean install stopped half-way and could not be undone completely:\n  " + "\n  ".join(left))
        lock = Path(game) / ".nioh3-mod-install.lock"
        if lock.is_file():
            lock.unlink()
        done = True
    return done


def note_text(stamp, moved, layout):
    return "\r\n".join([
        "Nioh 3 Engine: your old mod files, moved here by the clean install of " + stamp + ".", "",
        "Nothing was deleted. The folders here are the same as they were in the game folder.",
        "Your old settings are the .ini files. The new install started with the default settings;",
        "to get old ones back, copy a .ini to the same place below " + str(layout.engine) + " while the game is closed.", "",
        "The game does not read this folder. You can delete it when you do not need it any more.",
        "Files here: " + str(moved), ""])


def run(game, mods, install, running=install_mod.game_running, say=print):
    """Move the old install away, then call install(layout) for the new one. Everything goes back when anything fails.
    Returns {"backup", "layout", "carried", "others", "stay", "ours", "result"}."""
    game = Path(game).resolve()
    if running():
        raise RuntimeError("Close Nioh 3 before installing/updating")
    if _exists(game / "shrine-vanilla.json"):
        raise RuntimeError("Mod Forge has switched the game to Vanilla mode. Open Mod Forge, click Restore Mods, close it and run Setup again")
    if _exists(game / ".nioh3-mod-install.lock"):
        raise RuntimeError("Another install is running or was cut off (.nioh3-mod-install.lock in the game folder)")
    engine = game / engine_layout.FOLDER
    for p in (engine, engine / BACKUPS):
        if _exists(p) and (_is_link(p) or not p.is_dir()):
            raise RuntimeError(f"Not a normal folder: {p}")
    layout = engine_layout.Layout(game, "tidy", Path(mods).resolve() if mods else None)
    install_mod.check_mods_folder(layout)
    found = find(game)
    now = datetime.datetime.now()
    stamp, n = now.strftime("%Y-%m-%d %H-%M-%S"), 2
    backup = engine / BACKUPS / stamp
    while _exists(backup):
        backup = engine / BACKUPS / f"{stamp} ({n})"
        n += 1
    ops, taken = [], set()

    def add(do, rel, dst):
        ops.append({"do": do, "name": rel, "src": str(game / rel), "dst": str(dst)})

    here = os.stat(_long(game)).st_dev
    at = layout.mods
    while not at.exists():
        at = at.parent
    same_disk = os.stat(at).st_dev == here
    # The loader first: a cut-off run then starts the plain game, never half a mod.
    ours = sorted(found["ours"], key=lambda r: r.lower() != "nioh3engine.asi")
    data = []
    for src, dst in data_files(game):
        if (game / src).is_file() and dst not in taken and not _exists(layout.target(dst)):
            taken.add(dst)
            data.append(src)
            add("copy", src, layout.target(dst))
    for rel in ours:
        add("move", rel, backup / rel)
    carried = []
    for rel in found["carry"]:
        dst = engine / rel
        add("move", rel, backup / rel if _exists(dst) else dst)
        if not _exists(dst):
            carried.append(rel)
    others = []
    for rel in found["others"]:
        dst = layout.target(rel)
        if _exists(dst):
            add("move", rel, backup / rel)
            continue
        others.append(rel)
        if same_disk or not rel.lower().startswith("mods/"):
            add("move", rel, dst)
        else:
            add("copy", rel, dst)
            add("move", rel, backup / rel)
    os.makedirs(_long(backup), exist_ok=True)
    journal_path = backup / JOURNAL
    journal = {"state": "moving", "date": stamp, "game": str(game), "mods": str(layout.mods), "ops": ops}
    _save(journal_path, journal)
    old_loader = game / "dinput8.dll"
    if old_loader.is_file():
        _copy(old_loader, backup / "dinput8.dll")
    with open(_long(backup / NOTE), "w", encoding="utf-8", newline="") as f:
        f.write(note_text(stamp, sum(1 for o in ops if o["dst"].startswith(str(backup))), layout))
    names = {p.name for p in game.iterdir()}
    try:
        for i, op in enumerate(ops):
            if i % 50 == 0 and running():  # asks Windows for its process list, so not for every file
                raise RuntimeError("Nioh 3 was started; the clean install stopped")
            if op["do"] == "copy":
                (_copy_favorites if op["name"].endswith("Nioh3BossRematch_favorites.txt") else _copy)(op["src"], op["dst"])
            else:
                os.makedirs(_long(Path(op["dst"]).parent), exist_ok=True)
                os.replace(_long(op["src"]), _long(op["dst"]))
        say(f"Moved {len(ours)} old mod files and folders to {backup}")
        result = install(layout)
    except BaseException as error:
        problems = _undo_loaders(game, names, backup)
        problems += undo(journal_path, game)
        if problems:
            raise RuntimeError(f"{error}\nThese old files could not be put back, copy them yourself from {backup}:\n  " + "\n  ".join(problems)) from error
        raise
    journal["state"] = "done"
    _save(journal_path, journal)
    _tidy_up({(game / rel).parent for rel in found["ours"] + found["others"]}
             | {game / f for f in OUR_FOLDERS} | {game / t for t in TREES} | {game / "Common"}, game)
    return {"backup": backup, "layout": layout, "carried": carried + data, "others": others, "stay": found["stay"], "ours": ours,
            "result": result}


def _undo_loaders(game, names, backup):
    """install() put its own files back; also take back the old dinput8.dll it saved as an .asi and the loaders it switched off."""
    problems = []
    try:
        old = (backup / "dinput8.dll").read_bytes() if (backup / "dinput8.dll").is_file() else None
        for p in list(game.iterdir()):
            if p.name in names or not p.is_file():
                continue
            if old and re.fullmatch(r"(?:cancel|nioh3fps|dinput8Proxy)(?:-\d+)?\.asi|dinput8Hooked\.dll", p.name) and p.read_bytes() == old:
                p.unlink()
            m = re.fullmatch(r"(winmm\.dll|version\.dll)\.shrine-off(?:\.\d+)?", p.name)
            if m and m.group(1) in names and not (game / m.group(1)).exists():
                os.replace(p, game / m.group(1))
    except OSError as e:
        problems.append(f"loader files: {e}")
    return problems
