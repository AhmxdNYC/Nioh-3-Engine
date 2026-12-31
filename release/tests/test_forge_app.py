"""The switch between the old Mod Forge and the new one (release/forge_app.py), with made-up programs: nothing is built here."""
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import types
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[2]
for folder in ("release", "tools/setup", "tools/fastrel", "tools/updater"):
    sys.path.insert(0, str(ROOT / folder))
import forge_app  # noqa: E402
import full_install_zip  # noqa: E402
import install_mod  # noqa: E402

VERSION = forge_app.version()
EXE = b"MZ new " + VERSION.encode("utf-16-le") + b" exe"
ELF = b"\x7fELF new linux"


def find_sh():
    """Git for Windows' bin\\sh.exe puts its own folders in front of PATH, so a stand-in program there is never found. The shell it starts does not."""
    sh = shutil.which("sh")
    real = Path(sh).parent.parent / "usr" / "bin" / "sh.exe" if sh and os.name == "nt" else None
    return str(real) if real and real.is_file() else sh


SH = find_sh()


def made_up_publish(rid, out, ver):
    name, data = {"win-x64": ("ForgeApp.exe", EXE), "linux-x64": ("ForgeApp", ELF)}[rid]
    (out / name).write_bytes(data)


def zip_2_0_28_takes(assets):
    """The asset that "Update Mods" of the released Mod Forge 2.0.28 downloads: launcher/shrine/UpdateCheck.cs of that version, ParseReleaseJson."""
    best, got = 0, None
    for name in assets:
        n = name.lower()
        if not n.endswith(".zip") or "source" in n or "forge" in n:
            continue
        rank = (3 if "full-install" in n else 2 if "-win.zip" in n else 1 if not any(w in n for w in ("linux", "combined", "setup")) else 0)
        if rank > best:
            best, got = rank, name
    return got


def archive(files):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as tf:
        for name, data in files.items():
            info = tarfile.TarInfo("Nioh3-Mod-Forge-Linux/" + name)
            info.size = len(data)
            tf.addfile(info, io.BytesIO(data))
    return buf.getvalue()


OLD_TAR = archive({"linux/shrine.sh": b"old starter"})
NEW_OLD_TAR = archive({"linux/shrine.sh": b"new starter of the old app"})


class ForgeAppTests(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.addCleanup(self.td.cleanup)
        self.tmp = Path(self.td.name)
        source = self.tmp / "forge-app"
        (source / "app").mkdir(parents=True)
        (source / "app" / "Forge.App.csproj").write_text("<Project/>")
        for p in (mock.patch.object(forge_app, "OUT", self.tmp / "out"), mock.patch.object(forge_app, "SOURCE", source)):
            p.start()
            self.addCleanup(p.stop)

    def use(self, app):
        p = mock.patch.dict(os.environ, {"N3_FORGE_APP": app})
        p.start()
        self.addCleanup(p.stop)

    def test_the_new_app_ships(self):
        with mock.patch.dict(os.environ):
            os.environ.pop("N3_FORGE_APP", None)
            self.assertEqual(forge_app.APP, "new")
            self.assertTrue(forge_app.new() and not forge_app.tried())
            self.assertEqual(forge_app.windows_exe(), forge_app.OUT / "Nioh3ModForge.exe")
        self.use("old")
        self.assertEqual(forge_app.windows_exe(), ROOT / "launcher/shrine/out/Nioh3ModForge.exe")
        with tarfile.open(fileobj=io.BytesIO(full_install_zip.build_linux_mod_forge_tarball())) as tf:
            self.assertIn("Nioh3-Mod-Forge-Linux/linux/shrine_tk.py", tf.getnames())
            self.assertNotIn("Nioh3-Mod-Forge-Linux/Nioh3ModForge-Linux", tf.getnames())
        self.assertTrue(forge_app.tried() and not forge_app.new())
        self.use("newer")
        with self.assertRaises(SystemExit):
            forge_app.new()

    def test_build_gives_the_names_the_app_updates_itself_by(self):
        self.use("new")
        forge_app.build(made_up_publish)
        self.assertEqual({p.name for p in forge_app.OUT.iterdir()}, {"Nioh3ModForge.exe", "Nioh3ModForge-Linux", "build.json"})
        self.assertEqual(forge_app.windows_exe().read_bytes(), EXE)
        source = (ROOT / "launcher/forge-core/SelfUpdate.cs").read_text(encoding="utf-8-sig") if (ROOT / "launcher/forge-core/SelfUpdate.cs").is_file() else ""
        for name in (forge_app.WINDOWS, forge_app.LINUX):
            self.assertIn(f'"{name}"', source)
        self.assertEqual(json.loads((forge_app.OUT / "build.json").read_text())["version"], VERSION)

    def test_a_file_that_is_not_from_this_build_is_refused(self):
        self.use("new")
        with self.assertRaisesRegex(SystemExit, "not from a build"):
            forge_app.built(forge_app.LINUX)
        forge_app.build(made_up_publish)
        self.assertEqual(forge_app.built(forge_app.LINUX).read_bytes(), ELF)
        (forge_app.OUT / forge_app.LINUX).write_bytes(ELF + b"!")
        with self.assertRaisesRegex(SystemExit, "not from a build"):
            forge_app.tarball()
        forge_app.build(made_up_publish)
        with mock.patch.object(forge_app, "version", lambda: "9.9.9"), self.assertRaisesRegex(SystemExit, "9.9.9"):
            forge_app.built(forge_app.WINDOWS)

    def test_build_refuses_wrong_large_or_more_files(self):
        self.use("new")

        def publish(rid, out, ver, more=False):
            (out / ("ForgeApp.exe" if rid == "win-x64" else "ForgeApp")).write_bytes(EXE)
            if more:
                (out / "libSkia.dll").write_bytes(b"x")
        with self.assertRaisesRegex(SystemExit, "no Linux program"):
            forge_app.build(publish)
        with self.assertRaisesRegex(SystemExit, "libSkia"):
            forge_app.build(lambda *a: publish(*a, more=True))
        with mock.patch.object(forge_app, "LARGEST", 5), self.assertRaisesRegex(SystemExit, "Nioh3Updater takes no file over"):
            forge_app.build(made_up_publish)
        import updater
        self.assertEqual(forge_app.LARGEST, updater.MAX_FILE)
        shutil.rmtree(forge_app.SOURCE)
        with self.assertRaisesRegex(SystemExit, "not in this tree"):
            forge_app.build(made_up_publish)

    def installed(self):
        """The new tarball as the installer unpacks it, over an old install."""
        forge_app.build(made_up_publish)
        game = self.tmp / "game folder"
        (game / "Nioh3ModForge" / "linux").mkdir(parents=True, exist_ok=True)
        (game / "Nioh3ModForge" / "linux" / "shrine.sh").write_text("old")
        tgz = self.tmp / "linux.tar.gz"
        tgz.write_bytes(full_install_zip.build_linux_mod_forge_tarball())
        return game, install_mod.extract_linux_mod_forge(tgz, game)

    def test_install_and_setup_start_the_new_app_through_the_old_path(self):
        self.use("new")
        game, folder = self.installed()
        self.assertEqual((folder / "Nioh3ModForge-Linux").read_bytes(), ELF)
        self.assertFalse(list(folder.rglob("*.part")))
        if os.name != "nt":
            self.assertTrue((folder / "Nioh3ModForge-Linux").stat().st_mode & 0o111)
        script = folder / "linux" / "shrine.sh"
        self.assertIn("Nioh3ModForge-Linux", script.read_text(encoding="utf-8"))
        self.assertNotIn(b"\r", script.read_bytes())
        import setup
        with mock.patch.object(setup.os, "name", "posix"), mock.patch.object(setup, "Path", type(game)), \
                mock.patch.object(setup.engine_layout, "detect", lambda g: mock.Mock(engine=game)):
            self.assertEqual(setup.forge_target(game), script)
            argv, _ = setup.forge_command(game)
        self.assertEqual(argv, ["sh", str(script), "--root", str(game)])

    @unittest.skipUnless(SH, "no sh here")
    def test_the_starter(self):
        self.use("new")
        game, folder = self.installed()
        app, script = folder / "Nioh3ModForge-Linux", str(folder / "linux" / "shrine.sh")

        def run(*words):
            env = dict(os.environ, PATH=str(Path(SH).parent))
            return subprocess.run([SH, script, *words], capture_output=True, text=True, stdin=subprocess.DEVNULL, env=env, timeout=30)
        app.write_bytes(b'#!/bin/sh\nfor w in "$@"; do echo "[$w]"; done\nexit 7\n')
        got = run("--root", "a b", "--", "-odd name.zip")
        self.assertEqual((got.returncode, got.stdout.split("\n")[:-1]), (7, ["[--root]", "[a b]", "[--]", "[-odd name.zip]"]))
        for words in ((), ("--",)):  # launch options of before have no "--", and without it the app does not see the command
            got = run("--launch-game", *words, "game", "x y", "--", "z")
            self.assertEqual(got.stdout.split("\n")[:7], ["[--launch-game]", "[--]", "[game]", "[x y]", "[--]", "[z]", ""])
        self.assertEqual(run("--launch-game", "--root", "a b", "--", "game").stdout.split("\n")[:5], ["[--launch-game]", "[--root]", "[a b]", "[--]", "[game]"])
        app.unlink()
        got = run()
        self.assertEqual(got.returncode, 1)
        self.assertIn("Run Nioh3-Setup-Linux.pyz again", got.stderr)

    @unittest.skipUnless(SH, "no sh here")
    def test_the_game_starts_once_also_when_mod_forge_breaks(self):
        """The app is made up: it starts the game or not, and ends with a code. The game writes a line and ends with its own."""
        self.use("new")
        _, folder = self.installed()
        app, script = folder / "Nioh3ModForge-Linux", folder / "linux" / "shrine.sh"
        log, runtime = self.tmp / "log.txt", self.tmp / "run"
        runtime.mkdir()
        game = [SH, "-c", 'echo "game: $1" >> "$2"; exit "$3"', "x", "a b", log.as_posix()]
        starts = b'#!/bin/sh\nshift 2\n%s\n"$@"\nexit $?\n'
        removes = starts % b'rm -f "$N3_FORGE_WAITING"; unset N3_FORGE_WAITING'

        def run(program, game_code, *words, start=script, **more):
            log.write_text("")
            if program is None:
                app.unlink(missing_ok=True)
            else:
                app.write_bytes(program)
                app.chmod(0o755)
            env = {**os.environ, "PATH": str(Path(SH).parent), "XDG_RUNTIME_DIR": runtime.as_posix(), **more}
            got = subprocess.run([SH, str(start), "--launch-game", *words, *game, str(game_code)], capture_output=True, text=True, stdin=subprocess.DEVNULL, env=env, timeout=30)
            self.assertEqual(list(runtime.iterdir()), [], "nothing is left behind")
            return got.returncode, log.read_text().splitlines()
        once = ["game: a b"]
        for words in ((), ("--",), ("--root", "a b", "--")):
            self.assertEqual(run(None, 3, *words), (3, once), "the app is missing")
            for code in (1, 2, 134, 139, 159):  # what the app ended with before it started the game
                self.assertEqual(run(b"#!/bin/sh\nexit %d\n" % code, 3, *words), (3, once), code)
        for code in (0, 1, 126, 127, 134, 139, 159):  # what the game ended with: a game that crashed is not started again
            self.assertEqual(run(removes, code), (code, once), code)
        for code in (0, 130, 143):  # asked to end, or nothing went wrong
            self.assertEqual(run(b"#!/bin/sh\nexit %d\n" % code, 3), (code, []), code)
        # No file can be made: never twice, so only an app that surely never ran is replaced.
        (self.tmp / "no mktemp").mkdir()
        fake = self.tmp / "no mktemp" / "mktemp"
        fake.write_bytes(b"#!/bin/sh\nexit 1\n")
        fake.chmod(0o755)
        both = os.pathsep.join((str(fake.parent), str(Path(SH).parent)))
        self.assertEqual(run(starts % b":", 139, **{"PATH": both}), (139, once))
        self.assertEqual(run(None, 3, **{"PATH": both}), (3, once))

    @unittest.skipUnless(SH, "no sh here")
    def test_the_starter_through_a_link(self):
        self.use("new")
        _, folder = self.installed()
        (folder / "Nioh3ModForge-Linux").write_bytes(b"#!/bin/sh\nexit 7\n")
        link = self.tmp / "other" / "forge"
        link.parent.mkdir()
        try:
            link.symlink_to(folder / "linux" / "shrine.sh")
        except OSError:
            self.skipTest("this user may not make links")
        got = subprocess.run([SH, str(link)], capture_output=True, text=True, stdin=subprocess.DEVNULL, env=dict(os.environ, PATH=str(Path(SH).parent)), timeout=30)
        self.assertEqual((got.returncode, got.stderr), (7, ""))

    def test_pack_mod_forge(self):
        import pack_mod_forge
        self.use("new")
        with mock.patch.object(forge_app, "publish", made_up_publish), mock.patch.object(forge_app.build, "__defaults__", (made_up_publish,)):
            self.assertEqual(pack_mod_forge.main(["--out", str(self.tmp / "flat"), "--skip-verify"]), 0)
        sums = (self.tmp / "flat" / "SHA256SUMS.txt").read_text()
        self.assertEqual({line.split()[1] for line in sums.splitlines()}, {"Nioh3ModForge.exe", "Nioh3ModForge-Linux", "Nioh3-Mod-Forge-Linux.tar.gz"})

    def test_release_plan_and_publish_guards(self):
        import release
        plan = {"linux": "rebuild", "why_linux": "changed"}
        self.use("new")
        self.assertEqual(release.linux_mode(plan, None, False, True), "new", "no Linux CI for the new app")
        run = types.SimpleNamespace(work=str(self.tmp / "work"), prev_version="1.0.0", base=None, bench=False, publish=True)
        self.use("old")
        with self.assertRaisesRegex(SystemExit, "only for trials"):
            release.run(run)
        with self.assertRaisesRegex(SystemExit, "must be rebuilt"):
            release.linux_mode(plan, None, False, True)

    def stage(self, prev_extra=(), linux="new", prev_tar=True):
        """package.stage on a made-up previous release of one flat file, the Windows exe and the tarball."""
        import package
        prev, out = self.tmp / "prev", self.tmp / "staged"
        shutil.rmtree(prev, ignore_errors=True)
        prev.mkdir()
        names = {"readme.bin": b"r", "Nioh3ModForge.exe": b"MZ old", "Nioh3-Mod-Forge-Linux.tar.gz": OLD_TAR, **dict(prev_extra)}
        for kind in ("combined", "full-install"):
            data = {"Nioh3ModForge.exe": b"MZ old", "Nioh3Engine.asi": b"asi", "Common/Core.dll": b"core", "INSTALL.txt": b"was"}
            if kind == "full-install":
                data["FIRST_TIME_INSTALL.md"] = b"was"
            if prev_tar:
                data["Nioh3-Mod-Forge-Linux.tar.gz"] = OLD_TAR
            path = prev / f"Nioh3-1.0.0-{kind}.zip"
            with zipfile.ZipFile(path, "w") as z:
                for n, d in data.items():
                    z.writestr(n, d)
                z.writestr("SHA256SUMS.txt", "".join(f"{package.sha(d)}  {n}\n" for n, d in data.items()))
            names[path.name] = path.read_bytes()
        for n, d in names.items():
            (prev / n).write_bytes(d)
        (prev / "SHA256SUMS.txt").write_text("".join(f"{package.sha(d)}  {n}\n" for n, d in names.items()))
        tgz = self.tmp / "t.tar.gz"
        if linux in ("new", "old"):
            tgz.write_bytes(forge_app.tarball() if linux == "new" else NEW_OLD_TAR)
            linux = str(tgz)
        import mod_packages
        layout = package.load_layout()
        layout.SOURCES = {}
        with mock.patch.object(package, "load_layout", lambda: layout), mock.patch.object(package, "layout_delta", lambda *a: ({}, set())), \
                mock.patch.object(package, "audit", lambda *a: None), \
                mock.patch.object(mod_packages, "build_from_zip", lambda *a, **kw: {"rebuilt": [], "reused": []}), \
                mock.patch.object(mod_packages, "check_dir", lambda *a, **kw: []):
            package.stage(prev, "1.0.0", VERSION, out, set(), forge_app.windows_exe(), linux, log=lambda t: None, setups=False)
        return out, package.read_sums((out / "SHA256SUMS.txt").read_text())

    def read(self, path):
        with zipfile.ZipFile(path) as z:
            self.assertIsNone(z.testzip())
            return {n: z.read(n) for n in z.namelist()}

    def test_with_the_old_app_the_zips_stay_as_they_are(self):
        self.use("old")
        exe = self.tmp / "old.exe"
        exe.write_bytes(EXE)
        import full_install_zip as fiz
        for prev_tar in (True, False):  # False: back from the new app
            with mock.patch.object(forge_app, "windows_exe", lambda: exe):
                out, sums = self.stage({"Nioh3-1.0.0-linux.zip": b"x", "Nioh3ModForge-Linux": b"x"}.items() if not prev_tar else (), "old", prev_tar)
            for kind in ("combined", "manual-setup"):
                z = self.read(out / f"Nioh3-{VERSION}-{kind}.zip")
                self.assertEqual((z["Nioh3ModForge.exe"], z[forge_app.TARBALL]), (EXE, NEW_OLD_TAR))
                self.assertEqual(z["INSTALL.txt"].decode(), fiz.INSTALL_TXT)
            self.assertEqual(z["FIRST_TIME_INSTALL.md"], (ROOT / "release/FIRST_TIME_INSTALL.md").read_bytes().replace(b"\r\n", b"\n"))
            self.assertFalse([p.name for p in out.iterdir() if "linux.zip" in p.name or p.name == forge_app.LINUX])
            self.assertFalse([n for n in sums if "linux.zip" in n or n == forge_app.LINUX])

    def test_the_old_name_is_only_read_from_older_releases(self):
        self.assertEqual(forge_app.released_manual_zip(self.tmp, "2.0.30").name, "Nioh3-2.0.30-manual-setup.zip")
        for name in ("full-install", "manual-setup"):
            (self.tmp / f"Nioh3-2.0.30-{name}.zip").write_bytes(b"x")
            self.assertEqual(forge_app.released_manual_zip(self.tmp, "2.0.30").name, f"Nioh3-2.0.30-{name}.zip")
        names = [f"Nioh3-2.0.31-{k}.zip" for k in ("full-install", "manual-setup", "combined", "linux", "win", "extra")] + ["Nioh3-Setup.exe", "source.zip"]
        self.assertEqual(forge_app.old_forge_would_take(names), [n for n in names if zip_2_0_28_takes([n])])
        self.assertEqual(len(forge_app.old_forge_would_take(names)), 3)

    def test_a_zip_for_the_wrong_system_is_refused(self):
        path = self.tmp / forge_app.manual_zip("9.9.9")
        linux = self.tmp / forge_app.linux_zip("9.9.9")
        for p in (path, linux):
            p.write_bytes(b"x")
        both = {forge_app.WINDOWS, forge_app.TARBALL}
        self.use("old")
        self.assertEqual(forge_app.zip_problems(path, both), [])
        self.use("new")
        self.assertEqual(forge_app.zip_problems(path, {forge_app.WINDOWS}), [])
        self.assertEqual(forge_app.zip_problems(linux, {forge_app.TARBALL}), [])
        self.assertEqual(len(forge_app.zip_problems(path, both)), 1)
        self.assertEqual(len(forge_app.zip_problems(linux, {forge_app.WINDOWS})), 2)
        for name in forge_app.TEXTS:  # the places it changes are still in the texts
            self.assertIn(b"-linux.zip", forge_app.text(name, (ROOT / "release" / name).read_bytes()))

    def test_the_new_app_takes_the_old_ones_files_away_and_nothing_else(self):
        self.use("new")
        old = {name.split("/", 1)[1]: path.read_bytes() for path, name in full_install_zip.old_linux_files()}
        self.assertGreater(len([n for n in old if n.endswith(".py")]), 15)
        starter = self.tmp / "starter"
        shutil.copytree(forge_app.STARTER, starter)
        with mock.patch.object(forge_app, "STARTER", starter):
            release = archive({"linux/shrine_tk.py": b"of an old release", "linux/nioh3-mod-forge": b"\x7fELF", "linux/shrine.sh": b"s"})
            self.assertEqual([n for _, n in forge_app.unrecorded(release)], ["linux/nioh3-mod-forge", "linux/shrine_tk.py"])
            with self.assertRaisesRegex(SystemExit, "forge_app.py record"):
                forge_app.build(made_up_publish)
                self.stage({forge_app.TARBALL: release}.items())
            self.assertEqual(forge_app.record(release), 2)
            self.assertEqual((forge_app.record(release), forge_app.unrecorded(release)), (0, []))
            self.assertGreater(len(forge_app.recorded()), 80, "those of before stay")
            game = self.tmp / "game folder"
            folder = game / "Nioh3ModForge"
            mine = {"linux/my notes.txt": b"mine", "linux/shrine_web.py": b"changed by the player", "own.py": old["linux/shrine_tk.py"], "linux/sub/shrine_lib.py": b"x"}
            for name, data in {**old, **mine, "linux/shrine_tk.py": b"of an old release", "linux/nioh3-mod-forge": b"\x7fELF"}.items():
                (folder / name).parent.mkdir(parents=True, exist_ok=True)
                (folder / name).write_bytes(data)
            self.installed()
            left = {p.relative_to(folder).as_posix(): p.read_bytes() for p in folder.rglob("*") if p.is_file()}
            self.assertEqual({n: d for n, d in left.items() if n not in forge_app.OURS}, {**mine, "Nioh3ModForge-Linux": ELF})
            self.assertEqual(set(left) & set(forge_app.OURS), set(forge_app.OURS))
        self.assertEqual(forge_app.unrecorded(forge_app.tarball()), [], "one of the new app")
        # the archive of the old app takes nothing away
        self.use("old")
        (folder / "linux" / "shrine_gone.py").write_bytes(b"x")
        tgz = self.tmp / "old.tar.gz"
        tgz.write_bytes(full_install_zip.build_linux_mod_forge_tarball())
        install_mod.extract_linux_mod_forge(tgz, game)
        self.assertTrue((folder / "linux" / "shrine_gone.py").is_file() and (folder / "linux" / "shrine_tk.py").is_file())

    def test_setup_says_what_updates_on_its_system(self):
        import setup
        self.assertIn("Nioh3Updater.exe", setup.later_updates(self.tmp, windows=True))
        self.assertEqual(setup.later_updates(self.tmp, windows=False), "a newer Nioh3-Setup-Linux.pyz.")
        (self.tmp / "Nioh3ModForge").mkdir()
        (self.tmp / "Nioh3ModForge" / forge_app.LINUX).write_bytes(ELF)
        self.assertEqual(setup.later_updates(self.tmp, windows=False), "Mod Forge, or a newer Nioh3-Setup-Linux.pyz.")

    def test_the_linux_setup_refuses_the_windows_zip(self):
        import build_linux
        src = self.tmp / forge_app.manual_zip("9.9.9")
        with zipfile.ZipFile(src, "w") as z:
            z.writestr("Nioh3ModForge.exe", b"MZ")
        for app, why in (("new", "has no Mod Forge for Linux"), ("old", None)):
            self.use(app)
            with mock.patch.object(build_linux.subprocess, "run", lambda *a, **k: types.SimpleNamespace(returncode=0)):
                if why:
                    with self.assertRaisesRegex(SystemExit, why):
                        build_linux.main(src, self.tmp / "s.pyz")
                    self.assertFalse((self.tmp / "s.pyz").exists())
                else:
                    build_linux.main(src, self.tmp / "s.pyz")

    def test_setup_for_linux_carries_the_linux_zip(self):
        import package
        ran = []

        def run(cmd, **kw):
            ran.append([str(c) for c in cmd])
            return types.SimpleNamespace(returncode=0, stdout="", stderr="")
        with mock.patch.object(package.subprocess, "run", run), mock.patch.object(package, "put_file", lambda *a: None), \
                mock.patch.object(package, "sha_file", lambda p: ""):
            package.build_setups(Path("full.zip"), self.tmp, linux_zip=Path("l.zip"))
            package.build_setups(Path("full.zip"), self.tmp)
        got = [next(w for w in cmd if w.endswith(".zip")) for cmd in ran if any("build_linux" in w for w in cmd)]
        self.assertEqual(got, ["l.zip", "full.zip"])
        self.assertEqual({next(w for w in cmd if w.endswith(".zip")) for cmd in ran if any("build-setup" in w for w in cmd)}, {"full.zip"})

    def test_package_ships_the_new_linux_file_on_its_own(self):
        self.use("new")
        forge_app.build(made_up_publish)
        out, sums = self.stage()
        self.assertEqual((out / "Nioh3ModForge-Linux").read_bytes(), ELF)
        self.assertEqual(sums["Nioh3ModForge-Linux"], forge_app.sha(out / "Nioh3ModForge-Linux"))
        self.assertEqual((out / "Nioh3ModForge.exe").read_bytes(), EXE)
        full, combined, linux = (self.read(out / f"Nioh3-{VERSION}-{kind}.zip") for kind in ("manual-setup", "combined", "linux"))
        for z in (full, combined):
            self.assertEqual(z["Nioh3ModForge.exe"], EXE)
            self.assertNotIn(forge_app.TARBALL, z)
        self.assertNotIn("Nioh3ModForge.exe", linux)
        with tarfile.open(fileobj=io.BytesIO(linux[forge_app.TARBALL])) as tf:
            self.assertIn("Nioh3-Mod-Forge-Linux/Nioh3ModForge-Linux", tf.getnames())
        own = {"Nioh3ModForge.exe", forge_app.TARBALL, "INSTALL.txt", "SHA256SUMS.txt"}
        self.assertEqual({n: d for n, d in full.items() if n not in own}, {n: d for n, d in linux.items() if n not in own}, "the same mods")
        self.assertIn(b"-linux.zip", full["INSTALL.txt"])
        self.assertIn(b"-linux.zip", full["FIRST_TIME_INSTALL.md"])
        self.assertIn(b"sh install-mod.sh", linux["INSTALL.txt"])
        self.assertNotIn(b"Nioh3ModForge.exe", linux["INSTALL.txt"])
        self.assertEqual(sums[f"Nioh3-{VERSION}-linux.zip"], forge_app.sha(out / f"Nioh3-{VERSION}-linux.zip"))
        self.assertIn(forge_app.TARBALL, sums, "the updater's list names it")
        # What players have: Mod Forge up to 2.0.30 would unpack a full-install zip over the old folders, so it must find none.
        self.assertIsNone(zip_2_0_28_takes(sums))
        self.assertEqual(forge_app.old_forge_would_take(sums), [])
        self.assertNotIn("full-install", " ".join([*sums, *(p.name for p in out.iterdir())]))
        self.assertLessEqual({"Nioh3Engine.asi", "Common/Core.dll"}, set(full))
        self.assertLessEqual(forge_app.LARGEST, 128 * 1024 * 1024)
        # the release after it: the zips before have no tarball, and the Linux zip before does not come along
        out, sums = self.stage({"Nioh3-1.0.0-linux.zip": b"the one before"}.items(), prev_tar=False)
        self.assertEqual(self.read(out / f"Nioh3-{VERSION}-linux.zip")[forge_app.TARBALL], linux[forge_app.TARBALL])
        self.assertEqual([n for n in sums if "linux.zip" in n], [f"Nioh3-{VERSION}-linux.zip"])
        with mock.patch.object(forge_app, "LARGEST", 700), self.assertRaisesRegex(SystemExit, "REFUSED .*takes no zip over 700"):
            self.stage()
        out, sums = self.stage({"Nioh3ModForge-Linux": b"\x7fELF of the release before"}.items())
        self.assertEqual((out / "Nioh3ModForge-Linux").read_bytes(), ELF, "never the one of the release before")
        self.assertEqual(list(sums).count("Nioh3ModForge-Linux"), 1)
        with self.assertRaisesRegex(SystemExit, "built for every release"):
            self.stage(linux="reuse")
        with mock.patch.object(forge_app, "windows_exe", lambda: self.tmp / "other.exe"):
            (self.tmp / "other.exe").write_bytes(EXE + b"other")
            with self.assertRaisesRegex(SystemExit, "is not the Nioh3ModForge.exe"):
                self.stage()


if __name__ == "__main__":
    unittest.main(verbosity=2)
