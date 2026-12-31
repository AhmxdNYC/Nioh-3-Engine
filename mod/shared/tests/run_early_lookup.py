"""Builds and runs the early-lookup test for both pattern lookups, common/gamerva.h (C) and shared/gamerva_impl.h (C++), and the
code writer test (codepatch.h: page protection restored last first)."""
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
bad = 0
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    for src, tool in (("early_lookup_c.c", ["cc"]), ("early_lookup_cpp.cpp", ["c++", "-std=c++17"]),
                      ("codepatch_test.cpp", ["c++", "-std=c++17"])):
        exe = pathlib.Path(tmp) / (src.split(".")[0] + ".exe")
        cmd = [sys.executable, "-m", "ziglang", *tool, "-O2", "-fms-extensions", "-Xclang", "-fasync-exceptions", "-Wno-unused-function",
               str(HERE / src), "-o", str(exe), "-luser32", "-lversion"]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            print(r.stderr[-4000:])
            sys.exit("%s did not build" % src)
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120, cwd=tmp)
        print(r.stdout.strip())
        bad |= r.returncode != 0
sys.exit(1 if bad else 0)
