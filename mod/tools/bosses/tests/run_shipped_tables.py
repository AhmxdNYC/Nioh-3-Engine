"""Every fight of the shipped boss catalogue has its arena: the catalogue's own point, or one from the Trips tool's arena list. Boss Match, Boss Rush
and Boss Practice have no table of their own. Not in build.bat: a tool's build reads no other module's files. Not a game test."""
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[2]

def shipped(tool, name):  # the source file behind a tool's table, by its ship.ini
    line = next(x for x in (MOD / "tools" / tool / "ship.ini").read_text(encoding="utf-8").splitlines() if x.startswith(name + "="))
    return MOD / line.split("=", 1)[1]


with tempfile.TemporaryDirectory() as out:
    exe = pathlib.Path(out) / "t.exe"
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-O1", "-Wall", "-Wno-nullability-completeness", str(HERE / "boss_catalog_test.cpp"), "-o", str(exe)], check=True)
    sys.exit(subprocess.run([str(exe), str(shipped("bosses", "Nioh3Bosses_catalog.tsv")), str(shipped("trips", "Nioh3Trips_arenas.tsv"))]).returncode)
