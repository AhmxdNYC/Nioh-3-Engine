"""Install with the real installer, uninstall with Mod Forge's uninstaller: the folder must be the same as before.
py -3 -I release/tests/test_uninstall.py. Made-up game folders only; needs dotnet."""
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_clean_install as t  # noqa: E402

LINUX_FORGE = "Nioh3-Mod-Forge-Linux.tar.gz"
PROJECT = ROOT / "launcher/forge-core-tests"


def whole(root):
    return {p.relative_to(root).as_posix(): p.read_bytes() if p.is_file() else None for p in Path(root).rglob("*")}


def linux_forge():
    """A small archive like the real one; the installer unpacks it on Linux."""
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w:gz") as tf:
        for name, data in {"linux/shrine.sh": b"#!/bin/sh\n", "linux/shrine_lib.py": b"x = 1\n"}.items():
            info = tarfile.TarInfo("Nioh3-Mod-Forge-Linux/" + name)
            info.size = len(data)
            tf.addfile(info, io.BytesIO(data))
    return out.getvalue()


class RoundTrip(t.Base):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["dotnet", "build", str(PROJECT), "--disable-build-servers", "-v", "q"], check=True, stdout=subprocess.DEVNULL)

    def setUp(self):
        super().setUp()
        self.side = self.root / "side"
        self.backups = self.side / "backups"
        self.ship(LINUX_FORGE, linux_forge())

    def ship(self, name, data):
        self.files[name] = data
        self.put(self.package, {name: data})
        (self.package / "SHA256SUMS.txt").write_text("".join(f"{hashlib.sha256(d).hexdigest()}  {n}\n" for n, d in self.files.items()))

    def uninstall(self, choice="all"):
        r = subprocess.run(["dotnet", "run", "--no-build", "--project", str(PROJECT), "--", "--uninstall", str(self.game), choice, str(self.side)],
                           capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout

    def same(self, before):
        after = whole(self.game)
        self.assertEqual({k: v for k, v in before.items() if after.get(k, "") != v}, {}, "gone or changed")
        self.assertEqual(sorted(set(after) - set(before)), [], "left behind")

    def layouts(self):
        elsewhere = self.root / "other disk" / "Mods"
        return {"classic": None, "tidy": t.e.Layout(self.game, "tidy"), "mods elsewhere": t.e.Layout(self.game, "tidy", elsewhere)}

    def test_every_layout(self):
        self.put(self.game, {"winmm.dll": t.UAL + b"second loader", "nioh3fps.ini": b"fps", "reshade-shaders/a.fx": b"fx", "package/root.rdb": b"rdb"})
        self.put(self.game, {"dinput8.dll": b"nioh3fps proxy"})
        before = whole(self.game)
        for name, layout in self.layouts().items():
            with self.subTest(name):
                self.install(layout)
                self.assertTrue((self.game / "nioh3fps.asi").is_file())
                self.assertFalse((self.game / "winmm.dll").exists())
                self.uninstall()
                self.same(before)
                self.assertFalse((self.root / "other disk" / "Mods").exists())

    def test_the_linux_mod_forge(self):
        """Unpacked as on Linux, and when the archive is broken: then only an empty folder is there."""
        before = whole(self.game)
        for name, archive in (("unpacked", linux_forge()), ("broken", b"not an archive")):
            for kind, layout in self.layouts().items():
                with self.subTest(f"{name}, {kind}"):
                    self.ship(LINUX_FORGE, archive)
                    self.install(layout)
                    engine = layout.engine if layout else self.game
                    try:
                        t.m.extract_linux_mod_forge(engine / LINUX_FORGE, engine)
                    except tarfile.TarError:
                        pass
                    self.assertEqual(any((engine / "Nioh3ModForge").iterdir()), name == "unpacked")
                    self.uninstall()
                    self.same(before)

    def test_a_loader_that_was_there_stays(self):
        self.put(self.game, {"dinput8.dll": self.files["dinput8.dll"], "other.asi": b"other"})
        before = whole(self.game)
        self.install(t.e.Layout(self.game, "tidy"))
        self.assertIn("STAYS dinput8.dll", self.uninstall())
        self.same(before)

    def test_after_an_update_and_a_clean_install(self):
        """2.0.27 (classic) with other mods around it, then Setup's clean install: our things go, theirs stay."""
        theirs = {k: v for k, v in t.STAY.items()}
        self.put(self.game, {**t.OURS, **t.DATA, **theirs, **{k: v for k, v in t.OTHERS.items() if "CoolMod" in k}, "shrine-names.json": b"{}"})
        t.c.run(self.game, None, lambda lay: self.install(lay), running=t.no, say=lambda *_: None)
        self.assertIn("STAYS dinput8.dll | the mod loader; ", self.uninstall())  # their .asi mods have no other loader
        left = t.tree(self.game)
        self.assertEqual(left.pop("dinput8.dll"), self.files["dinput8.dll"])
        for rel, data in theirs.items():
            self.assertEqual(left.pop(rel), data, rel)
        self.assertEqual(sorted(left), sorted("Nioh3Engine/" + k for k in t.OTHERS if "CoolMod" in k))


if __name__ == "__main__":
    unittest.main()
