"""game_dumps.py - the game dumps that the tools' Python tests read: NIOH3_DUMPS, else \\nioh3-re on the drive of this checkout.
Same lines and rules as dump_file.h."""
import os
import pathlib
import sys

SET = os.environ.get("NIOH3_DUMPS")
FOLDER = pathlib.Path(SET or pathlib.Path(__file__).resolve().anchor + "nioh3-re")
ALL = V30101, V30002, V30001, V202 = tuple(FOLDER / d / "Nioh3.dump.exe" for d in ("exe-dlc3-30101", "exe-dlc2-30002", "exe-dlc2-day1", "exe-baseline-pre-dlc2-e22c4a63"))


def there(path):
    """True: read it. False: said that it is skipped. A dump missing in a folder that somebody set ends the test."""
    if pathlib.Path(path).is_file():
        return True
    if SET:
        sys.exit(f"FAILED: NIOH3_DUMPS is set, but {path} not found")
    print(f"SKIPPED: {path} not found", flush=True)
    return False
