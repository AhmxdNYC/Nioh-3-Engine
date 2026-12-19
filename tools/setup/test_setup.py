"""Offline tests for the Linux loader switch: py -I tools/setup/test_setup.py."""
from pathlib import Path
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parents[1] / "release"), str(HERE.parent / "updater")]
import setup  # noqa: E402

KEY = "[Software\\\\Wine\\\\DllOverrides]"  # user.reg writes key names with doubled backslashes


class LoaderSwitch(unittest.TestCase):
    def run_on(self, body):
        d = Path(tempfile.mkdtemp())
        (d / "user.reg").write_text(body, encoding="utf-8")
        self.assertTrue(setup.enable_loader(d))
        self.assertTrue(setup.enable_loader(d))  # idempotent
        return (d / "user.reg").read_text(encoding="utf-8")

    def test_existing_section(self):
        t = self.run_on(f'WINE REGISTRY Version 2\n\n{KEY} 1700000000\n#time=1d\n"d3d11"="native"\n\n[Other] 1\n"x"="y"\n')
        self.assertEqual(t.count('"dinput8"="native,builtin"'), 1)
        self.assertEqual(t.count("DllOverrides"), 1)
        self.assertIn(f'{KEY} 1700000000\n#time=1d\n"dinput8"="native,builtin"\n"d3d11"', t)

    def test_missing_section(self):
        t = self.run_on('WINE REGISTRY Version 2\n\n[Other] 1\n"x"="y"\n')
        self.assertIn(f'{KEY}\n"dinput8"="native,builtin"', t)

    def test_builtin_replaced(self):
        t = self.run_on(f'WINE REGISTRY Version 2\n\n{KEY} 1\n"dinput8"="builtin"\n')
        self.assertEqual(t.count('"dinput8"'), 1)
        self.assertIn('"dinput8"="native,builtin"', t)

    def test_no_prefix(self):
        self.assertFalse(setup.enable_loader(Path(tempfile.mkdtemp()) / "missing"))


class PayloadPaths(unittest.TestCase):
    """Layout 2: only install_mod.FILES may carry a folder part; anything else is refused before extraction."""

    def zipped(self, names):
        import io
        import zipfile
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w") as z:
            for n in names:
                z.writestr(n, b"x")
        return buf.getvalue()

    def test_unknown_folder_and_dotdot_refused(self):
        for bad in ("Mods/Other/evil.dll", "Mods/../x.dll", r"..\x.dll", ".hidden"):
            with self.assertRaisesRegex(RuntimeError, "Unexpected path"):
                setup.install_payload(self.zipped([bad]), Path("."), Path("."))

    def test_known_module_path_passes_name_check(self):
        # Passes the name check, then install refuses the fixture folders (no Nioh3.exe): not a path error.
        with tempfile.TemporaryDirectory() as t:
            g, s = Path(t) / "g", Path(t) / "s"
            g.mkdir(); s.mkdir()
            with self.assertRaises(Exception) as cm:
                setup.install_payload(self.zipped(["Mods/BossRematch/Nioh3BossRematch.dll"]), g, s)
            self.assertNotIn("Unexpected path", str(cm.exception))

class ForgeAutoOpen(unittest.TestCase):
    """Mod Forge opens on its own after a successful install (detached, game folder, never elevated)."""

    def game(self, with_forge=True):
        g = Path(tempfile.mkdtemp())
        (g / "Nioh3.exe").write_bytes(b"x")
        if with_forge:
            if setup.os.name == "nt":
                (g / "Nioh3ModForge.exe").write_bytes(b"x")
            else:
                (g / "Nioh3ModForge" / "linux").mkdir(parents=True)
                (g / "Nioh3ModForge" / "linux" / "shrine.sh").write_text("#!/bin/sh\n")
        return g

    def launch(self, g, **kw):
        calls = []
        kw.setdefault("env", {"DISPLAY": ":0"})
        kw.setdefault("as_root", False)
        kw.setdefault("shortcut", lambda t, game: None)
        ok = setup.launch_forge(g, popen=lambda a, **k: calls.append((a, k)), **kw)
        return ok, calls

    def test_normal_start_detached_in_game_folder(self):
        g = self.game()
        ok, calls = self.launch(g, elevated=False)
        self.assertTrue(ok)
        (argv, kw), = calls
        self.assertEqual(Path(kw["cwd"]), g)
        self.assertEqual(argv[-2:], ["--root", str(g)])
        if setup.os.name == "nt":
            self.assertEqual(argv[0], str(g / "Nioh3ModForge.exe"))
            self.assertTrue(kw["creationflags"] & 0x8)  # DETACHED_PROCESS
        else:
            self.assertEqual(argv[:2], ["sh", str(g / "Nioh3ModForge" / "linux" / "shrine.sh")])
            self.assertTrue(kw["start_new_session"])

    @unittest.skipUnless(setup.os.name == "nt", "Windows elevation")
    def test_elevated_goes_through_explorer(self):
        g = self.game()
        lnk = g / "open.lnk"
        ok, calls = self.launch(g, elevated=True, shortcut=lambda t, game: lnk)
        self.assertTrue(ok)
        (argv, kw), = calls
        self.assertTrue(argv[0].lower().endswith("explorer.exe"))
        self.assertEqual(argv[1], str(lnk))
        ok, calls = self.launch(g, elevated=True)  # no shortcut could be made: explorer opens the exe itself
        self.assertEqual(calls[0][0][1], str(g / "Nioh3ModForge.exe"))

    @unittest.skipUnless(setup.os.name == "nt", "Windows shortcut")
    def test_launch_shortcut_has_root_and_folder(self):
        g = Path(tempfile.mkdtemp()) / "it's Nioh3"
        g.mkdir()
        lnk = setup._launch_shortcut(g / "Nioh3ModForge.exe", g)
        if lnk is None:
            self.skipTest("WScript.Shell unavailable")
        import subprocess
        ps = ("$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%s');$s.Arguments;$s.WorkingDirectory"
              % str(lnk).replace("'", "''"))
        out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout
        self.assertIn(f'--root "{g}"', out)
        self.assertIn(str(g), out.splitlines()[-1])

    def test_failed_start_never_raises(self):
        g = self.game()
        def boom(*a, **k):
            raise OSError("denied")
        self.assertFalse(setup.launch_forge(g, popen=boom, elevated=False, env={"DISPLAY": ":0"},
                                            shortcut=None, as_root=False))

    def test_no_forge_installed(self):
        ok, calls = self.launch(self.game(with_forge=False), elevated=False)
        self.assertFalse(ok)
        self.assertEqual(calls, [])

    def test_linux_branch(self):
        """Runs the Linux path on any OS: shrine.sh with --root, new session, needs a display, never as root."""
        import os
        import types
        fake = types.SimpleNamespace(name="posix", environ=os.environ, geteuid=lambda: 1000)
        g = Path(tempfile.mkdtemp())
        sh = g / "Nioh3ModForge" / "linux" / "shrine.sh"
        sh.parent.mkdir(parents=True)
        sh.write_text("#!/bin/sh\n")
        real, setup.os = setup.os, fake
        try:
            self.assertEqual(self.launch(g, env={}), (False, []))
            self.assertEqual(self.launch(g, as_root=True), (False, []))
            ok, calls = self.launch(g, env={"WAYLAND_DISPLAY": "wayland-0"}, elevated=True)
            self.assertTrue(ok)
            (argv, kw), = calls
            self.assertEqual(argv, ["sh", str(sh), "--root", str(g)])
            self.assertTrue(kw["start_new_session"])
            self.assertEqual(Path(kw["cwd"]), g)
            self.assertNotIn("creationflags", kw)
            fake.geteuid = lambda: 0  # sudo python3 Nioh3-Setup-Linux.pyz
            self.assertFalse(setup.launch_forge(g, popen=lambda *a, **k: self.fail("started as root"),
                                                env={"DISPLAY": ":0"}))
        finally:
            setup.os = real

    def test_flags_skip_launch(self):
        seen = []
        orig_run, orig_pause = setup.run, setup.updater.pause
        setup.run = lambda *a, **k: seen.append(k["launch"])
        setup.updater.pause = lambda: None
        try:
            for argv, want in ((["--no-launch"], False), (["--silent"], False), (["--unattended"], False),
                               (["--no-pause"], False), ([], True)):
                self.assertEqual(setup.main(argv), 0)
                self.assertEqual(seen.pop(), want, argv)
        finally:
            setup.run, setup.updater.pause = orig_run, orig_pause

    def test_run_opens_forge_only_after_success(self):
        orig = setup.launch_forge, setup.install_payload, setup.updater.choose_game, setup.updater.wait_stopped
        orig_lnk = setup._create_windows_start_shortcut
        opened = []
        g = self.game()
        try:
            setup._create_windows_start_shortcut = lambda exe: None  # never touch the real Start Menu
            setup.launch_forge = lambda game: opened.append(game)
            setup.updater.choose_game = lambda d: g
            setup.updater.wait_stopped = lambda: None
            setup.install_payload = lambda *a, **k: g / "backup"
            setup.run(g, saves=g / "saves", payload=b"zip")
            self.assertEqual(opened, [g])
            setup.run(g, saves=g / "saves", payload=b"zip", launch=False)
            self.assertEqual(opened, [g])
            def fail(*a, **k):
                raise RuntimeError("install failed")
            setup.install_payload = fail
            with self.assertRaises(RuntimeError):
                setup.run(g, saves=g / "saves", payload=b"zip")
            self.assertEqual(opened, [g])
        finally:
            setup.launch_forge, setup.install_payload, setup.updater.choose_game, setup.updater.wait_stopped = orig
            setup._create_windows_start_shortcut = orig_lnk


if __name__ == "__main__":
    unittest.main()
