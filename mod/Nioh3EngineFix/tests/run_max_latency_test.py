"""Builds and runs max_latency_test.cpp ([Latency] MaxFrameLatency, src/max_latency.cpp) on made-up swapchains, and checks that the
setting is Engine Fix's alone: the overlay neither reads it nor touches a swapchain's latency. No game needed."""
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
bad = [str(p.relative_to(REPO)) for p in (REPO / "mod/overlay").rglob("*") if p.suffix in (".h", ".cpp")
       and any(w in p.read_text(encoding="utf-8", errors="replace") for w in ("MaxFrameLatency", "MaximumFrameLatency", "max_latency"))]
if bad:
    sys.exit(f"FAIL: MaxFrameLatency is Engine Fix's (src/max_latency.h), but is in {', '.join(bad)}")
setup = REPO / "tools/msvc/setup_x64.bat"
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    out = pathlib.Path(tmp)
    batch = out / "build.cmd"
    batch.write_text("@echo off\n" + (f'call "{setup}" >nul\nif errorlevel 1 exit /b 1\n' if setup.exists() else "") +
                     f'cl /nologo /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE "{HERE / "max_latency_test.cpp"}" '
                     f'/Fo"{out}\\\\" /Fe"{out / "t.exe"}"\nexit /b %errorlevel%\n')
    r = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout[-5000:] + r.stderr[-2000:] + "\nbuild failed")
    r = subprocess.run([str(out / "t.exe"), str(out / "t.ini")], capture_output=True, text=True, timeout=60)
    print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
