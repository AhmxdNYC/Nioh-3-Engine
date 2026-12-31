r"""pyshim.py - run a module build's slow, self-contained checks in parallel with the build, without changing its build.bat.

Why: in an EngineFix build (warm, one source touched, 164 s on 2026-12-20) about 127 s go to five Python checks that
build.bat runs one after another and that read only sources, rvas.json and the saved game dumps, never a build output:
test_anybuild_r292 (41 s), test_anybuild_sites (37 s), gen_rvas --check (15 s), test_r330_relocation (15 s),
check_fixed_rvas (14 s). suites.json "build_shards" names them (cwd + the exact `py` arguments build.bat uses).

How: fastrel starts every shard as its own job at the start of the run (`--run-shard`), and runs that module's build.bat with
a directory first on PATH that holds a tiny py.exe (pyshim.c) which calls this file. For any `py` call of build.bat that is not
a shard this simply runs the real py launcher with the same arguments. For a shard it returns the shard's exact output and exit
code - waiting for it when it is still running - so build.bat sees the same text and the same errorlevel at the same step as
if it had run it there, and fails or warns exactly as before. Nothing is skipped: whoever claims a shard first (the parallel job,
or the build if it gets there first) runs it; the other waits for that result.
"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

WAIT_S = 3600


def norm(p) -> str:
    return os.path.normcase(os.path.abspath(str(p)))


def claim(d: Path) -> bool:
    try:
        os.close(os.open(str(d / "claim"), os.O_CREAT | os.O_EXCL | os.O_WRONLY))
        return True
    except FileExistsError:
        return False


def run_and_record(d: Path, cmd, cwd) -> int:
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
    (d / "out.bin").write_bytes(r.stdout)
    tmp = d / "result.tmp"
    tmp.write_text(json.dumps({"rc": r.returncode}), encoding="utf-8")
    os.replace(tmp, d / "result.json")
    return r.returncode


def wait_result(d: Path) -> dict:
    t0 = time.time()
    while not (d / "result.json").is_file():
        if time.time() - t0 > WAIT_S:
            return {"rc": 1, "timeout": True}
        time.sleep(0.2)
    return json.loads((d / "result.json").read_text(encoding="utf-8"))


def find_shard(args, cwd):
    table = os.environ.get("FASTREL_SHARDS")
    if not table or not Path(table).is_file():
        return None
    for s in json.loads(Path(table).read_text(encoding="utf-8")):
        if norm(s["cwd"]) == norm(cwd) and list(s["args"]) == list(args):
            return s
    return None


def shim(args) -> int:
    real = os.environ["FASTREL_SHIM_REALPY"]
    s = find_shard(args, os.getcwd())
    if s is None:
        return subprocess.run([real, *args]).returncode
    d = Path(s["dir"])
    (d / "consumed").write_text("build.bat used this result", encoding="utf-8")
    if claim(d):  # the parallel job has not started it: run it here, like build.bat would have
        rc = run_and_record(d, [real, *args], os.getcwd())
        sys.stdout.buffer.write((d / "out.bin").read_bytes())
        sys.stdout.flush()
        return rc
    res = wait_result(d)
    if res.get("timeout"):
        sys.stderr.write(f"fastrel shard {args} gave no result in {WAIT_S} s\n")
        return 1
    sys.stdout.buffer.write((d / "out.bin").read_bytes())
    sys.stdout.flush()
    return res["rc"]


def run_shard(d: Path, cwd: str, cmd) -> int:
    """the parallel job: always exits 0 - the build that consumes the result decides pass/fail/warn, as build.bat does"""
    d.mkdir(parents=True, exist_ok=True)
    if not claim(d):
        print("the build reached this step first and ran it itself")
        return 0
    rc = run_and_record(d, cmd, cwd)
    sys.stdout.buffer.write((d / "out.bin").read_bytes())
    print(f"\n[shard exit code {rc}; handed to build.bat]")
    return 0


def unconsumed(d: Path):
    """after the run: None when build.bat used the shard's result; else the shard's own exit code (or -1 if it never ran)"""
    if (d / "consumed").is_file():
        return None
    r = d / "result.json"
    return json.loads(r.read_text(encoding="utf-8"))["rc"] if r.is_file() else -1


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--run-shard"]:
        sep = a.index("--")
        sys.exit(run_shard(Path(a[1]), a[2], a[sep + 1:]))
    sys.exit(shim(a))
