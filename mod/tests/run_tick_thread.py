"""run_tick_thread.py - builds tick_thread_test.c with each mod that looks its addresses up at start (common/addr_ahead.h) and runs it, and
checks in the source that none of them gives Core a tick that does not wait for that lookup. py -I run_tick_thread.py [mod ...]"""
import os, re, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOD = HERE.parent
DISK = lambda sec, key, new, came: ["-DNO_DISK", f'-DINI_SEC="{sec}"', f'-DINI_KEY="{key}"', f'-DINI_NEW="{new}"', f"-DINI_CAME=({came})"]
MODS = {
    "playerlog/playerlog.c": DISK("Record", "PlayerLog", "0", "!g_cfg_plog && g_cfg_pclk"),
    "tokoyamiwatch/tokoyamiwatch.c": DISK("Summon", "TokoyamiLog", "0", "!g_cfg_tklog"),
    "artsproficiency/artsproficiency.c": DISK("ArtsProficiency", "Info", "0", "!g_ap_info") + ["-DTURN_ON=g_ap_info=1;g_ap_ini_info=1;IniWatchAgain(&g_ap_w);WritePrivateProfileStringA(\"ArtsProficiency\",\"Info\",\"1\",ini)"],
    "combatflow/combatflow.c": DISK("ExtraWeapons", "Enabled", "0", "!g_ew_on") + ["-DCF_HUD_STANDIN", "-DDISK_OK=2", "-DTURN_ON=g_ew_on=1;WritePrivateProfileStringA(\"ExtraWeapons\",\"Enabled\",\"1\",ini)"],
    "combatcolors/combatcolors.c": ["-DTURN_ON=WritePrivateProfileStringA(\"KiColor\",\"Preset\",\"1\",ini)"],
    "dpsmeter/dpsmeter.c": ["-DTURN_ON=g_dps_on=1"],
    "framemeter/framemeter.c": [],
    "stylemeter/stylemeter.c": ["-DTURN_ON=g_cfg_sm=1"],
    "tools/frames/frames.c": ["-DNEED_FRAMES"],
}
CC = [sys.executable, "-m", "ziglang"]


def source_check():
    bad = []
    for f in MOD.rglob("*"):
        if f.suffix not in (".c", ".cpp", ".h", ".inc") or "tests" in f.parts or "build" in f.parts:
            continue
        s = re.sub(r"//[^\n]*", "", f.read_text("utf-8", "replace"))
        if re.search(r'GrAheadStart\("', s) and re.search(r"tick_add\s*\(", re.sub(r'"[^"\n]*"', '""', s)):
            bad.append(f"{f.relative_to(MOD)}: tick_add called directly; use GrTickAdd (common/gamerva.h), or the tick searches the game code")
    return bad


def main():
    bad = source_check()
    want = [m for m in MODS if not sys.argv[1:] or any(a in m for a in sys.argv[1:])]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        for m in want:
            exe = Path(tmp) / Path(m).stem / "t.exe"
            exe.parent.mkdir()
            cmd = CC + ["cc", "-target", "x86_64-windows-gnu", "-mcx16", "-O1", "-fms-extensions", "-Xclang", "-fasync-exceptions", "-w",
                        f'-DMOD_C="{(MOD / m).as_posix()}"', "-I", str((MOD / m).parent), *MODS[m], str(HERE / "tick_thread_test.c"), "-o", str(exe), "-lgdi32", "-lmsimg32", "-lole32"]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode:
                bad.append(f"{m}: does not build\n{r.stderr[-3000:]}")
                continue
            for arg in ([], ["off"]):
                r = subprocess.run([str(exe), *arg], capture_output=True, text=True, timeout=120, cwd=exe.parent)
                print(r.stdout.strip())
                if r.returncode:
                    bad.append(f"{m} {' '.join(arg)}: exit {r.returncode} {r.stderr[-500:]}")
    print("\n".join(bad))
    print("run_tick_thread:", "FAILED" if bad else "ALL PASSED")
    return bool(bad)


if __name__ == "__main__":
    os.environ.setdefault("QG_BUILD_NOWAIT", "1")
    sys.exit(main())
