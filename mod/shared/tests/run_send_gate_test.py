"""Builds send_gate_test and runs it under its own name and as Nioh3.exe; then checks that every sender asks the gate. No connection."""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[1]
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    exe = pathlib.Path(tmp) / "send_gate_test.exe"
    r = subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-O2", str(HERE / "send_gate_test.cpp"), "-o", str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit("send_gate_test did not build\n" + r.stderr[-4000:])
    game = pathlib.Path(tmp) / "Nioh3.exe"
    shutil.copyfile(exe, game)
    for e in (exe, game):
        r = subprocess.run([str(e)], capture_output=True, text=True, timeout=60)
        print(e.name, r.stdout.strip())
        if r.returncode:
            sys.exit(1)
seen, bad = 0, []
for f in sorted(MOD.rglob("*")):
    if f.suffix not in (".c", ".cpp", ".h") or {"tests", "build"} & set(f.relative_to(MOD).parts):
        continue
    text = f.read_text(encoding="utf-8", errors="replace")
    connects = len(re.findall(r"\bWinHttpConnect\s*\(", text))
    if connects:
        seen += 1
        if len(re.findall(r"send_gate::SendAllowed\(", text)) < connects:
            bad.append(str(f.relative_to(MOD)))
if bad or seen < 3:
    sys.exit(f"connects without asking send_gate::SendAllowed first: {bad} ({seen} senders found)")
print(f"{seen} senders, each asks the gate")
