"""Nioh 3 mod one-click setup (human #60944/#60948, 2026-11-01).

Windows: double-click Nioh3-Setup.exe.   Linux/Steam Deck/Ally: python3 Nioh3-Setup-Linux.pyz
It finds Nioh 3 through Steam, waits for the game to close, backs up saves and replaced files, and installs the
whole full-install zip embedded in it (dinput8.dll loader, mods, settings, data, updater, restore scripts).
2.0.28: everything goes into <game>/Nioh3Engine; the game folder itself only holds dinput8.dll and Nioh3Engine.asi (the ASI
loader needs both there). An older install in the game folder: Setup offers a clean install (old mod files move to a dated
backup, see release/clean_install.py) or keeps it where it is. A tidy install is updated in place, settings kept. On Linux it also turns on the dinput8 loader in the game's Proton prefix,
so no Steam launch option is needed. No copying by hand.
When the install succeeds it opens Mod Forge (as the normal user, never elevated; Linux only with a desktop session).
--no-launch / --silent skip that.

Build: tools/setup/build-setup.ps1 -Zip FULL.zip  (exe)  /  py -I tools/setup/build_linux.py FULL.zip OUT.pyz
"""
import argparse
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile

APPID = "3681010"
FROZEN = getattr(sys, "frozen", False)
ZIPAPP = not FROZEN and zipfile.is_zipfile(sys.argv[0]) if sys.argv and sys.argv[0] else False
HERE = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent))
if not FROZEN and not ZIPAPP:
    REPO = Path(__file__).resolve().parents[2]
    sys.path[:0] = [str(REPO / "release"), str(REPO / "tools" / "updater")]
import clean_install  # noqa: E402
import engine_layout  # noqa: E402
import install_mod  # noqa: E402
import updater  # noqa: E402

OVERRIDE_KEY = "[Software\\\\Wine\\\\DllOverrides]"
# Setup's own folder (user request, 2.0.28): its scratch copy of the payload and its log go into "<folder of
# Nioh3-Setup.exe>\\Nioh 3 Engine\\", never loose into Downloads. Re-runs reuse it. Not made when the setup sits in
# the game folder (the game folder stays tidy) or when its folder is read-only (then %TEMP%, as before 2.0.28).
SETUP_FOLDER = "Nioh 3 Engine"
SETUP_LOG = "Nioh3-Setup.log"
LOG_CAP = 1024 * 1024


def bundled(name):
    """Bytes of a file shipped inside the exe / pyz (None when missing)."""
    if ZIPAPP:
        with zipfile.ZipFile(sys.argv[0]) as z:
            return z.read(name) if name in z.namelist() else None
    p = HERE / name
    return p.read_bytes() if p.is_file() else None


def setup_dir():
    """Folder holding Nioh3-Setup.exe / Nioh3-Setup-Linux.pyz; None when run from a source checkout."""
    if FROZEN:
        return Path(sys.executable).resolve().parent
    if ZIPAPP:
        return Path(sys.argv[0]).resolve().parent
    return None


def setup_home(base, game=None):
    """<base>/Nioh 3 Engine, created when missing (idempotent). None when there is no base, base is the game
    folder, or the folder cannot be made or written (read-only Program Files copy, full disk). Never raises."""
    if base is None:
        return None
    try:
        base = Path(base).resolve()
        if engine_layout.find_game(base) is not None or (game is not None and base == Path(game).resolve()):
            return None
        home = base / SETUP_FOLDER
        if home.is_symlink() or (home.exists() and not home.is_dir()):
            return None
        home.mkdir(exist_ok=True)
        probe = home / (".write-test-" + str(os.getpid()))
        probe.write_bytes(b"")
        probe.unlink()
        return home
    except OSError:
        return None


class _Tee(io.TextIOBase):
    """Console output also goes to Nioh3-Setup.log (the console closes on a double-click run)."""

    def __init__(self, stream, log):
        self.stream, self.log = stream, log

    def write(self, text):
        self.stream.write(text)
        try:
            self.log.write(text)
            self.log.flush()
        except (OSError, ValueError):
            pass
        return len(text)

    def flush(self):
        self.stream.flush()


def open_log(home):
    """Append to <home>/Nioh3-Setup.log (started fresh above LOG_CAP). None when it cannot be opened."""
    if home is None:
        return None
    try:
        p = home / SETUP_LOG
        mode = "w" if p.is_file() and p.stat().st_size > LOG_CAP else "a"
        return p.open(mode, encoding="utf-8", errors="replace")
    except OSError:
        return None


def proton_prefix(game):
    return game.parent.parent / "compatdata" / APPID / "pfx"  # steamapps/common/Nioh3 -> steamapps/compatdata


def saves_dir(game):
    if os.name == "nt":
        local = os.environ.get("LOCALAPPDATA")
        if not local:
            raise RuntimeError("LOCALAPPDATA is not set; use --save-root")
        return Path(local) / "KoeiTecmo" / "NIOH3"
    pfx = proton_prefix(game)
    if pfx.is_dir():
        return pfx / "drive_c/users/steamuser/AppData/Local/KoeiTecmo/NIOH3"
    return Path.home() / ".local/share/nioh3-mod/no-prefix-saves"  # game never started: nothing to back up


def enable_loader(pfx):
    """Linux: dinput8=native,builtin in the prefix registry (same effect as WINEDLLOVERRIDES launch option)."""
    reg = pfx / "user.reg"
    if not reg.is_file():
        return False
    text = reg.read_text(encoding="utf-8", errors="surrogateescape")
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    start = next((i for i, l in enumerate(lines) if l.startswith(OVERRIDE_KEY)), None)
    entry = '"dinput8"="native,builtin"'
    if start is None:
        lines += ["", OVERRIDE_KEY, entry]
    else:
        end = next((i for i in range(start + 1, len(lines)) if lines[i].startswith("[")), len(lines))
        for i in range(start + 1, end):
            if lines[i].lower().startswith('"dinput8"='):
                lines[i] = entry
                break
        else:
            lines.insert(start + 1 + (1 if start + 1 < end and lines[start + 1].startswith("#time") else 0), entry)
    new = nl.join(lines)
    if new != text:
        (pfx / "user.reg.nioh3-setup.bak").write_text(text, encoding="utf-8", errors="surrogateescape")
        tmp = reg.with_suffix(".reg.new")
        tmp.write_text(new, encoding="utf-8", errors="surrogateescape")
        os.replace(tmp, reg)
    return True


def install_payload(payload, game, saves, work=None, **kw):
    """Unpack the embedded full-install zip (Layout 1 or Layout 2) and install it (backup of saves and replaced files first).

    work: folder for the scratch copy (Setup's own folder); None = the system temp folder. Removed either way."""
    with tempfile.TemporaryDirectory(prefix="nioh3-setup-", dir=str(work) if work else None) as tmp:
        tmp_root = Path(tmp).resolve()
        with zipfile.ZipFile(io.BytesIO(payload)) as z:
            allowed_nested = set(install_mod.FILES)
            for info in z.infolist():
                name = info.filename
                if info.is_dir():
                    continue
                if "\\" in name or name.startswith("/") or name.startswith(".") or ":" in name:
                    raise RuntimeError(f"Unexpected path in payload: {name}")
                parts = Path(name).parts
                if not parts or any(p in ("", ".", "..") for p in parts):
                    raise RuntimeError(f"Unexpected path in payload: {name}")
                if "/" in name and name not in allowed_nested:
                    raise RuntimeError(f"Unexpected path in payload: {name}")
                # Reject symlinks in zip
                if (info.external_attr >> 16) & 0o170000 == 0o120000:
                    raise RuntimeError(f"Symlink refused in payload: {name}")
                dest = (tmp_root / name).resolve()
                if not str(dest).startswith(str(tmp_root) + os.sep):
                    raise RuntimeError(f"Path escapes temp dir: {name}")
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(z.read(info))
        return install_mod.install(tmp, game, saves, Path(saves).parent / "NIOH3-mod-backups", fresh_ok=True, **kw)


def forge_target(game):
    """The installed Mod Forge launcher (None when this install has none)."""
    engine = engine_layout.detect(game).engine
    p = engine / "Nioh3ModForge.exe" if os.name == "nt" else engine / "Nioh3ModForge" / "linux" / "shrine.sh"
    return p if p.is_file() else None


def is_elevated():
    """Windows: True when this process runs elevated (Run as administrator / UAC). Never raises."""
    if os.name != "nt":
        return False
    try:
        import ctypes
        from ctypes import wintypes
        k32, adv = ctypes.WinDLL("kernel32", use_last_error=True), ctypes.WinDLL("advapi32", use_last_error=True)
        k32.GetCurrentProcess.restype = wintypes.HANDLE
        adv.OpenProcessToken.argtypes = (wintypes.HANDLE, wintypes.DWORD, ctypes.POINTER(wintypes.HANDLE))
        adv.GetTokenInformation.argtypes = (wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD,
                                            ctypes.POINTER(wintypes.DWORD))
        tok = wintypes.HANDLE()
        if not adv.OpenProcessToken(k32.GetCurrentProcess(), 0x0008, ctypes.byref(tok)):  # TOKEN_QUERY
            return False
        try:
            val, got = wintypes.DWORD(), wintypes.DWORD()
            if not adv.GetTokenInformation(tok, 20, ctypes.byref(val), 4, ctypes.byref(got)):  # TokenElevation
                return False
            return bool(val.value)
        finally:
            k32.CloseHandle(tok)
    except Exception:
        return False


def has_display(env=None):
    env = os.environ if env is None else env
    return bool(env.get("DISPLAY") or env.get("WAYLAND_DISPLAY"))


def forge_command(game, elevated=False, shortcut=None):
    """(argv, popen kwargs) that open Mod Forge on `game`, detached, in the game folder; None when not installed.

    Windows elevated: hand the start to explorer.exe, which runs it in the user's normal (unelevated) desktop
    session. A .lnk carries --root and the working folder (explorer.exe takes no arguments for the program).
    """
    target = forge_target(game)
    if target is None:
        return None
    kw = {"cwd": str(game), "stdin": subprocess.DEVNULL, "stdout": subprocess.DEVNULL,
          "stderr": subprocess.DEVNULL, "close_fds": True}
    if os.name == "nt":
        kw["creationflags"] = 0x00000008 | 0x00000200  # DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP
        if elevated:
            explorer = Path(os.environ.get("SystemRoot") or os.environ.get("WINDIR") or r"C:\Windows") / "explorer.exe"
            return [str(explorer), str(shortcut or target)], kw
        return [str(target), "--root", str(game)], kw
    kw["start_new_session"] = True
    return ["sh", str(target), "--root", str(game)], kw


def _launch_shortcut(target, game):
    """Windows: a .lnk in %TEMP% that starts Mod Forge with --root and the game folder as working folder."""
    try:
        lnk = Path(tempfile.gettempdir()) / "Nioh3-Setup-open-Mod-Forge.lnk"
        esc = lambda s: str(s).replace("'", "''")
        ps = (f"$s=(New-Object -ComObject WScript.Shell).CreateShortcut('{esc(lnk)}');"
              f"$s.TargetPath='{esc(target)}';$s.Arguments='--root \"{esc(game)}\"';"
              f"$s.WorkingDirectory='{esc(game)}';$s.Save()")
        if lnk.exists():
            lnk.unlink()
        subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                       check=False, capture_output=True, timeout=15)
        return lnk if lnk.is_file() else None
    except Exception:
        return None


def launch_forge(game, popen=None, elevated=None, env=None, shortcut=_launch_shortcut, as_root=None):
    """Open Mod Forge after a successful install, as the normal user, detached. Returns True when started.

    Never raises: a failed start only prints where Mod Forge is, the install itself already succeeded.
    """
    target = forge_target(game)
    if target is None:
        return False
    try:
        if os.name != "nt":
            if not has_display(env):
                print(f"No desktop session found; open Mod Forge later: {target}")
                return False
            if as_root is None:
                as_root = hasattr(os, "geteuid") and os.geteuid() == 0
            if as_root:
                print(f"Setup runs as root, so Mod Forge was not opened; open it as your user: {target}")
                return False
        elevated = is_elevated() if elevated is None else elevated
        lnk = shortcut(target, game) if (os.name == "nt" and elevated and shortcut) else None
        argv, kw = forge_command(game, elevated, lnk)
        (popen or subprocess.Popen)(argv, **kw)
        print("Opening Nioh 3 Mod Forge...")
        return True
    except Exception as e:
        print(f"Could not open Mod Forge ({e}); open it yourself: {target}")
        return False


def interactive(args_silent):
    return not args_silent and sys.stdin is not None and sys.stdin.isatty()


def ask_clean(ask=input):
    """An older install is in the game folder: 1 = clean install (Enter), 2 = keep it. "" on a closed console = keep."""
    print("""
An older install of this mod is in your game folder.

  [1] Clean install (recommended)
      The old mod files move into a dated backup folder, nothing is deleted. The new version goes into its own
      folder, "Nioh3Engine", with the default settings. Your best scores, records, lists, favorites and outfits
      come along. Other mods keep working. Game saves are only backed up, never changed.
  [2] Keep the current folders and settings, only update the files
""")
    while True:
        try:
            answer = ask("Type 1 or 2 and press Enter (Enter alone = 1): ").strip()
        except EOFError:
            return False
        if answer in ("", "1", "2"):
            return answer != "2"


def ask_mods_dir(game, ask=input, check=None):
    """Where the Mods folder goes; None = the default inside Nioh3Engine."""
    default = game / engine_layout.FOLDER / "Mods"
    while True:
        try:
            answer = ask(f"Mods folder (press Enter for {default}): ").strip().strip('"')
        except EOFError:
            return None
        if not answer or Path(answer) == default:
            return None
        try:
            return check_mods_dir(game, answer)
        except (RuntimeError, OSError) as e:
            print(f"{e}")


def check_mods_dir(game, folder):
    folder = Path(folder).expanduser()
    if not folder.is_absolute():
        raise RuntimeError("Give the whole path of the Mods folder, for example D:\\Nioh 3 Mods")
    folder = folder.resolve()
    if folder == (game / engine_layout.FOLDER / "Mods").resolve():
        return None
    install_mod.check_mods_folder(engine_layout.Layout(game, "tidy", folder))
    return folder


def wait_forge_closed(may_wait):
    """A clean install moves Mod Forge itself; an open one would go on writing its files to the old places."""
    def is_open():
        if os.name != "nt":
            return False
        r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Nioh3ModForge.exe", "/FO", "CSV", "/NH"], capture_output=True, text=True)
        return "nioh3modforge.exe" in r.stdout.lower()
    if not is_open():
        return
    if not may_wait:
        raise RuntimeError("Close Mod Forge before the clean install")
    print("Please close Mod Forge. Waiting here; Setup will continue automatically...", flush=True)
    while is_open():
        time.sleep(2)


def show_places(game, layout, backup, clean=None):
    """The last thing a player reads: where everything is now."""
    print("\nWhere everything is now:")
    print(f"  Game folder:         {game}")
    if layout.tidy:
        print("                       (only dinput8.dll and Nioh3Engine.asi of this mod; they load the rest)")
    print(f"  Mod folder:          {layout.engine}")
    print(f"  Mods:                {layout.mods}")
    if clean:
        print(f"  Your old mod files:  {clean['backup']}")
    print(f"  Backup of saves:     {backup}")
    if clean:
        if clean["carried"]:
            print("  Taken along:         " + ", ".join(sorted({Path(c).name for c in clean['carried']})))
        if clean["others"]:
            print("  Other mods moved to the new Mods folder: " + ", ".join(sorted({"/".join(o.split("/")[:2]) for o in clean["others"]})))
        if clean["stay"]:
            print("  Left where it was:   " + ", ".join(clean["stay"]))
        print("  Settings:            the defaults. Your old ones (.ini) are in the folder with the old mod files.")
    print()


def choose_layout(game, clean=None, mods_dir=None, ask=None):
    """(layout, clean install?). clean: True/False = decided on the command line, None = ask, or keep when we cannot ask."""
    found = engine_layout.detect(game)
    if found.tidy:
        if mods_dir is not None and check_mods_dir(game, mods_dir) != (found.mods if found.moved_mods else None):
            raise RuntimeError(f"The Mods folder of this install is {found.mods}. To move it, move the folder and change ModsFolder in "
                               f"{found.engine / engine_layout.ENGINE_INI}")
        return found, False
    old = clean_install.has_old_install(game)
    if old:
        if clean is None:
            clean = ask_clean(ask) if ask else False
        if not clean:
            if mods_dir is not None:
                raise RuntimeError("--mods-dir needs a clean install (--clean-install) when an older install is in the game folder")
            return found, False
    if mods_dir is not None:
        mods = check_mods_dir(game, mods_dir)
    else:
        mods = ask_mods_dir(game, ask) if ask else None
    return engine_layout.Layout(game, "tidy", mods), old


def run(game_dir=None, saves=None, payload=None, launch=True, home_base=None, clean=None, mods_dir=None, ask=None):
    version = (bundled("version.txt") or b"?").decode().strip()
    payload = payload or bundled("payload.zip")
    if not payload:
        raise RuntimeError("This setup has no payload.zip inside; download it again")
    print(f"Nioh 3 Mod Setup {version}")
    game = updater.choose_game(game_dir)
    print(f"Game folder: {game}")
    home = setup_home(home_base if home_base is not None else setup_dir(), game)
    if home is not None:
        print(f"Setup files: {home}")
    updater.wait_stopped()
    saves = Path(saves) if saves else saves_dir(game)
    saves.mkdir(parents=True, exist_ok=True)
    if clean_install.recover(game):
        print("An earlier clean install was cut off; the old files are back where they were.")
    layout, do_clean = choose_layout(game, clean, mods_dir, ask)
    cleaned = None
    if do_clean:
        wait_forge_closed(ask is not None)
        cleaned = clean_install.run(game, layout.mods if layout.moved_mods else None,
                                    lambda lay: install_payload(payload, game, saves, work=home, layout=lay))
        backup = cleaned["result"]
    else:
        backup = install_payload(payload, game, saves, work=home, layout=layout)
    engine = layout.engine
    print(f"Installed {version}. Backup of saves and replaced files: {backup}")
    if os.name != "nt":
        if enable_loader(proton_prefix(game)):
            print("Loader turned on in the game's Proton prefix (no Steam launch option needed).")
        else:
            print("Start Nioh 3 once, then run this setup again to turn the loader on,")
            print('or set the Steam launch option:  WINEDLLOVERRIDES="dinput8=n,b" %command%')
        forge_script = engine / "Nioh3ModForge" / "linux" / "shrine.sh"
        if forge_script.is_file():
            apps = Path.home() / ".local" / "share" / "applications"
            if apps.is_dir():
                try:
                    desktop = apps / "nioh3-mod-forge.desktop"
                    desktop.write_text(
                        "[Desktop Entry]\nType=Application\nName=Nioh 3 Mod Forge\n"
                        "Comment=Manage Nioh 3 mods, settings, and keybinds\n"
                        f'Exec=sh "{forge_script}" --root "{game}"\n'
                        "Terminal=false\nCategories=Game;\n",
                        encoding="utf-8",
                    )
                    desktop.chmod(0o755)
                except OSError:
                    pass
            print(f"Mod manager installed: {forge_script}")
    elif (engine / "Nioh3ModForge.exe").is_file():
        forge_exe = engine / "Nioh3ModForge.exe"
        _create_windows_start_shortcut(forge_exe)
        print(f"Mod manager installed: {forge_exe} (also added to Windows Start Menu as 'Nioh 3 Mod Forge').")
    show_places(game, layout, backup, cleaned)
    if cleaned is None:
        print("Existing .ini settings were kept.")
    print("Start Nioh 3; the mod menu opens with F10 (or Start x3 / Esc x3).")
    print("Later updates: " + later_updates(engine))
    if launch:
        launch_forge(game)
    return backup


def later_updates(engine, windows=os.name == "nt"):
    """What updates the mods on this system. The old Linux Mod Forge (Python) has no update of its own."""
    if windows:
        return "Nioh3ModForge.exe, in-game Update page, or Nioh3Updater.exe in the mod folder."
    own = (engine / "Nioh3ModForge" / "Nioh3ModForge-Linux").is_file()
    return ("Mod Forge, or " if own else "") + "a newer Nioh3-Setup-Linux.pyz."


def _create_windows_start_shortcut(target_exe: Path) -> None:
    """Create Start Menu shortcut so 'Nioh 3 Mod Forge' appears immediately in Windows Search."""
    if os.name != "nt":
        return
    try:
        import subprocess
        appdata = os.environ.get("APPDATA")
        if not appdata:
            return
        programs = Path(appdata) / "Microsoft" / "Windows" / "Start Menu" / "Programs"
        if not programs.is_dir():
            return
        lnk = programs / "Nioh 3 Mod Forge.lnk"
        esc = lambda s: str(s).replace("'", "''")
        ps = (
            f"$s=(New-Object -ComObject WScript.Shell).CreateShortcut('{esc(lnk)}');"
            f"$s.TargetPath='{esc(target_exe)}';"
            f"$s.WorkingDirectory='{esc(target_exe.parent)}';"
            f"$s.IconLocation='{esc(target_exe)},0';"
            f"$s.Description='Nioh 3 Mod Forge — Mod Manager, Settings & Keybinds';"
            "$s.Save()"
        )
        subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                       check=False, capture_output=True, timeout=15)
    except Exception:
        pass


def self_check():
    """Build gate (#187316): the packaged setup can import its modules and carries a complete payload.

    Reaching this function already proves `import install_mod` / `import updater` worked inside the bundle
    (v1.8.97's Setup.exe shipped without updater and crashed at launch), then installs into a temp folder.
    Touches no real game or save files.
    """
    version = (bundled("version.txt") or b"").decode().strip()
    payload = bundled("payload.zip")
    if not version or not payload:
        raise RuntimeError(f"bundle incomplete: version.txt={'yes' if version else 'MISSING'}, "
                           f"payload.zip={'yes' if payload else 'MISSING'}")
    with zipfile.ZipFile(io.BytesIO(payload)) as z:
        bad = z.testzip()
        if bad:
            raise RuntimeError(f"payload.zip is damaged at {bad}")
        names = z.namelist()
    if not callable(getattr(updater, "choose_game", None)):
        raise RuntimeError("bundled module updater has no choose_game(); wrong module was packaged")
    # Full install into a throw-away game folder (v1.8.89-1.8.97 Setup.exe failed here: install() had no fresh_ok).
    with tempfile.TemporaryDirectory(prefix="nioh3-selfcheck-") as tmp:
        game, saves = Path(tmp) / "game", Path(tmp) / "saves"
        game.mkdir(); saves.mkdir()
        (game / "Nioh3.exe").write_bytes(b"self-check")
        # Setup's own folder, next to a throw-away copy location (never the real Downloads folder).
        downloads = Path(tmp) / "downloads"
        downloads.mkdir()
        home = setup_home(downloads, game)
        if home is None or home.name != SETUP_FOLDER or setup_home(game, game) is not None:
            raise RuntimeError(f"setup folder not made as <dir>/{SETUP_FOLDER}: {home}")
        install_payload(payload, game, saves, work=home, running=lambda: False)  # the old layout still works
        if any(home.iterdir()):
            raise RuntimeError(f"setup scratch left behind in {home}: {[p.name for p in home.iterdir()]}")
        def check_files(layout):
            missing = [n for n in names if n in install_mod.FILES and not layout.target(n).is_file()]
            if missing or engine_layout.detect(game).kind != layout.kind:
                raise RuntimeError(f"{layout.kind} install left out {missing}")
        check_files(engine_layout.Layout(game))
        _self_check_forge_launch(game, names)
        # ... and the clean install turns it into the tidy one.
        done = clean_install.run(game, None, lambda lay: install_payload(payload, game, saves, work=home, running=lambda: False, layout=lay),
                                 running=lambda: False, say=lambda text: None)
        check_files(done["layout"])
        left = sorted(p.name for p in game.iterdir() if p.name not in ("Nioh3.exe", "dinput8.dll", "Nioh3Engine.asi", "Nioh3Engine"))
        if left:
            raise RuntimeError(f"clean install left {left} in the game folder")
        forge_note = _self_check_forge_launch(game, names)
    print(f"SELF-CHECK OK setup {version}: modules install_mod+engine_layout+clean_install+updater, payload {len(names)} files, test install OK, clean install OK, {forge_note}")
    return 0


def _self_check_forge_launch(game, names):
    """Mod Forge auto-open after install: the command targets the installed launcher, runs detached in the game
    folder, goes through explorer.exe when elevated, and a failing start never raises. Starts nothing."""
    shipped = "Nioh3ModForge.exe" if os.name == "nt" else "Nioh3-Mod-Forge-Linux.tar.gz"
    if shipped not in names:
        return "no Mod Forge in payload"
    target = forge_target(game)
    if target is None:
        raise RuntimeError("Mod Forge launcher missing after test install")
    calls = []
    env = {"DISPLAY": ":0"}
    for elevated in (False, True):
        if not launch_forge(game, popen=lambda a, **k: calls.append((a, k)), elevated=elevated, env=env,
                            shortcut=lambda t, g: None, as_root=False):
            raise RuntimeError("Mod Forge launch was not attempted")
    for argv, kw in calls:
        if Path(kw.get("cwd", "")) != game:
            raise RuntimeError(f"Mod Forge would start outside the game folder: {kw.get('cwd')}")
        if os.name == "nt" and not kw.get("creationflags", 0) & 0x8:
            raise RuntimeError("Mod Forge start is not detached")
        if os.name != "nt" and not kw.get("start_new_session"):
            raise RuntimeError("Mod Forge start is not detached")
    if os.name == "nt":
        if calls[0][0][0] != str(target) or not calls[1][0][0].lower().endswith("explorer.exe"):
            raise RuntimeError(f"unexpected Mod Forge launch commands {calls}")
    elif calls[0][0][1] != str(target):
        raise RuntimeError(f"unexpected Mod Forge launch command {calls[0][0]}")
    def boom(*a, **k):
        raise OSError("self-check: start refused")
    if launch_forge(game, popen=boom, elevated=False, env=env, shortcut=None, as_root=False):
        raise RuntimeError("failed Mod Forge start reported success")
    return "Mod Forge auto-open OK"


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--game-dir", type=Path)
    p.add_argument("--save-root", type=Path, help="Testing only: save folder to back up")
    p.add_argument("--no-pause", action="store_true", help="For scripted use (also skips opening Mod Forge)")
    p.add_argument("--no-launch", action="store_true", help="Do not open Mod Forge when setup finishes")
    p.add_argument("--silent", "--unattended", dest="silent", action="store_true",
                   help="Unattended install: no key press at the end and Mod Forge is not opened")
    how = p.add_mutually_exclusive_group()
    how.add_argument("--clean-install", dest="clean", action="store_const", const=True,
                     help="Older install in the game folder: move its files to a backup and install fresh into Nioh3Engine (no question)")
    how.add_argument("--keep-layout", dest="clean", action="store_const", const=False,
                     help="Older install in the game folder: keep it there and only update it (no question; the default with --silent)")
    p.add_argument("--mods-dir", type=Path, help="New install: put the Mods folder here instead of into Nioh3Engine")
    p.add_argument("--self-check", action="store_true", help="Build gate: check the bundle only, install nothing")
    args = p.parse_args(argv)
    if args.self_check:
        try:
            return self_check()
        except Exception as e:
            print(f"SELF-CHECK FAIL: {e}", file=sys.stderr)
            return 1
    log = open_log(setup_home(setup_dir()))
    out, err = sys.stdout, sys.stderr
    if log is not None:
        sys.stdout, sys.stderr = _Tee(out, log), _Tee(err, log)
    try:
        run(args.game_dir, saves=args.save_root,
            launch=not (args.no_launch or args.silent or args.no_pause), clean=args.clean, mods_dir=args.mods_dir,
            ask=input if interactive(args.silent or args.no_pause) else None)
        return 0
    except (Exception, KeyboardInterrupt) as e:
        print(f"Setup stopped: {e or 'Cancelled'}\nEverything Setup had changed was put back.", file=sys.stderr)
        return 1
    finally:
        if not (args.no_pause or args.silent):
            updater.pause()
        if log is not None:
            sys.stdout, sys.stderr = out, err
            log.close()


if __name__ == "__main__":
    sys.exit(main())
