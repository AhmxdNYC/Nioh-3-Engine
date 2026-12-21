"""Offline test of Nioh3Weather.dll's first-boot ini migration (#204525 items 3 + 4). No game.

    py -I mod/weather/tests/migration_test.py [path\\to\\Nioh3Weather.dll]

Each case copies the built DLL into a fresh game-like folder (ROOT/Mods/Weather), writes the inis, loads the DLL in a child
process (its DllMain worker reads the inis first thing) and checks Nioh3Weather_Get plus the inis on disk afterwards.
"""
import configparser
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
DLL = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "build" / "Nioh3Weather.dll"

CHILD = r"""
import ctypes, sys, time
d = ctypes.WinDLL(sys.argv[1])
d.Nioh3Weather_Get.restype = ctypes.c_int
time.sleep(1.5)
print(d.Nioh3Weather_Get(12), d.Nioh3Weather_Get(13))
"""


def ini(path):
    c = configparser.ConfigParser(strict=False)
    c.optionxform = str
    c.read(path, encoding="utf-8")
    return c


def run_case(name, weather_ini, training_ini, root_training_ini, want_tod, want_wx, boots=1):
    with tempfile.TemporaryDirectory() as td:
        root = pathlib.Path(td)
        wdir = root / "Mods" / "Weather"
        tdir = root / "Mods" / "Training"
        wdir.mkdir(parents=True)
        tdir.mkdir(parents=True)
        shutil.copy2(DLL, wdir / "Nioh3Weather.dll")
        if weather_ini is not None:
            (wdir / "Nioh3Weather.ini").write_text(weather_ini)
        if training_ini is not None:
            (tdir / "Nioh3Training.ini").write_text(training_ini)
        if root_training_ini is not None:
            (root / "Nioh3Training.ini").write_text(root_training_ini)
        got = None
        for _ in range(boots):
            r = subprocess.run([sys.executable, "-I", "-c", CHILD, str(wdir / "Nioh3Weather.dll")], capture_output=True, text=True, timeout=60)
            got = tuple(int(x) for x in r.stdout.split())
        fails = []
        if got != (want_tod, want_wx):
            fails.append(f"Get = {got}, want {(want_tod, want_wx)}")
        w = ini(wdir / "Nioh3Weather.ini")
        if w.get("Weather", "Migrated", fallback="") != "1":
            fails.append("Nioh3Weather.ini has no Migrated=1")
        if w.getint("Weather", "Weather", fallback=-9) != want_wx or w.getint("Weather", "TimeOfDaySlot", fallback=-9) != want_tod:
            fails.append(f"Nioh3Weather.ini Weather/TimeOfDaySlot = {w.get('Weather', 'Weather', fallback=None)}/{w.get('Weather', 'TimeOfDaySlot', fallback=None)}")
        for p in (tdir / "Nioh3Training.ini", root / "Nioh3Training.ini"):
            if p.exists():
                t = ini(p)
                for k in ("TimeOfDayMin", "Weather"):
                    if t.has_option("Practice", k):
                        fails.append(f"{p.relative_to(root)} still has [Practice] {k}")
                if t.get("Practice", "FrameMeter", fallback=None) not in (None, "1"):
                    fails.append(f"{p.relative_to(root)} lost an unrelated key")
        print(("FAIL " if fails else "PASS ") + name + ("" if not fails else ": " + "; ".join(fails)))
        return not fails


def main():
    if not DLL.exists():
        sys.exit(f"missing {DLL}")
    legacy = "[Practice]\nFrameMeter=1\nTimeOfDayMin=720\nWeather=3\n"
    ok = all([
        # item 3: no Weather ini yet: take the old sky, remove it from the Training ini
        run_case("first boot, no Weather ini", None, legacy, None, 25, 3),
        # item 4: Mod Forge (IniIn=mod) wrote Stock defaults before the first boot: the old sky must still win
        run_case("Mod Forge ini written first", "[Weather]\nWeather=0\nTimeOfDaySlot=0\n", legacy, None, 25, 3),
        # layout-1 root Training ini
        run_case("root Training ini", None, None, legacy, 25, 3),
        # already migrated: the Weather ini is the truth; a stale key that came back is removed, not applied
        run_case("migrated, stale key back", "[Weather]\nWeather=1\nTimeOfDaySlot=0\nMigrated=1\n", legacy, None, 0, 1),
        # nothing saved anywhere: Stock, ini created
        run_case("fresh install", None, "[Practice]\nFrameMeter=1\n", None, 0, 0),
        # two boots: the second boot keeps the migrated values
        run_case("second boot keeps values", None, legacy, None, 25, 3, boots=2),
    ])
    print("ALL PASSED" if ok else "FAILED")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
