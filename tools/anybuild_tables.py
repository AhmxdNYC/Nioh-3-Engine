"""Every pattern table (mod/<x>/rvas.json) is proved against the known game builds, also the one of a mod added later:
a table that no build.bat and no test of its mod proves is run through tools/anybuild_patterns.py here.
    py -I tools/anybuild_tables.py            run them (each one skips without the game dumps)
    py -I tools/anybuild_tables.py --list     only name them"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import modlist  # noqa: E402


def proves_itself(folder, root=modlist.ROOT):
    mod = Path(root) / "mod" / folder
    read = lambda p: p.read_text(encoding="utf-8", errors="replace")
    bat = mod / "build.bat"
    return (bat.is_file() and f"--rvas mod/{folder}/rvas.json" in read(bat)) or any("rvas.json" in read(p) for p in mod.glob("tests/*.py"))


def main(argv):
    left = [d for d in modlist.rva_tables() if not proves_itself(d)]
    if "--list" in argv:
        print("\n".join(left))
        return 0
    bad = [d for d in left if subprocess.run([sys.executable, "-I", str(modlist.ROOT / "tools/anybuild_patterns.py"), "--name", d, "--rvas",
                                              f"mod/{d}/rvas.json"], cwd=modlist.ROOT).returncode]
    print(f"anybuild tables: {len(left)} run here, " + ("FAILED: " + ", ".join(bad) if bad else "OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
