"""Cross-check: the C log tags (mod/common/n3logtag.h) give a line the same level and area that the report parser
(launcher/shrine/linux/report_index.py: keyword_level + area_of over area_rules.py) gives the same untagged text.

usage: py -I n3logtag_xcheck.py <n3logtag_test.exe> [<dir with report_index.py>]
Without report_index.py (branch without the report index yet) it prints SKIP and exits 0. EngineFix's extra module-region
words (n3lt_enginefix_words) are a deliberate refinement and are not checked here.
"""
import glob
import os
import re
import subprocess
import sys

CORPUS = {
    "training": [
        "STYLE ACT 12 rank B", "DPS 1200 over 3.0 s", "BossRush: stage 3 of 12", "TOKOYAMI enter boss=Yasha in 1 realm 2",
        "KIBRK boss 1", "SKIN: body mask 31 set", "MENU: close requested", "HOLDPRESS #8 in6 other b2 113ms",
        "InvLog slot 3", "hooks: 12 found, failed 0, errors=0, skipped: 0", "done, 0 errors, no failures", "x: failed 0x12",
        "x: 3 failed", "x: error 5", "x: pattern not found", "x: can't open", "x: couldn't open", "x: timed out", "x: timeout",
        "the game crashed", "EXCEPTION_ACCESS_VIOLATION at 7FF6", "unhandled exception in x", "0xC0000005 at x",
        "STALL: #1 no frame", "FileLinger: on", "stats/s TSQ: 1", "stats/s VRR: 2", "stats FPW: 3", "stats x", "fps 60",
        "frame gen on", "streaming slow", "pop-in after warp", "old Nioh3Training.asi found", "please delete it",
        "Nioh3-old-asi-backup made", "INSTALL: x incomplete", "UPDATECHECK: v2.0.28", "Loader: x", "manifest x skipped",
        "FormKey seal spawn hit", "Form x", "RUSHKI colour", "SoulCoreForms=1", "OSD on", "Look: preset", "PAD3 x", "TAB 2",
        "PSO boot", "PJ: x", "PL: y", "loading 3", "LOAD x", "BOOT x", "AutoContinueLoad x", "Practice x", "ACTLOG boss 1",
        "x mismatch y", "stale cache", "missing file", "refused", "dropped 3 lines", "drops=0", "unresolved x",
        "unsupported y", "incomplete z", "cannot w", "Inflate x", "zinflate y", "P12 x", "PFG y", "P12a z", "  FileLinger: lead",
        "[x] y", "", "hello", "LOOK x", "Rematch y", "JUMPSCARE z", "GPUOPT a", "VFX b", "CBU c", "TRAINING d",
        "a fatal thing", "init faulted", "nioh3_plugin_initialize false x", "load failed, error 126", "0 crashes", "no crash",
        "crash=0", "errors: 0", "error 0.5", "error 05",
        # report-ai 42e154d61: counters, counter tags and table headers are info
        "misses: 0.0", "failed 0.0 x", "failed 0.05", "0 lookup misses", "0 game error lines", "no x y z missing", "0 a b c d failed",
        "error lines 18/19", "x error line", "x errors lines", "a or missing b", "key (missing = 3)", "missing key ini", "missing keyboard",
        "0.0 errors", "x.0 errors", "no.0 errors", "stats/s GF: skipped 2", "statsX failed", "CLOCK failed", "VFX error 3",
        "DXB missing", "PCM timed out", "heartbeat stale", "heartbeatx stale", "unhandled exception in x", "load failed on one",
        "load failed", "skipped / missing / failed", "Skipped / missing / failed", "  skipped missing failed  ", "a b c failed",
        # report-ai 3dee1edcf: CRASHREPORT: / CRASHUPLOAD: status lines
        "CRASHREPORT: wrote Nioh3EngineFix-crash.txt", "CRASHUPLOAD: armed (crash = upload)", "CRASHUPLOAD: send failed",
        "CRASHREPORT: write error 5 (crash)", "CRASHREPORT: errors 2 crash", "CRASHREPORT: Failed crash", "CRASHREPORT: unfailing crash",
        "CRASHREPORT: x_failed crash", "CRASHREPORT: x-failed crash", "CRASHREPORT:fail", "CRASHREPORT crash", " CRASHREPORT: crash",
        "x CRASHREPORT: wrote crash.txt",
        "0.5 errors", "0.5 error", "10 errors", "no errors", "No Errors", "nothing missing",
    ],
    "jumpscare": ["hello", "x failed", "JUMPSCARE on", "MENU x"],
    "bossrematch": ["hello", "FormHide=4 begin player=1", "core 92E03 use", "x missing"],
    "stylemeter": ["hello", "STYLE x"],
    "colorfilters": ["hello"],
    "weather": ["hello", "stats/s x"],
    "loader": ["Loader: done: 5 of 9 modules loaded", "Loader: Weather load failed, error 126", "Loader: x off ([Mods] x=0)"],
}
# frozen: the mod table n3logtag.h had. A new mod is not added here.
AREA_BEFORE = {
    "streaming": "stream", "framepacing": "fps", "fpsshaders": "fps", "stylemeter": "meters", "dpsmeter": "meters", "framemeter": "meters",
    "bossrematch": "rush", "bossrush": "rush", "carnage": "rush", "bossinsert": "rush", "jumpscare": "rush", "soulcores": "rush",
    "training": "training", "playerlog": "training", "tokoyamiwatch": "training", "artsproficiency": "training",
    "extraweapons": "training", "colorfilters": "outfit", "weather": "core", "enginefix": "core", "camki": "core", "camkiprobe": "core",
    "enemyai": "core", "diagnostics": "core", "bosses": "core", "combat": "core", "frames": "core", "trips": "core", "present": "core",
    "pso": "core", "ktgl": "core", "gamestate": "core", "core": "core",
}


def _manifests():
    """log name (Name= and Dll= without "Nioh3", lower case) -> the module's manifest.ini"""
    out = {}
    mod = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    for path in glob.glob(os.path.join(mod, "*", "manifest.ini")) + glob.glob(os.path.join(mod, "tools", "*", "manifest.ini")):
        with open(path, encoding="utf-8-sig") as f:
            text = f.read()
        for key in ("Name", r"Dll"):
            name = re.search(rf"^{key}=(.+?)(?:\.dll)?\s*$", text, re.M | re.I)[1].lower()
            out[name[5:] if name.startswith("nioh3") else name] = path
    return out


MANIFEST = _manifests()
LV = {"err": "E", "warn": "W", "info": "I", "dbg": "I"}


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    exe = sys.argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    cand = [sys.argv[2]] if len(sys.argv) > 2 else []
    cand.append(os.path.join(here, "..", "..", "..", "launcher", "shrine", "linux"))
    ri = None
    for d in cand:
        if os.path.isfile(os.path.join(d, "report_index.py")) and os.path.isfile(os.path.join(d, "area_rules.py")):
            sys.path.insert(0, os.path.abspath(d))
            import report_index as ri  # noqa: E402
            break
    if ri is None:
        print("n3logtag_xcheck: SKIP (no launcher/shrine/linux/report_index.py on this branch)")
        return 0
    import area_rules
    bad = 0
    total = 0
    # every module's untagged lines keep the area they had when the C header listed the mods; the area now comes from the manifests
    for mod, want in {**AREA_BEFORE, **area_rules.OTHER_MOD_AREA}.items():
        cmd = [exe, "--classify", mod] + ([MANIFEST[mod]] if mod in MANIFEST else [])
        got = subprocess.run(cmd, input="hello\n", capture_output=True, text=True, check=True).stdout.split()
        total += 1
        if got != ["info", want] or ri.area_of(mod, "hello") != want:
            bad += 1
            print(f"DIFF [{mod}] default area: C {got}, report_index {ri.area_of(mod, 'hello')}, want {want}")
    for mod, lines in CORPUS.items():
        out = subprocess.run([exe, "--classify", mod] + ([MANIFEST[mod]] if mod in MANIFEST else []), input="\n".join(lines) + "\n", capture_output=True, text=True,
                             check=True).stdout.splitlines()
        assert len(out) == len(lines), (mod, len(out), len(lines))
        for text, got in zip(lines, out):
            lv, area = got.split(" ")
            want_lv = ri.keyword_level(text.strip())
            want_area = ri.area_of(mod, text)
            total += 1
            if LV[lv] != want_lv or area != want_area:
                bad += 1
                print(f"DIFF [{mod}] {text!r}: C {LV[lv]} {area}, report_index {want_lv} {want_area}")
    if bad:
        print(f"n3logtag_xcheck: {bad} of {total} lines differ")
        return 1
    print(f"n3logtag_xcheck: ok ({total} lines agree with report_index.py)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
