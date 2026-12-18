r"""test_outfit_tables.py - builds and runs tests/outfits_tables_test.cpp on the game's real item / equip-model tables.

    py -I tests/test_outfit_tables.py [GAME_DIR]

Extracts the two tables from the installed game (read only, tools/n3lfm.py) to build\outfit_items.bin /
build\outfit_equip.bin, then runs build\outfits_tables_test.exe (built by build.bat) with tests/fixtures/outfits7.tsv.
Skips (exit 0) without the game.
"""
import pathlib
import subprocess
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
GAME = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files (x86)\Steam\steamapps\common\Nioh3")
ITEMS = "/2E/D4E1DB3B337317531B772F2D5F1017CA47C8D556D94855532421522EE24A79"
EQUIP = "/E0/72A5FB67CB4D60CAFD266FC5224E99529627E6231480350D507A65C21A6062"


def main():
    if not (GAME / "archive").exists():
        print("SKIP: game not found (%s)" % GAME)
        return 0
    sys.path.insert(0, str(ROOT / "tools"))
    import n3lfm  # noqa: E402

    lfm = n3lfm.Lfm(str(GAME))
    out = MOD / "build"
    out.mkdir(exist_ok=True)
    (out / "outfit_items.bin").write_bytes(lfm.get(ITEMS))
    (out / "outfit_equip.bin").write_bytes(lfm.get(EQUIP))
    exe = out / "outfits_tables_test.exe"
    r = subprocess.run([str(exe), str(out / "outfit_items.bin"), str(out / "outfit_equip.bin"),
                        str(MOD / "tests" / "fixtures" / "outfits7.tsv"), str(MOD / "tests" / "fixtures" / "outfits8_thief2nier_alice.tsv")], capture_output=True, text=True, timeout=600)
    print(r.stdout.strip())
    if r.stderr.strip():
        print(r.stderr.strip())
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
