"""controller_features.h reads and writes EngineFix's real Nioh3EngineFix.ini from every mod (audit M3).

Builds controller_features_path_test.c into a probe DLL and a host exe, lays out fake game folders (layout 2 with EngineFix loaded,
layout 2 with EngineFix installed but off, layout 1 root .asi files, nothing installed) and runs the host as Nioh3.exe in each.
Mutation check: --old runs the same cases against the v2.0.26 header and expects the layout-2 cases to fail.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "controller_features_path_test.c")


def cc(args, out):
    cmd = [sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O1", "-Wall"] + args + [SRC, "-o", out]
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


EF2 = "Performance\\EngineFix\\Nioh3EngineFix.ini"
CASES = [
    # name, files {rel: src}, inis {rel: value}, want ini, want Saved, probes (last one saves)
    ("layout 2, EngineFix loaded: Forge's =0 reaches Training and Boss Rematch",
     ["Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\Training\\Nioh3Training.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"],
     {EF2: 0, "Mods\\BossRematch\\Nioh3EngineFix.ini": 5}, EF2, 0,
     ["Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\Training\\Nioh3Training.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"]),
    ("layout 2, EngineFix installed but not loaded",
     ["Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\Training\\Nioh3Training.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"],
     {EF2: 0}, EF2, 0, ["Mods\\Training\\Nioh3Training.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"]),
    ("layout 2, ini missing: default ON, the row creates the real file",
     ["Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"],
     {}, EF2, 1, ["Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\BossRematch\\Nioh3BossRematch.dll"]),
    ("layout 1, root .asi files",
     ["Nioh3EngineFix.asi", "Nioh3Training.asi", "Nioh3BossRematch.asi"],
     {"Nioh3EngineFix.ini": 0}, "Nioh3EngineFix.ini", 0, ["Nioh3EngineFix.asi", "Nioh3Training.asi", "Nioh3BossRematch.asi"]),
    ("no EngineFix anywhere: beside the mod (old behaviour)",
     ["Mods\\BossRematch\\Nioh3BossRematch.dll"],
     {}, "Mods\\BossRematch\\Nioh3EngineFix.ini", 1, ["Mods\\BossRematch\\Nioh3BossRematch.dll"]),
]
LAYOUT2 = {0, 1, 2}


def main():
    old = "--old" in sys.argv
    tmp = tempfile.mkdtemp(prefix="n3cf_")
    try:
        probe, host = os.path.join(tmp, "probe.dll"), os.path.join(tmp, "host.exe")
        args = ["-shared", "-DCF_PROBE"]
        if old:
            hdr = os.path.join(tmp, "old_cf.h")
            with open(hdr, "wb") as f:
                f.write(subprocess.run(["git", "show", "v2.0.26:mod/controller_features.h"], cwd=HERE, check=True,
                                       capture_output=True).stdout)
            args += ["-include", hdr, "-D_N3_OLD"]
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
        if old:
            if not LAYOUT2.issubset(fails):
                print("mutation check FAILED: the old header passed a layout-2 case")
                return 1
            print("mutation check ok: the old header fails the layout-2 cases %s" % sorted(LAYOUT2))
            return 0
        print("controller_features_path_test: %s" % ("FAILED" if fails else "all ok"))
        return 1 if fails else 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
