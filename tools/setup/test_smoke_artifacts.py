"""Tests for the clean-folder launch gate (#187316). py -I tools/setup/test_smoke_artifacts.py"""
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile
import unittest
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import smoke_artifacts  # noqa: E402


def pyz(path, with_updater=True, payload=True):
    """A setup .pyz like build_linux.py makes, optionally missing updater.py (the v1.8.97 fault)."""
    with zipfile.ZipFile(path, "w") as z:
        z.write(HERE / "setup.py", "setup.py")
        z.writestr("__main__.py", "import sys, setup\nsys.exit(setup.main())\n")
        for name in ("install_mod.py", "engine_layout.py", "clean_install.py"):
            z.write(ROOT / "release" / name, name)
        if with_updater:
            z.write(ROOT / "tools/updater/updater.py", "updater.py")
        if payload:
            buf = Path(path).with_suffix(".payload")
            # Layout 2 (rewrite): root loader + Common/Core.dll + one module DLL in its folder.
            files = {"Nioh3Engine.asi": b"test loader", "Common/Core.dll": b"test core",
                     "Performance/EngineFix/Nioh3EngineFix.dll": b"test module"}
            with zipfile.ZipFile(buf, "w") as p:
                for name, data in files.items():
                    p.writestr(name, data)
                p.writestr("SHA256SUMS.txt", "".join(hashlib.sha256(d).hexdigest() + "  " + n + chr(10)
                                                     for n, d in files.items()))
            z.write(buf, "payload.zip")
            z.writestr("version.txt", "9.9.9")


class Gate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_good_bundle_passes(self):
        f = self.dir / "Nioh3-Setup-Linux.pyz"
        pyz(f)
        ok, line = smoke_artifacts.check(f)
        self.assertTrue(ok, line)
        self.assertIn("SELF-CHECK OK setup 9.9.9", line)
        self.assertIn("test install OK", line)

    def test_missing_updater_fails(self):
        f = self.dir / "Nioh3-Setup-Linux.pyz"
        pyz(f, with_updater=False)
        ok, line = smoke_artifacts.check(f)
        self.assertFalse(ok)
        self.assertIn("ModuleNotFoundError", line)

    def test_install_signature_mismatch_fails(self):
        # v1.8.89-v1.8.97: setup.py passed fresh_ok= to an install_mod.install() without it; --help passed, installs failed.
        f = self.dir / "Nioh3-Setup-Linux.pyz"
        pyz(f)
        old = (ROOT / "release/install_mod.py").read_text(encoding="utf-8").replace(", fresh_ok=False, layout=None)", ", layout=None)")
        with zipfile.ZipFile(f, "a") as z:
            z.writestr("install_mod.py", old)  # later entry wins on import
        ok, line = smoke_artifacts.check(f)
        self.assertFalse(ok)
        self.assertIn("fresh_ok", line)

    def test_missing_payload_fails(self):
        f = self.dir / "Nioh3-Setup-Linux.pyz"
        pyz(f, payload=False)
        ok, line = smoke_artifacts.check(f)
        self.assertFalse(ok)
        self.assertIn("payload.zip=MISSING", line)

    def test_repo_on_cwd_does_not_hide_fault(self):
        # A copy of updater.py next to the bundle's start folder must not mask the missing module.
        f = self.dir / "Nioh3-Setup-Linux.pyz"
        pyz(f, with_updater=False)
        (self.dir / "updater.py").write_bytes((ROOT / "tools/updater/updater.py").read_bytes())
        self.assertFalse(smoke_artifacts.check(f)[0])

    def test_build_linux_gates(self):
        src = self.dir / "Nioh3-9.9.9-full-install.zip"
        with zipfile.ZipFile(src, "w") as z:
            z.writestr("x", "y")
        r = subprocess.run([sys.executable, "-I", str(HERE / "build_linux.py"), str(src), str(self.dir / "o.pyz")],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)  # incomplete payload is refused before packaging


if __name__ == "__main__":
    unittest.main()
