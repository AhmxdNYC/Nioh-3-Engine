#!/usr/bin/env python3
"""The finished Windows program takes itself out of a made-up game, and goes on working after an update has replaced its file. Both by clicks.
Only the finished one shows it: it is one file that is moved while it runs, and .NET has unpacked its libraries into %TEMP%\\.net.

  py -I launcher/forge-app/tests/finished_windows.py Nioh3ModForge.exe      exit code 0: all right, 1: not, 2: it refuses to run here

Nobody sees it: it runs on a desktop of its own. All folders of the player are made up, and it does not start before Windows itself has said that
they are. Desktop and Documents do not follow the variables of Windows (OneDrive keeps them elsewhere): Mod Forge gets made-up ones by N3_TEST_DESKTOP
and N3_TEST_DOCUMENTS, and nothing is clicked before its log has said that it uses them. What is removed is kept in the made-up game folder (a choice of the uninstaller), so the player's Recycle Bin gets nothing. The game must
not run. As tests/uninstall-finished.sh, which does the first half on Linux.
"""
import contextlib
import ctypes as C
import ctypes.wintypes as W
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import uuid

ROOT = Path(__file__).resolve().parents[3]
NAME, TITLE = "Nioh3ModForge.exe", "Nioh 3 Mod Forge"
WIDE, HIGH = 1280, 800  # the size the places below are for

# Asks Windows for the folders of the player the way .NET does it, in a program with the same variables.
WHERE = r"""
import ctypes, uuid
def known(guid):
    at, id = ctypes.c_wchar_p(), (ctypes.c_byte * 16).from_buffer_copy(uuid.UUID(guid).bytes_le)
    ctypes.windll.shell32.SHGetKnownFolderPath(id, 0, None, ctypes.byref(at))
    return at.value or ""
for name, guid in dict(local="F1B32785-6FBA-4FCF-9D55-7B8E7F157091", roaming="3EB685DB-65F9-4CF6-A03A-E3EF65729F3D", programs="A77F5D77-2E2B-44C3-A6A2-ABA601054A51").items():
    print(name + "=" + known(guid))
temp = ctypes.create_unicode_buffer(500)
ctypes.windll.kernel32.GetTempPathW(500, temp)
print("temp=" + temp.value)
"""


class Refused(Exception):
    pass


class GameRuns(Refused):
    pass


def link(at, target):
    """A shortcut of Windows."""
    script = "$l=(New-Object -ComObject WScript.Shell).CreateShortcut('%s'); $l.TargetPath='%s'; $l.Save()" % (str(at).replace("'", "''"), str(target).replace("'", "''"))
    subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", script], check=True, stdin=subprocess.DEVNULL)


class Player:
    """A made-up player with a made-up game. Nothing in it is of this PC."""

    def __init__(self, box: Path, program: Path):
        self.box, self.home = box, box / "home"
        self.local, self.temp, self.game = self.home / "AppData/Local", box / "temp", box / "steamapps/common/Nioh3"
        self.menu = self.home / "AppData/Roaming/Microsoft/Windows/Start Menu/Programs"
        self.desktop, self.documents = self.home / "Desktop", self.home / "Documents"
        self.engine, self.state, self.net = self.game / "Nioh3Engine", self.local / "Nioh3Shrine", self.temp / ".net"
        self.saves = self.local / "KoeiTecmo/NIOH3/Savedata"
        self.exe = self.engine / NAME
        for d in (self.temp, self.menu, self.desktop, self.documents, self.engine / "Common", self.state, self.saves / "1", self.local / "Nioh3SaveManager/library"):
            d.mkdir(parents=True)
        windows = os.environ["SystemRoot"]
        self.variables = dict(USERPROFILE=self.home, HOME=self.home, LOCALAPPDATA=self.local, APPDATA=self.home / "AppData/Roaming", TEMP=self.temp, TMP=self.temp,
                              SystemRoot=windows, windir=windows, SystemDrive=windows[:2], PATH=Path(windows) / "System32", N3_NO_REAL_SEND="1",
                              N3_TEST_DESKTOP=self.desktop, N3_TEST_DOCUMENTS=self.documents)
        self.check()
        (self.game / "Nioh3.exe").write_bytes(b"MZ made up")
        (self.engine / "Common/Core.dll").write_text("core")
        (self.game / "Nioh3Engine.asi").write_text("loader")
        (self.engine / "Nioh3Engine.ini").write_text("[Mods]\n")
        (self.saves / "1/SAVEDATA.BIN").write_text("a save")
        (self.state / "game-folder.txt").write_text(str(self.game), encoding="utf-8")
        (self.state / "forge-prefs.json").write_text(json.dumps(dict(soundEnabled=False, autoUpdateOnStartup=False, launchWithGame=False,
                                                                     reportTipShown=True)))  # "How to report" would lie over the window; a hidden desktop is not a silent one
        shutil.copyfile(program, self.exe)

    def check(self):
        """Throws when the program could reach a folder of the real player."""
        answer = subprocess.run([sys.executable, "-I", "-c", WHERE], env={k: str(v) for k, v in self.variables.items()}, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        found = dict(line.split("=", 1) for line in answer.stdout.splitlines() if "=" in line)
        if len(found) != 4:
            raise Refused("Windows did not say which folders the program would use: " + answer.stderr[-300:])
        for name, path in found.items():
            if not path or not Path(path).resolve().is_relative_to(self.box):
                raise Refused(f"the program would use a real folder of this PC ({name})")

    def uses_ours(self):
        """An older Mod Forge does not know the two variables and would look at the real Desktop."""
        log = self.engine / "shrine-activity.log"
        return log.is_file() and "[TEST_PLACES]" in log.read_text(encoding="utf-8")


def game_runs():
    seen = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Nioh3.exe", "/FO", "CSV", "/NH"], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    return seen.returncode != 0 or "nioh3.exe" in seen.stdout.lower()


user, kernel = C.WinDLL("user32", use_last_error=True), C.WinDLL("kernel32", use_last_error=True)
user.CreateDesktopW.restype = C.c_void_p
user.CreateDesktopW.argtypes = [W.LPCWSTR, C.c_void_p, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
Each = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
user.EnumDesktopWindows.argtypes = [C.c_void_p, Each, W.LPARAM]
user.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
user.SetWindowPos.argtypes = [W.HWND, W.HWND] + [C.c_int] * 4 + [W.UINT]
kernel.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
kernel.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
kernel.GetExitCodeProcess.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
user.SetProcessDpiAwarenessContext.argtypes = [C.c_void_p]
user.SetProcessDpiAwarenessContext(C.c_void_p(-4))  # sizes and places as they are


class StartupInfo(C.Structure):
    _fields_ = [("size", W.DWORD), ("reserved", W.LPWSTR), ("desktop", W.LPWSTR), ("title", W.LPWSTR)] + [(n, W.DWORD) for n in "x y w h cw ch fill flags".split()] \
        + [("show", W.WORD), ("reserved2", W.WORD), ("reserved3", C.c_void_p), ("input", W.HANDLE), ("output", W.HANDLE), ("errors", W.HANDLE)]


class Started(C.Structure):
    _fields_ = [("process", W.HANDLE), ("thread", W.HANDLE), ("pid", W.DWORD), ("tid", W.DWORD)]


class Hidden:
    """A desktop nobody sees."""

    def __init__(self):
        self.name = "forge-finished-" + uuid.uuid4().hex
        self.handle = user.CreateDesktopW(self.name, None, None, 0, 0x10000000, None)
        if not self.handle:
            raise C.WinError(C.get_last_error())

    def start(self, player: Player, words):
        if words != "--demo" and game_runs():
            raise GameRuns("a Nioh3.exe is running")
        player.check()
        info, made = StartupInfo(desktop=self.name), Started()
        info.size = C.sizeof(info)
        variables = "".join(f"{k}={v}\0" for k, v in sorted(player.variables.items(), key=lambda v: v[0].upper())) + "\0"
        line = C.create_unicode_buffer(f'"{player.exe}" {words}')
        if not kernel.CreateProcessW(str(player.exe), line, None, None, False, 0x400, C.create_unicode_buffer(variables, len(variables)), str(player.temp), C.byref(info), C.byref(made)):
            raise C.WinError(C.get_last_error())
        return Program(self, made)

    def windows(self, pid):
        found = []

        def look(window, _):
            owner, text, at = W.DWORD(), C.create_unicode_buffer(300), W.RECT()
            user.GetWindowThreadProcessId(W.HWND(window), C.byref(owner))
            user.GetWindowTextW(W.HWND(window), text, 300)
            user.GetWindowRect(W.HWND(window), C.byref(at))
            if owner.value == pid and user.IsWindowVisible(W.HWND(window)) and at.right > at.left and at.bottom > at.top:  # Windows itself has some without a size
                found.append((window, text.value))
            return True
        user.EnumDesktopWindows(self.handle, Each(look), 0)
        return found


class Program:
    def __init__(self, desktop, made):
        self.desktop, self.process, self.pid = desktop, W.HANDLE(made.process), made.pid

    def runs(self):
        return kernel.WaitForSingleObject(self.process, 0) != 0

    def code(self):
        code = W.DWORD()
        kernel.GetExitCodeProcess(self.process, C.byref(code))
        return code.value

    def kill(self):
        if self.runs():
            kernel.TerminateProcess(self.process, 99)
            kernel.WaitForSingleObject(self.process, 5000)

    def window(self):
        return next((w for w, title in self.desktop.windows(self.pid) if title == TITLE), None)

    def opened(self):
        wait(lambda: self.window() or not self.runs(), 60)
        window = self.window()
        if not window:
            raise RuntimeError("no window opened")
        self.scale = user.GetDpiForWindow(W.HWND(window)) / 96
        wait(lambda: self.sized(window), 20)  # the program sets its own size too, a moment after the window is there
        time.sleep(1.5)
        if not self.sized(window):
            raise RuntimeError(f"the window does not get {WIDE} x {HIGH}")

    def sized(self, window):
        inner, outer = W.RECT(), W.RECT()
        user.GetClientRect(W.HWND(window), C.byref(inner))
        user.GetWindowRect(W.HWND(window), C.byref(outer))
        wide, high = round(WIDE * self.scale), round(HIGH * self.scale)
        if (inner.right, inner.bottom) == (wide, high):
            return True
        user.SetWindowPos(window, None, 0, 0, wide + outer.right - outer.left - inner.right, high + outer.bottom - outer.top - inner.bottom, 0x16)
        time.sleep(0.3)
        return False

    def type(self, text):
        for letter in text:
            user.PostMessageW(self.window(), 0x102, ord(letter), 1)
        time.sleep(0.5)

    def click(self, x, y):
        at = round(y * self.scale) << 16 | round(x * self.scale)
        for message, keys in ((0x200, 0), (0x201, 1), (0x202, 0)):  # moved, pressed, let go
            user.PostMessageW(self.window(), message, keys, at)
            time.sleep(0.15)
        time.sleep(0.8)

    def close(self):
        user.PostMessageW(self.window(), 0x10, 0, 0)


def wait(until, seconds=15):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if until():
            return True
        time.sleep(0.1)
    return False


bad = []


def check(ok, name):
    print(("PASS " if ok else "FAIL ") + name, flush=True)
    if not ok:
        bad.append(name)


@contextlib.contextmanager
def made_up():
    box = Path(tempfile.mkdtemp(prefix="forge-finished-")).resolve()
    try:
        yield box
    finally:
        for _ in range(20):  # a program that has just ended holds its file a moment longer
            shutil.rmtree(box, ignore_errors=True)
            if not box.exists():
                break
            time.sleep(0.5)


def replaced(desktop, program):
    """Setup or Nioh3Updater puts another version in the place of the open program. The one that is open has to go on: here it writes a report,
    which needs parts of the program that nothing needed before. It is the demo, so the core is cut off from this PC also when a game runs."""
    sys.path[:0] = [str(ROOT / "tools/updater"), str(ROOT / "release"), str(ROOT / "tools")]
    import updater
    with made_up() as box:
        player = Player(box, program)
        it = desktop.start(player, "--demo")
        try:
            it.opened()
            staged = player.engine / "staged"
            shutil.copyfile(program, staged)
            with open(staged, "r+b") as other:  # another version: nothing in it is where it was
                size = other.seek(0, 2)
                other.seek(4096)
                other.write(os.urandom(size - 4096))
            check(updater.replace_in_use(staged, player.exe) is not None, "replaced: the updater put another version in the place of the open program")
            it.click(967, 75)
            it.click(963, 632)  # More > Report issue
            it.type("The camera turns.")
            it.click(387, 535)  # Attach logs: off until the player says yes
            it.click(863, 634)  # Send. A test run reaches only this PC (N3_NO_REAL_SEND), so it is kept in the made-up game folder

            def kept(kind):
                return list(player.temp.glob("modforge-demo-*/**/report-*-modforge." + kind))
            wait(lambda: kept("zip") or not it.runs())
            check(it.runs() and kept("json") and kept("zip"), "replaced: the open program still writes a report, with its logs")
            it.close()
            check(wait(lambda: not it.runs()) and it.code() == 0, "replaced: and it closes as always")
        finally:
            it.kill()


def uninstalled(desktop, program, way):
    with made_up() as box:
        player = Player(box, program)
        ours, other = player.net / "Nioh3ModForge", player.net / "OtherProgram/lib.dll"
        for d in (ours / "OLDER", player.net / (NAME + ".new") / "UPDATE", other.parent):
            d.mkdir(parents=True)
        other.write_text("theirs")
        links = player.desktop / "Mods.lnk", player.temp / "Nioh3-Setup-open-Mod-Forge.lnk"
        for at in links:
            link(at, player.exe)
        link(player.desktop / "Other.lnk", Path(os.environ["SystemRoot"]) / "notepad.exe")
        it = desktop.start(player, f'--root "{player.game}"')
        try:
            it.opened()
            own = player.menu / "Nioh 3 Mod Forge.lnk"  # the program makes it at its start
            if not wait(own.is_file) or not (player.engine / "shrine-activity.log").is_file():
                raise Refused("the program did not use the made-up folders")
            if not wait(player.uses_ours):
                raise Refused("the program did not say that it uses the made-up Desktop and Documents")
            check(len(list(ours.iterdir())) == 2, f"{way}: .NET unpacked its libraries")
            it.click(967, 75)
            it.click(963, 668)  # More > Uninstall...
            if way == "everything":
                it.click(1040, 215)
            it.click(1202, 147)  # Uninstall...
            it.click(479, 447)  # keep the removed files in a folder, not in the Recycle Bin of this PC: nothing goes on before that is sure
            clicks = (player.engine / "shrine-activity.log").read_text(encoding="utf-8").splitlines()
            if "UI_CLICK" not in clicks[-1] or "Keep the removed files" not in clicks[-1]:
                raise RuntimeError("the choice to keep the removed files was not ticked: " + clicks[-1])
            it.click(804, 501)  # Uninstall
            wait(lambda: not player.exe.exists() or not it.runs(), 30)
            time.sleep(1)
            check(not player.exe.exists() and not (player.game / "Nioh3Engine.asi").exists() and (player.game / "Nioh3.exe").is_file(), f"{way}: the mods are gone, the game is there")
            check(it.runs() and any(ours.iterdir()), f"{way}: the libraries stay while it runs")
            it.close()
            check(wait(lambda: not it.runs()) and it.code() == 0, f"{way}: it closes")
            wait(lambda: not ours.exists(), 30)
            time.sleep(1)
            check(not ours.exists() and not (player.net / (NAME + ".new")).exists(), f"{way}: then its libraries go, also those of older versions and of an update")
            check(other.is_file(), f"{way}: another program's stay")
            check(not own.exists() and not any(at.exists() for at in links) and (player.desktop / "Other.lnk").is_file(), f"{way}: our shortcuts are gone, another one stays")
            left = {p.relative_to(player.game).as_posix() for p in player.game.rglob("*") if p.is_file() and "mods removed" not in p.relative_to(player.game).parts[0]}
            check(left == {"Nioh3.exe"} | ({"Nioh3Engine/Nioh3Engine.ini"} if way == "keep" else set()) and not list(player.game.rglob(NAME)), f"{way}: nothing else of ours is left: {sorted(left)}")
            check((player.saves / "1/SAVEDATA.BIN").read_text() == "a save", f"{way}: the save is there")
            check(player.state.exists() == (way == "keep"), f"{way}: Mod Forge's own folder " + ("stays" if way == "keep" else "is gone"))
        finally:
            it.kill()


def without_the_game(part, patience=900):
    """While a Nioh3.exe runs, Mod Forge does not uninstall. Other tests on this PC start one for a moment: what was seen meanwhile does not count."""
    end = time.monotonic() + patience
    while True:
        if not wait(lambda: not game_runs(), max(1, end - time.monotonic())):
            raise GameRuns("a Nioh3.exe is running")
        before, seen, done = len(bad), [], threading.Event()

        def watch():
            while not done.wait(0.5):
                if game_runs():
                    seen.append(1)
        watcher = threading.Thread(target=watch)
        watcher.start()
        try:
            part()
        except (GameRuns, RuntimeError):
            if not seen and not game_runs():
                raise
            seen.append(1)
        finally:
            done.set()
            watcher.join()
        if not seen:
            return
        del bad[before:]
        print("AGAIN: a Nioh3.exe was started meanwhile, so this round does not count", flush=True)
        if time.monotonic() > end:
            raise GameRuns("a Nioh3.exe is started again and again")


def main(args):
    if os.name != "nt" or len(args) != 1 or not Path(args[0]).is_file():
        print(__doc__)
        return 2
    program = Path(args[0]).resolve()
    try:
        desktop = Hidden()
        replaced(desktop, program)
        for way in ("keep", "everything"):
            without_the_game(lambda: uninstalled(desktop, program, way))
    except Refused as why:
        print(f"NOT RUN: {why}")
        return 2
    print(f"FAILED {len(bad)}" if bad else "ALL RIGHT")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
