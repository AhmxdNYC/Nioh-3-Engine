r"""run_savelib_harness.py - native save library (savelib/savetree/savecrypt) on a SYNTHETIC save root. Not a game test.

    py -I tests/run_savelib_harness.py            -> "SAVELIB HARNESS: ALL OK"
    py -I tests/run_savelib_harness.py <root>     -> same, on a COPY of <root> (a save root holding Savedata\<17-digit id>)

Never reads or writes the installed save root: the fixture is built under build/sltest, and savelib_harness.exe copies it
again into its own %TEMP% work dir. The fixture is a valid user save made with re/scripts_re/savecrypt.py (encrypt of a
synthetic plaintext with a correct body checksum), so the harness's validate / restamp / bootstrap / backup / live-import
checks run without a real save. The native decrypt and checksum dumps are compared with the Python reference (H20).

Builds tests/savelib_harness.cpp + ../loading/savelib.cpp, savecrypt.cpp, savetree.cpp (MSVC: cl on PATH or
..\..\tools\msvc\setup_x64.bat, the build.bat flags) into build/sltest.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import pathlib
import random
import re
import shutil
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "sltest"
sys.path.insert(0, str(REPO / "re" / "scripts_re"))
import savecrypt  # noqa: E402

ACCOUNT = 76561190000000123  # 17 digits
HDR, BODY = 0x158, 0x900058
SAVED_AT = 1700000000


def synthetic_plain(seed=1234):
    """Decoded user save: RNNUSR header (account, body size, stamp, per-save keys) + versioned body + valid checksum."""
    rnd = random.Random(seed)
    p = bytearray(HDR + BODY)
    p[0:6] = b"RNNUSR"
    struct.pack_into("<Q", p, 0x10, ACCOUNT)
    struct.pack_into("<I", p, 0x1C, BODY)
    struct.pack_into("<Q", p, 0x20, SAVED_AT)
    p[0x49:0x89] = rnd.randbytes(0x40)  # c8 b8 a8 k98 (stored encrypted; any value works)
    struct.pack_into("<I", p, 0x158, 0x25111400)  # supported user-save version
    p[0x190:0x900190] = rnd.randbytes(0x900000)  # checksummed blocks
    struct.pack_into("<I", p, 0x900190, rnd.getrandbits(32))  # checksum seed
    struct.pack_into("<I", p, 0x900194, savecrypt.checksum(bytes(p)))
    return bytes(p)


def make_fixture(root: pathlib.Path):
    plain = synthetic_plain()
    blob = savecrypt.encrypt(plain)
    acct = root / "Savedata" / str(ACCOUNT)
    (acct / "SAVEDATA00").mkdir(parents=True)
    (acct / "SYSTEMSAVEDATA00").mkdir()
    (acct / "SAVEDATA00" / "SAVEDATA.BIN").write_bytes(blob)
    (acct / "SAVEDATA00" / "BACKUP.BIN").write_bytes(blob)
    (acct / "SYSTEMSAVEDATA00" / "SAVEDATA.BIN").write_bytes(b"RNNSYS" + bytes(0x200))
    return plain


def build():
    setup = REPO / "tools" / "msvc" / "setup_x64.bat"
    pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
    src = EfSrc(ROOT)
    cmd = pre + (
        'cl /nologo /O2 /MT /GS /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{t}" "{a}" "{b}" "{c}" '
        '/Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib bcrypt.lib shell32.lib'
    ).format(o=OUT, e=OUT / "savelib_harness.exe", t=ROOT / "tests" / "savelib_harness.cpp",
             a=src / "savelib.cpp", b=src / "savecrypt.cpp", c=src / "savetree.cpp")
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("compile failed")


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    build()
    root, dump = OUT / "saveroot", OUT / "dump"
    dump.mkdir()
    if len(sys.argv) > 1:
        shutil.copytree(sys.argv[1], root)  # a copy; the harness copies it once more into %TEMP%
        plain = None
    else:
        plain = make_fixture(root)
    r = subprocess.run([str(OUT / "savelib_harness.exe"), str(root), str(dump)], capture_output=True, text=True, timeout=600)
    print(r.stdout.rstrip())
    if r.stderr.strip():
        print(r.stderr.rstrip())
    ok = r.returncode == 0
    m = re.search(r"\(work dir (.+?)\)\s*$", r.stdout)
    if m and pathlib.Path(m.group(1)).name.startswith("n3savelib-"):
        shutil.rmtree(m.group(1), ignore_errors=True)  # the harness's own %TEMP% copies (fixture, library, backups)
    # H20: native crypto == Python reference
    acct = next((root / "Savedata").iterdir())
    blob = (acct / "SAVEDATA00" / "SAVEDATA.BIN").read_bytes()
    ref = savecrypt.decrypt(blob)
    if plain is not None and ref != plain:
        print("FAIL: Python decrypt of the fixture != its plaintext")
        ok = False
    if (dump / "native-decrypt.bin").read_bytes() != ref:
        print("FAIL: native decrypt != Python decrypt")
        ok = False
    want_cs = "%08x" % savecrypt.checksum(ref)
    got_cs = (dump / "native-checksum.txt").read_text().split()[0]
    if got_cs != want_cs:
        print("FAIL: native checksum %s != Python %s" % (got_cs, want_cs))
        ok = False
    restamp = (dump / "native-restamp.bin").read_bytes()
    rp = savecrypt.decrypt(restamp)
    at = struct.unpack_from("<Q", ref, 0x20)[0]
    if struct.unpack_from("<Q", rp, 0x20)[0] != at + 101 or rp[0x28:] != ref[0x28:] or rp[:0x20] != ref[:0x20]:
        print("FAIL: native restamp changed more than the stamp (or the wrong value)")
        ok = False
    print("python cross-check: decrypt, checksum %s, restamp %s" % (got_cs, "ok" if ok else "see above"))
    print("SAVELIB HARNESS: ALL OK" if ok else "SAVELIB HARNESS: FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
