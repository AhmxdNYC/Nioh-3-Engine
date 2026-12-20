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


class SetupFolder(unittest.TestCase):
    """Nioh3-Setup.exe keeps its own files in "<its folder>/Nioh 3 Engine/" (2.0.28 user request)."""

    def test_made_once_and_reused(self):
        with tempfile.TemporaryDirectory() as t:
            dl = Path(t) / "Downloads"
            dl.mkdir()
            (dl / "other.zip").write_bytes(b"x")
            h1 = setup.setup_home(dl)
            self.assertEqual(h1, (dl / "Nioh 3 Engine").resolve())
            (h1 / "Nioh3-Setup.log").write_text("old run\n")
            h2 = setup.setup_home(dl)  # idempotent: same folder, contents kept
            self.assertEqual(h1, h2)
            self.assertEqual((h2 / "Nioh3-Setup.log").read_text(), "old run\n")
            self.assertEqual(sorted(p.name for p in dl.iterdir()), ["Nioh 3 Engine", "other.zip"])

    def test_not_in_game_folder_or_without_base(self):
        with tempfile.TemporaryDirectory() as t:
            g = Path(t)
            (g / "Nioh3.exe").write_bytes(b"x")
            self.assertIsNone(setup.setup_home(g))
            self.assertIsNone(setup.setup_home(None))
            other = g / "sub"
            other.mkdir()
            self.assertIsNone(setup.setup_home(other, game=other))
            self.assertFalse((g / "Nioh 3 Engine").exists())

    def test_file_in_the_way_is_not_touched(self):
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / "Nioh 3 Engine").write_text("player file")
            self.assertIsNone(setup.setup_home(Path(t)))
            self.assertEqual((Path(t) / "Nioh 3 Engine").read_text(), "player file")

    def test_payload_scratch_goes_into_setup_folder_and_is_removed(self):
        seen = []
        orig = setup.install_mod.install
        setup.install_mod.install = lambda tmp, *a, **k: seen.append(Path(tmp)) or Path(tmp)
        try:
            import io, zipfile
            buf = io.BytesIO()
            with zipfile.ZipFile(buf, "w") as z:
                z.writestr("dinput8.dll", b"x")
            with tempfile.TemporaryDirectory() as t:
                home = setup.setup_home(Path(t))
                setup.install_payload(buf.getvalue(), Path(t), Path(t), work=home)
                self.assertEqual(seen[0].parent, home)
                self.assertEqual(list(home.iterdir()), [])
        finally:
            setup.install_mod.install = orig

    def test_log_tee_and_cap(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t)
            (home / "Nioh3-Setup.log").write_text("x" * (setup.LOG_CAP + 1))
            log = setup.open_log(home)
            import io
            console = io.StringIO()
            tee = setup._Tee(console, log)
            tee.write("hello\n")
            log.close()
            self.assertEqual(console.getvalue(), "hello\n")
            self.assertEqual((home / "Nioh3-Setup.log").read_text(), "hello\n")  # over the cap: started fresh
            self.assertIsNone(setup.open_log(None))


def minimal_payload():
    """A tiny installable Layout-2 payload: loader + Core + one module, with its SHA256SUMS."""
    import hashlib, io, zipfile
    files = {"Nioh3Engine.asi": b"asi", "Common/Core.dll": b"core", "Mods/BossRematch/Nioh3BossRematch.dll": b"br"}
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        for n, b in files.items():
            z.writestr(n, b)
        z.writestr("SHA256SUMS.txt", "".join(f"{hashlib.sha256(b).hexdigest()}  {n}\n" for n, b in files.items()))
    return buf.getvalue()


class SelfCheckSetupFolder(unittest.TestCase):
    def test_self_check_exercises_setup_folder(self):
        payload = minimal_payload()
        orig = setup.bundled
        setup.bundled = lambda n: {"version.txt": b"9.9.9", "payload.zip": payload}.get(n)
        try:
            self.assertEqual(setup.self_check(), 0)
        finally:
            setup.bundled = orig


if __name__ == "__main__":
    unittest.main()
