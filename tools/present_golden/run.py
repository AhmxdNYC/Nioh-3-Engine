r"""run.py - what the Present tool and Engine Fix's clients (the overlay, the queue and frame code) do together, call by call, against the recording
the Present tool is tested with; and the overlay without the tool.

    py -I tools/present_golden/run.py             build osd_recorder.cpp (the real osd.cpp, ef_present.cpp and present.c in a fake game), compare
    py -I tools/present_golden/run.py --update    write mod/tools/present/tests/osd_sequence.txt anew

The recording is from the time when the overlay still held the hooks. A difference means that a client is called differently now. When
that was wanted: --update, then make the model clients do the same (mod/tools/present/build.bat runs present_sites_test on it).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GOLD = ROOT / "mod" / "tools" / "present" / "tests" / "osd_sequence.txt"


def lines(b: bytes) -> list:
    return b.decode("utf-8").replace("\r\n", "\n").split("\n")


def main() -> int:
    setup = ROOT / "tools" / "msvc" / "setup_x64.bat"
    pre = f'call "{setup}" >nul && ' if setup.exists() else ""
    with tempfile.TemporaryDirectory(prefix="present_golden_") as t:
        exe, out = Path(t) / "osd_recorder.exe", Path(t) / "seq.txt"
        cmd = (pre + f'cl /nologo /c /TC /std:c11 /O1 /W3 "/Fo{t}\\\\" "{HERE / "tool_tu.c"}" && cl /nologo /EHa /std:c++17 /O1 /W3 /wd4005 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE "/Fo{t}\\\\" "/Fe{exe}" '
               f'"{HERE / "osd_recorder.cpp"}" "{Path(t) / "tool_tu.obj"}" user32.lib gdi32.lib')
        r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True, errors="replace")
        if r.returncode:
            print(r.stdout[-4000:], r.stderr[-2000:])
            print("FAIL present_golden: osd_recorder.cpp did not build")
            return 1
        r = subprocess.run([str(exe), "--missing"], capture_output=True, text=True, timeout=120)
        print(r.stdout.strip())
        if r.returncode:
            print("FAIL present_golden: the overlay without a usable Present tool")
            return 1
        r = subprocess.run([str(exe), str(out)], capture_output=True, text=True, timeout=120)
        print(r.stdout.strip())
        if r.returncode:
            print(f"FAIL present_golden: the recorder ended with {r.returncode}")
            return 1
        new = out.read_bytes()
    if "--update" in sys.argv[1:]:
        GOLD.write_bytes(new)
        print(f"wrote {GOLD.relative_to(ROOT)}")
        return 0
    a, b = lines(GOLD.read_bytes()), lines(new)
    if a == b:
        print(f"present_golden: OK, {len(b) - 1} steps as recorded")
        return 0
    i = next((k for k, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    print(f"FAIL present_golden: step {i + 1}\n  recorded: {a[i] if i < len(a) else '(end)'}\n  now:      {b[i] if i < len(b) else '(end)'}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
