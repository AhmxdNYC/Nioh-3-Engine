r"""controller_features_ini.h reads and saves [General] ControllerFeatures in Mods\Tools\Menu\Nioh3Menu.ini, from whichever DLL runs the code.

Builds controller_features_path_test.c into a probe DLL and a host exe, lays out fake game folders and runs the host as Nioh3.exe in each.
"""
import sys, pathlib; sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); import menu_src  # where the menu is
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "controller_features_path_test.c")


def cc(args, out):
    cmd = [sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O1", "-Wall", *menu_src.GNU] + args + [SRC, "-o", out]
    subprocess.run(cmd, check=True)


def put(root, rel, src):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    shutil.copyfile(src, p)


def ini(root, rel, val):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w") as f:
        f.write("[General]\nControllerFeatures=%d\n" % val)


MENU = "Mods\\Tools\\Menu\\Nioh3Menu.ini"
EF = "Performance\\EngineFix\\Nioh3EngineFix"
TIDY = "Nioh3Engine\\"
CASES = [
    # name, files {rel: src}, inis {rel: value}, want ini, want Saved, probes (last one saves)
    ("read by Engine Fix and by the menu's own DLL: the same file",
     [EF + ".dll", "Mods\\Tools\\Menu\\Nioh3Menu.dll"], {MENU: 0}, MENU, 0, ["Mods\\Tools\\Menu\\Nioh3Menu.dll", EF + ".dll"]),
    ("a value left in Nioh3EngineFix.ini is not read", [EF + ".dll"], {MENU: 0, EF + ".ini": 5}, MENU, 0, [EF + ".dll"]),
    ("no ini yet: on, and saving creates it", [EF + ".dll", "Mods\\Tools\\Menu\\Nioh3Menu.dll"], {}, MENU, 1, [EF + ".dll"]),
    ("everything below one folder", [TIDY + "Common\\Core.dll", TIDY + EF + ".dll"], {TIDY + MENU: 0}, TIDY + MENU, 0, [TIDY + EF + ".dll"]),
]


def main():
    tmp = tempfile.mkdtemp(prefix="n3cf_")
    try:
        probe, host = os.path.join(tmp, "probe.dll"), os.path.join(tmp, "host.exe")
        args = ["-shared", "-DCF_PROBE"]
        cc(args, probe)
        cc([], host)
        fails = []
        for i, (name, files, inis, want, saved, probes) in enumerate(CASES):
            root = os.path.join(tmp, "game%d" % i)
            for rel in files:
                put(root, rel, probe)
            for rel, v in inis.items():
                ini(root, rel, v)
            put(root, "Nioh3.exe", host)
            r = subprocess.run([os.path.join(root, "Nioh3.exe"), want, str(saved)] + probes, capture_output=True, text=True)
            ok = r.returncode == 0
            print("%-4s %s%s" % ("ok" if ok else "FAIL", name, "" if ok else "\n     " + r.stdout.strip().replace("\n", "\n     ")))
            if not ok:
                fails.append(i)
        print("controller_features_path_test: %s" % ("FAILED" if fails else "all ok"))
        return 1 if fails else 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
