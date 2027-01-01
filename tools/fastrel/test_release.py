"""Unit tests for the fast release pipeline's plan / skip / reuse rules (tools/fastrel-speed).

    py -I tools/fastrel/test_release.py
"""
import contextlib
import hashlib
import importlib.util
import io
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import types
import unittest
import zipfile
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).parent))
import fastrel as fr  # noqa: E402
import package as pk  # noqa: E402
import sitefeed as sf  # noqa: E402
import release as rl  # noqa: E402

REPORT = "launcher/shrine/linux/shrine_report.py"
REPORT_OLD = 'import x\r\nFORGE_VERSION = "2.0.27"           # = ForgeAppVersion\r\ndef f():\r\n    return 1\r\n'


def h(b):
    return hashlib.sha256(b).hexdigest()


class ForgePlan(unittest.TestCase):
    def plan(self, changed, old, new, full=""):
        return fr.forge_plan(changed, full, "v0", old_text=lambda p: old.get(p), new_text=lambda p: new.get(p))

    def test_version_stamp_only_reuses_linux(self):
        new = REPORT_OLD.replace("2.0.27", "2.0.28").replace("\r\n", "\n")  # other line endings too: still stamp-only
        f = self.plan([REPORT, "launcher/forge-core/UpdateCheck.cs", "mod/Nioh3EngineFix/src/dllmain.cpp"], {REPORT: REPORT_OLD},
                      {REPORT: new})
        self.assertEqual(f["linux"], "reuse")
        self.assertEqual(f["stamps"], [REPORT])
        self.assertEqual(f["windows"], "rebuild")  # UpdateCheck.cs (ForgeAppVersion) is a Windows Mod Forge source

    def test_stamp_plus_code_change_needs_ci(self):
        new = REPORT_OLD.replace("2.0.27", "2.0.28").replace("return 1", "return 2")
        f = self.plan([REPORT], {REPORT: REPORT_OLD}, {REPORT: new})
        self.assertEqual(f["linux"], "rebuild")

    def test_any_other_linux_input_needs_ci(self):
        for p in ("launcher/shrine/linux/shrine_lib.py", "mod/settings/catalog.json", "mod/x/ship.ini", "launcher/shrine/rules.json",
                  ".github/workflows/linux-forge-native.yml", "launcher/shrine/linux/build_native.sh"):
            self.assertEqual(self.plan([p], {}, {})["linux"], "rebuild", p)

    def test_a_mods_text_is_in_the_linux_list_and_its_rows_are_not(self):
        f, old = "mod/x/manifest.ini", "[Mod]\nName=X\nDescription=One\n\n[Row]\nLabel=A\n"
        self.assertEqual(self.plan([f], {f: old}, {f: old.replace("=One", "=Two")})["linux"], "rebuild")
        self.assertEqual(self.plan([f], {f: old}, {f: old + "[Row]\nLabel=B\n"})["linux"], "reuse")
        self.assertEqual(self.plan([f], {}, {f: old})["linux"], "rebuild")  # a new mod

    def test_enginefix_only_rebuilds_windows_forge_reuses_linux(self):
        # the Windows Mod Forge is rebuilt for every release (never the previous exe); the Linux tarball keeps its reuse proof
        f = self.plan(["mod/Nioh3EngineFix/src/dllmain.cpp"], {}, {})
        self.assertEqual((f["windows"], f["linux"]), ("rebuild", "reuse"))

    def test_release_plan_always_has_the_forge_build(self):
        _, jobs = fr.plan("v0", False, files=["mod/Nioh3EngineFix/src/dllmain.cpp"], forge=True)
        self.assertIn("forge:build-verify", {j.id for j in jobs})
        _, jobs = fr.plan("v0", False, files=["mod/Nioh3EngineFix/src/dllmain.cpp"])
        self.assertNotIn("forge:build-verify", {j.id for j in jobs}, "a dev run without a launcher change skips the Forge build")

    def test_deleted_or_new_stamp_file_is_not_stamp_only(self):
        self.assertEqual(self.plan([REPORT], {REPORT: REPORT_OLD}, {})["linux"], "rebuild")
        self.assertEqual(self.plan([REPORT], {}, {REPORT: REPORT_OLD})["linux"], "rebuild")

    def test_full_rebuilds_both(self):
        f = self.plan([], {}, {}, full="--full")
        self.assertEqual((f["windows"], f["linux"]), ("rebuild", "rebuild"))

    def test_windows_only_change_keeps_linux(self):
        f = self.plan(["launcher/shrine/MainWindow.cs"], {}, {})
        self.assertEqual((f["windows"], f["linux"]), ("rebuild", "reuse"))


class Decide(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.tmp = Path(self.td.name)

    def tearDown(self):
        self.td.cleanup()

    def src(self, name, data):
        p = self.tmp / name
        p.write_bytes(data)
        return p

    def test_rebuilt_module_binary_is_new_only_when_bytes_differ(self):
        # module_of() reads the mod\<module>\ part of the source path (below a stand-in ROOT)
        saved, pk.ROOT = pk.ROOT, self.tmp.resolve()
        p = pk.ROOT / "mod" / "Nioh3EngineFix" / "bin" / "x.dll"
        p.parent.mkdir(parents=True, exist_ok=True)
        try:
            p.write_bytes(b"new")
            srcs = {"Performance/EngineFix/Nioh3EngineFix.dll": p}
            nb, why = pk.decide("Performance/EngineFix/Nioh3EngineFix.dll", b"old", srcs, {"Nioh3EngineFix"}, None, None)
            self.assertEqual(nb, b"new")
            nb, _ = pk.decide("Performance/EngineFix/Nioh3EngineFix.dll", b"new", srcs, {"Nioh3EngineFix"}, None, None)
            self.assertIsNone(nb)
            nb, _ = pk.decide("Performance/EngineFix/Nioh3EngineFix.dll", b"old", srcs, {"Nioh3Training"}, None, None)
            self.assertIsNone(nb, "a module that was not rebuilt keeps the previous release's bytes")
        finally:
            pk.ROOT = saved

    def test_text_line_endings_only_keeps_previous(self):
        p = self.src("a.ini", b"[A]\nX=1\n")
        self.assertIsNone(pk.decide("Mods/A/a.ini", b"[A]\r\nX=1\r\n", {"Mods/A/a.ini": p}, set(), None, None)[0])

    def test_changed_text_keeps_shipped_line_endings(self):
        p = self.src("a.ini", b"[A]\nX=2\n")
        nb, _ = pk.decide("Mods/A/a.ini", b"[A]\r\nX=1\r\n", {"Mods/A/a.ini": p}, set(), None, None)
        self.assertEqual(nb, b"[A]\r\nX=2\r\n")

    def test_shipped_ini_beside_the_mod_needs_no_rebuild(self):
        p = self.src("a.ini", b"[A]\nX=2\n")
        name = "Mods/A/a.ini.default"
        self.assertEqual(pk.decide(name, b"[A]\nX=1\n", {name: p}, set(), None, None)[0], b"[A]\nX=2\n")

    def test_keep_list_and_forge(self):
        self.assertIsNone(pk.decide("SaveSlots-after-exit.pyz", b"x", {}, {"Nioh3EngineFix"}, None, None)[0])
        ual = pk.asi_loader()  # the ASI loader comes from the pin, not from the previous zip
        p = self.src("dinput8.dll", b"official build")
        with mock.patch.dict(os.environ, {"N3_ASI_LOADER": str(p)}):
            with self.assertRaises(SystemExit):  # another build than the pinned one is refused
                pk.decide("dinput8.dll", b"x", {}, set(), None, None)
            with mock.patch.object(ual, "DLL_SHA256", hashlib.sha256(b"official build").hexdigest()):
                self.assertEqual(pk.decide("dinput8.dll", b"x", {}, set(), None, None)[0], b"official build")
                self.assertIsNone(pk.decide("dinput8.dll", b"official build", {}, set(), None, None)[0])
        self.assertIsNone(pk.decide("Nioh3Updater.exe", b"x", {}, set(), None, None)[0])
        exe = self.src("f.exe", b"forge")
        self.assertEqual(pk.decide("Nioh3ModForge.exe", b"old", {}, set(), exe, None)[0], b"forge")
        with self.assertRaises(SystemExit):  # never the previous release's exe
            pk.decide("Nioh3ModForge.exe", b"old", {}, set(), None, None)
        self.assertIsNone(pk.decide("Nioh3-Mod-Forge-Linux.tar.gz", b"old", {}, set(), exe, None)[0])

    def test_stage_refuses_without_a_rebuilt_forge_exe(self):
        prev, out = self.tmp / "prev", self.tmp / "out"
        prev.mkdir()
        (prev / "SHA256SUMS.txt").write_text("", encoding="utf-8")
        (prev / "Nioh3ModForge.exe").write_bytes(b"MZ.." + "2.0.28".encode("utf-16-le"))  # even a matching old exe is not reused
        with self.assertRaises(SystemExit) as cm:
            pk.stage(prev, "2.0.27", "2.0.28", out, set(), forge_exe=None, setups=False)
        self.assertIn("--forge-exe is required", str(cm.exception))
        with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):  # argparse: --forge-exe is required
            pk.main(["--prev", str(prev), "--prev-version", "2.0.27", "--version", "2.0.28", "--out", str(out)])

    def test_forge_exe_version_guard(self):
        exe = self.src("f.exe", b"MZ.." + "2.0.27".encode("utf-16-le") + b"..")
        self.assertTrue(pk.forge_exe_version_ok(exe, "2.0.27"))
        self.assertFalse(pk.forge_exe_version_ok(exe, "2.0.28"))


class Zips(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.d = Path(self.td.name)
        self.members = {"a.dll": b"A" * 5000, "dir/b.ini": b"[B]\r\nx=1\r\n", "c.bin": bytes(range(256)) * 40}
        self.old = self.d / "old.zip"
        with zipfile.ZipFile(self.old, "w", zipfile.ZIP_DEFLATED) as z:
            for n, b in self.members.items():
                z.writestr(n, b)
            z.writestr("c.stored", b"stored bytes", compress_type=zipfile.ZIP_STORED)
            self.members["c.stored"] = b"stored bytes"
            z.writestr("SHA256SUMS.txt", "".join(f"{h(b)}  {n}\n" for n, b in sorted(self.members.items())))

    def tearDown(self):
        self.td.cleanup()

    def raw(self, path, name):
        with zipfile.ZipFile(path) as z, open(path, "rb") as f:
            zi = z.getinfo(name)
            r = pk._raw_slice(f, zi)
            return r[-zi.compress_size:]

    def test_replaces_one_member_and_copies_the_rest_raw(self):
        new = self.d / "new.zip"
        sums = pk.write_zip_incremental(self.old, new, {"dir/b.ini": b"[B]\r\nx=2\r\n"})
        with zipfile.ZipFile(new) as z:
            self.assertEqual([i.filename for i in z.infolist()][:-1], list(self.members))
            self.assertEqual(z.read("dir/b.ini"), b"[B]\r\nx=2\r\n")
            for n in ("a.dll", "c.bin", "c.stored"):
                self.assertEqual(z.read(n), self.members[n])
                self.assertEqual(self.raw(new, n), self.raw(self.old, n), "reused member must be byte-identical")
            inner = pk.read_sums(z.read("SHA256SUMS.txt").decode())
            self.assertEqual(inner, sums)
            self.assertEqual(inner["dir/b.ini"], h(b"[B]\r\nx=2\r\n"))
            self.assertEqual(z.getinfo("c.stored").compress_type, zipfile.ZIP_STORED)
            self.assertIsNone(z.testzip())

    def test_unknown_member_refused(self):
        with self.assertRaises(ValueError):
            pk.write_zip_incremental(self.old, self.d / "n.zip", {"nope.dll": b"x"})

    def test_layout_change_adds_and_drops_members(self):
        new = self.d / "new.zip"
        sums = pk.write_zip_incremental(self.old, new, {"dir/b.ini": b"[B]\r\nx=2\r\n"}, add={"Mods/New/n.dll": b"N" * 300},
                                        drop={"c.bin"})
        with zipfile.ZipFile(new) as z:
            names = [i.filename for i in z.infolist()][:-1]
            self.assertEqual(names, ["a.dll", "dir/b.ini", "c.stored", "Mods/New/n.dll"])
            self.assertEqual(z.read("Mods/New/n.dll"), b"N" * 300)
            self.assertEqual(self.raw(new, "a.dll"), self.raw(self.old, "a.dll"))
            inner = pk.read_sums(z.read("SHA256SUMS.txt").decode())
            self.assertEqual(inner, sums)
            self.assertNotIn("c.bin", inner)
            self.assertEqual(inner["Mods/New/n.dll"], h(b"N" * 300))
            self.assertIsNone(z.testzip())

    def test_layout_change_refuses_bad_add_or_drop(self):
        with self.assertRaises(ValueError):
            pk.write_zip_incremental(self.old, self.d / "n.zip", {}, drop={"nope.dll"})
        with self.assertRaises(ValueError):
            pk.write_zip_incremental(self.old, self.d / "n.zip", {}, add={"a.dll": b"x"})


    def test_member_without_sum_refused(self):
        bad = self.d / "nosum.zip"
        with zipfile.ZipFile(bad, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("a.dll", b"A")
            z.writestr("b.dll", b"B")
            z.writestr("SHA256SUMS.txt", f"{h(b'A')}  a.dll\n")
        with self.assertRaises(ValueError):
            pk.write_zip_incremental(bad, self.d / "n.zip", {"a.dll": b"A2"})

    def test_data_descriptor_refused(self):
        buf = io.BytesIO()

        class NoSeek(io.RawIOBase):  # zipfile writes data descriptors (flag bit 3) to unseekable streams
            def writable(self):
                return True

            def write(self, b):
                return buf.write(b)
        with zipfile.ZipFile(NoSeek(), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("a.dll", b"A" * 100)
            z.writestr("SHA256SUMS.txt", f"{h(b'A' * 100)}  a.dll\n")
        p = self.d / "dd.zip"
        p.write_bytes(buf.getvalue())
        with zipfile.ZipFile(p) as z:
            if not z.getinfo("a.dll").flag_bits & 0x08:
                self.skipTest("this zipfile wrote no data descriptor")
        with self.assertRaises(ValueError):
            pk.write_zip_incremental(p, self.d / "n.zip", {})


class LayoutDelta(unittest.TestCase):
    """2.0.28 changed the member set (BossRush and Mods/Tools/* new, DarkRealm retired, PlayerLog / TokoyamiWatch relocated):
    the incremental packager must follow the layout, not the previous zip's member list"""
    def sl(self, sources):
        lay = types.SimpleNamespace(RETIRED=("Mods/DarkRealm/Nioh3DarkRealm.dll",),
                                    RELOCATED={"Mods/PlayerLog/Nioh3PlayerLog.dll": "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll"},
                                    is_player_ini=lambda n: n.endswith(".ini") and not n.endswith("manifest.ini"))
        return types.SimpleNamespace(layout=lay, SOURCES=sources)

    def test_adds_new_drops_retired_and_relocated(self):
        built = fr.ROOT / "mod/tools/trips/build.bat"  # stands in for a built file of tools/trips
        src = {"Mods/A/a.dll": fr.ROOT / "mod/weather/build.bat", "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll": built,
               "Mods/A/Nioh3A.ini": fr.ROOT / "mod/weather/manifest.ini"}
        old = ["Mods/A/a.dll", "Mods/DarkRealm/Nioh3DarkRealm.dll", "Mods/PlayerLog/Nioh3PlayerLog.dll", "Install-Mod.cmd"]
        add, drop = pk.layout_delta("full-install", old, self.sl(src), src, {"tools/trips"})
        self.assertEqual(set(add), {"Mods/Tools/PlayerLog/Nioh3PlayerLog.dll", "Mods/A/Nioh3A.ini"})
        self.assertEqual(add["Mods/Tools/PlayerLog/Nioh3PlayerLog.dll"], built.read_bytes())
        self.assertEqual(drop, {"Mods/DarkRealm/Nioh3DarkRealm.dll", "Mods/PlayerLog/Nioh3PlayerLog.dll"})
        add, _ = pk.layout_delta("combined", old, self.sl(src), src, {"tools/trips"})
        self.assertEqual(set(add), {"Mods/Tools/PlayerLog/Nioh3PlayerLog.dll"}, "the combined zip leaves player .ini files out")
        src["Mods/A/Nioh3A.ini.default"] = src["Mods/A/Nioh3A.ini"]  # new in an unbuilt mod: text, and not the player's
        add, _ = pk.layout_delta("combined", old, self.sl(src), src, {"tools/trips"})
        self.assertIn("Mods/A/Nioh3A.ini.default", add)

    def test_new_built_member_needs_its_module_rebuilt(self):
        src = {"Mods/Tools/Trips/Nioh3Trips.dll": fr.ROOT / "mod/tools/trips/build.bat"}
        with self.assertRaises(SystemExit):
            pk.layout_delta("full-install", [], self.sl(src), src, {"weather"})

    def test_unexplained_removal_refused(self):
        src = {"Mods/A/a.dll": fr.ROOT / "mod/weather/build.bat"}
        with self.assertRaises(SystemExit):
            pk.layout_delta("full-install", ["Mods/A/a.dll", "Mods/Gone/g.dll"], self.sl(src), src, {"weather"})

    def test_after_the_last_old_version_a_removal_needs_no_reason(self):
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "a.dll"
            src.write_bytes(b"a")
            _, drop = pk.layout_delta("combined", ["Mods/A/a.dll", "Mods/Gone/g.tsv"], self.sl({"Mods/A/a.dll": src}), {"Mods/A/a.dll": src}, set(), True)
        self.assertEqual(drop, {"Mods/Gone/g.tsv"})

    def test_module_of_tools(self):
        self.assertEqual(pk.module_of(fr.ROOT / "mod/tools/trips/build/Nioh3Trips.dll"), "tools/trips")
        self.assertEqual(pk.module_of(fr.ROOT / "mod/weather/build/Nioh3Weather.dll"), "weather")
        self.assertEqual(pk.module_of(Path(tempfile.gettempdir()) / "x.dll"), "")


class PrevRelease(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.d = Path(self.td.name)
        (self.d / "a.dll").write_bytes(b"A")
        (self.d / "b.zip").write_bytes(b"B")
        (self.d / "SHA256SUMS.txt").write_text(f"{h(b'A')}  a.dll\n{h(b'B')}  b.zip\n")

    def tearDown(self):
        self.td.cleanup()

    def test_matching_digests_pass(self):
        got = pk.verify_prev(self.d, {"a.dll": "sha256:" + h(b"A"), "b.zip": "sha256:" + h(b"B")})
        self.assertEqual(got["a.dll"], h(b"A"))

    def test_local_file_changed_refused(self):
        (self.d / "a.dll").write_bytes(b"tampered")
        with self.assertRaises(SystemExit):
            pk.verify_prev(self.d, {"a.dll": "sha256:" + h(b"A"), "b.zip": "sha256:" + h(b"B")})

    def test_github_digest_mismatch_refused(self):
        with self.assertRaises(SystemExit):
            pk.verify_prev(self.d, {"a.dll": "sha256:" + h(b"other"), "b.zip": "sha256:" + h(b"B")})

    def test_missing_github_digest_refused(self):
        with self.assertRaises(SystemExit):
            pk.verify_prev(self.d, {"a.dll": "sha256:" + h(b"A")})


class LinuxReuse(unittest.TestCase):
    def tgz(self, files):
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w:gz") as t:
            for n, b in files.items():
                ti = tarfile.TarInfo(n)
                ti.size = len(b)
                t.addfile(ti, io.BytesIO(b))
        return buf.getvalue()

    def test_reuse_needs_identical_rebuild(self):
        sys.path.insert(0, str(fr.ROOT / "release"))
        import full_install_zip as fiz
        old = self.tgz({"Nioh3-Mod-Forge-Linux/linux/shrine_lib.py": b"x", "Nioh3-Mod-Forge-Linux/linux/nioh3-mod-forge": b"\x7fELF"})
        saved = fiz.build_linux_mod_forge_tarball
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "old.tgz"
            p.write_bytes(old)
            try:
                fiz.build_linux_mod_forge_tarball = lambda: old
                self.assertEqual(pk.linux_tgz_reuse_proof(p), h(old))
                fiz.build_linux_mod_forge_tarball = lambda: old + b"changed"
                with self.assertRaises(SystemExit):
                    pk.linux_tgz_reuse_proof(p)
            finally:
                fiz.build_linux_mod_forge_tarball = saved


    def test_bench_standin_is_this_trees_build_even_when_it_differs(self):
        sys.path.insert(0, str(fr.ROOT / "release"))
        import full_install_zip as fiz
        old = self.tgz({"Nioh3-Mod-Forge-Linux/linux/shrine_lib.py": b"x", "Nioh3-Mod-Forge-Linux/linux/nioh3-mod-forge": b"\x7fELF"})
        saved = fiz.build_linux_mod_forge_tarball
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "old.tgz"
            p.write_bytes(old)
            try:
                fiz.build_linux_mod_forge_tarball = lambda: b"this tree + previous native"
                self.assertEqual(pk.linux_tgz_local_standin(p), b"this tree + previous native")  # no reuse proof: bench timing only
            finally:
                fiz.build_linux_mod_forge_tarball = saved


class SiteFeed(unittest.TestCase):
    RAW = json.dumps({"schema": 2, "version": "2.0.27", "news": "old", "files": [
        {"name": "Performance/EngineFix/Nioh3EngineFix.dll", "sha256": "0" * 64,
         "url": "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.0.27/Nioh3EngineFix.dll"}]}, indent=2).replace(
        "\n", "\r\n").encode() + b"\r\n"

    SL = types.SimpleNamespace(SOURCES={"Performance/EngineFix/Nioh3EngineFix.dll": None},
                               layout=types.SimpleNamespace(RETIRED=(), RELOCATED={}, FILES=()), asset_name=lambda r: r.rsplit("/", 1)[-1])

    def test_retags_rehashes_keeps_format(self):
        out = sf.build(self.RAW, {"Nioh3EngineFix.dll": "a" * 64}, "2.0.28", "2.0.28: fix", sl=self.SL)
        d = json.loads(out)
        self.assertEqual(d["version"], "2.0.28")
        self.assertIn("/v2.0.28/Nioh3EngineFix.dll", d["files"][0]["url"])
        self.assertEqual(d["files"][0]["sha256"], "a" * 64)
        self.assertTrue(out.endswith(b"\r\n") and b"\r\n  \"" in out)
        sf.updater_validate()(d)

    def test_split_release_and_back(self):  # publish_github.py --split-files
        sums = {"Nioh3EngineFix.dll": "a" * 64}
        split = sf.build(self.RAW, sums, "2.0.28", "2.0.28: fix", sl=self.SL, split_files=True)
        self.assertIn("/download/files-v2.0.28/Nioh3EngineFix.dll", json.loads(split)["files"][0]["url"])
        sf.updater_validate()(json.loads(split))
        for again, tag in ((True, "files-v2.0.30"), (False, "v2.0.30")):
            d = json.loads(sf.build(split, sums, "2.0.30", "2.0.30: more", sl=self.SL, split_files=again))
            self.assertIn(f"/download/{tag}/Nioh3EngineFix.dll", d["files"][0]["url"])

    def site(self, routes, api="stable2"):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        live = Path(t.name) / "live"
        (live / "api").mkdir(parents=True)
        (live / "fallback").mkdir()
        (live / "api/latest.py").write_text(f'KINDS = ("{api}",)')
        (live / "vercel.json").write_text(json.dumps({"rewrites": routes}))
        (live / "fallback/stable2.json").write_bytes(self.RAW)
        return live, Path(t.name) / "stage", Path(t.name) / "backup"

    def test_the_first_list_after_2_0_30_and_the_next(self):
        live, staged, backup = self.site([sf.ROUTE], "stable3")
        out = live.parent
        (out / "SHA256SUMS.txt").write_text("a" * 64 + "  Nioh3EngineFix.dll\n")
        with mock.patch.object(sf, "load_layout", return_value=self.SL), mock.patch.object(sf.subprocess, "run") as run, \
             contextlib.redirect_stdout(io.StringIO()):
            for version in ("2.0.31", "2.0.32"):
                sf.stage(live, out, version, f"{version}: news of {version}", staged)
                sf.deploy(live, staged, backup)
                self.assertEqual(json.loads((live / "fallback/stable3.json").read_bytes())["version"], version)
        self.assertEqual(run.call_count, 2)
        self.assertEqual(json.loads((backup / "stable3.json").read_bytes())["version"], "2.0.31")
        self.assertEqual((live / "fallback/stable2.json").read_bytes(), self.RAW, "the list of the old updaters stays")

    def test_no_deploy_while_the_site_cannot_serve_the_list(self):
        for routes, api, why in (([], "stable3", "no route"), ([sf.ROUTE], "stable2", "does not know")):
            live, staged, backup = self.site(routes, api)
            (staged / "fallback").mkdir(parents=True)
            (staged / "fallback" / sf.FEED).write_bytes(self.RAW)
            with mock.patch.object(sf.subprocess, "run") as run, self.assertRaisesRegex(SystemExit, why):
                sf.deploy(live, staged, backup)
            run.assert_not_called()
            self.assertFalse((live / "fallback" / sf.FEED).exists())

    def test_the_updater_reads_that_list(self):
        self.assertIn(f'MANIFEST_URL = "{sf.LIVE}"', (rl.ROOT / "tools/updater/updater.py").read_text(encoding="utf-8"))
        self.assertIn(sf.LIVE, (rl.ROOT / "tools/updater/Nioh3Updater.ini").read_text(encoding="utf-8"))

    def test_the_smoke_test_after_2_0_31_starts_from_the_new_layout(self):
        a, b = Path("prev"), Path("out")
        self.assertEqual(rl.smoke_start(a, "2.0.31", b, "3.0.0"), b / "Nioh3-3.0.0-manual-setup.zip")
        self.assertEqual(rl.smoke_start(a, "3.0.0", b, "3.0.1"), a / "Nioh3-3.0.0-manual-setup.zip")

    def test_the_previous_release_may_be_split(self):
        known = {"v2.0.30": {"Nioh3-Setup.exe": "s", "SHA256SUMS.txt": "x"}, "files-v2.0.30": {"Core.dll": "c", "SHA256SUMS.txt": "y"},
                 "v2.0.29": {"Core.dll": "c", "SHA256SUMS.txt": "z"}}
        with mock.patch.object(rl, "release_digests", side_effect=known.get):
            self.assertEqual(rl.prev_digests("v2.0.30"), {"Nioh3-Setup.exe": "s", "Core.dll": "c"})
            self.assertEqual(rl.prev_digests("v2.0.29"), known["v2.0.29"])
            with self.assertRaises(SystemExit):
                rl.prev_digests("v9.9.9")

    def test_mod_zips_that_did_not_arrive_are_not_used(self):
        """a download of the single mod zips that broke off leaves nothing behind: package.py would take the half set for the last release"""
        def gh(cmd, **kw):
            if "mods-latest" in cmd:
                dest = Path(cmd[cmd.index("-D") + 1])
                (dest / "mods-manifest.json").write_text("{}")
            return mock.Mock(returncode=code if "mods-latest" in cmd else 0)
        for code in (0, 1):
            with self.subTest(gh=code), tempfile.TemporaryDirectory() as tmp:
                dest = Path(tmp)
                with mock.patch.object(rl, "release_digests", side_effect={"mods-latest": {}, "v2.0.30": {}}.get), \
                        mock.patch.object(rl.subprocess, "run", side_effect=gh), mock.patch.object(rl.package, "read_sums", return_value={}):
                    (dest / "SHA256SUMS.txt").write_text("")
                    with mock.patch.object(Path, "unlink"):
                        rl.fetch_prev("v2.0.30", dest)
                self.assertEqual((dest / "mods" / "mods-manifest.json").exists(), code == 0)

    def test_no_pc_loads_the_mod_forge_of_the_other_system(self):
        exe, tgz = "Nioh3ModForge.exe", "Nioh3-Mod-Forge-Linux.tar.gz"
        raw = json.loads(self.RAW)
        raw["files"] += [{"name": n, "sha256": "0" * 64, "url": raw["files"][0]["url"].replace("Nioh3EngineFix.dll", n)} for n in (tgz, exe)]
        sums = {n: "a" * 64 for n in ("Nioh3EngineFix.dll", exe, tgz)}

        def feed(app, before):
            with mock.patch.dict(os.environ, {"N3_FORGE_APP": app}):
                d = json.loads(sf.build(json.dumps(before, indent=2).encode(), sums, "2.0.28", "2.0.28: fix", sl=self.SL))
            sf.updater_validate()(d)
            return d, {f["name"]: f.get("os") for f in d["files"]}
        d, got = feed("old", raw)
        self.assertEqual(got, {"Performance/EngineFix/Nioh3EngineFix.dll": None, exe: None, tgz: None})
        d, got = feed("new", raw)
        self.assertEqual(got, {"Performance/EngineFix/Nioh3EngineFix.dll": None, exe: "windows"})
        self.assertEqual(feed("new", d)[1], got)
        d, got = feed("old", d)  # and back
        self.assertEqual(got, {"Performance/EngineFix/Nioh3EngineFix.dll": None, exe: None, tgz: None})
        self.assertTrue(all("/v2.0.28/" in f["url"] and f["sha256"] == "a" * 64 for f in d["files"]))

    def test_news_over_240_refused(self):
        with self.assertRaises(SystemExit):
            sf.build(self.RAW, {"Nioh3EngineFix.dll": "a" * 64}, "2.0.28", "2.0.28: " + "x" * 233, sl=self.SL)
        sf.build(self.RAW, {"Nioh3EngineFix.dll": "a" * 64}, "2.0.28", "2.0.28: " + "x" * 232, sl=self.SL)
        with self.assertRaises(SystemExit):
            sf.build(self.RAW, {"Nioh3EngineFix.dll": "a" * 64}, "2.0.28", "two\nlines", sl=self.SL)

    def test_asset_missing_from_sums_refused(self):
        with self.assertRaises(SystemExit):
            sf.build(self.RAW, {"Other.dll": "a" * 64}, "2.0.28", "2.0.28: n", sl=self.SL)

    def test_feed_follows_the_layout(self):
        # 2.0.28: DarkRealm retired, PlayerLog moved to Mods/Tools, BossRush new. The feed drops the first two, adds the new ones.
        raw = json.dumps({"schema": 2, "version": "2.0.27", "news": "old", "files": [
            {"name": n, "sha256": "0" * 64, "url": "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.0.27/" + a}
            for n, a in (("Mods/DarkRealm/Nioh3DarkRealm.dll", "Nioh3DarkRealm.dll"), ("Mods/PlayerLog/Nioh3PlayerLog.dll", "Nioh3PlayerLog.dll"),
                         ("Performance/EngineFix/Nioh3EngineFix.dll", "Nioh3EngineFix.dll"))]}, indent=2).encode()
        sl = types.SimpleNamespace(
            SOURCES={"Performance/EngineFix/Nioh3EngineFix.dll": None, "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll": None,
                     "Mods/BossRush/Nioh3BossRush.dll": None},
            layout=types.SimpleNamespace(RETIRED=("Mods/DarkRealm/Nioh3DarkRealm.dll",),
                                         RELOCATED={"Mods/PlayerLog/Nioh3PlayerLog.dll": "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll"}),
            asset_name=lambda r: r.rsplit("/", 1)[-1])
        sums = {"Nioh3EngineFix.dll": "a" * 64, "Nioh3PlayerLog.dll": "b" * 64, "Nioh3BossRush.dll": "c" * 64}
        d = json.loads(sf.build(raw, sums, "2.0.28", "2.0.28: n", sl=sl))
        got = {f["name"]: (f["sha256"], f["url"].rsplit("/", 2)[-2:]) for f in d["files"]}
        self.assertEqual(got, {"Mods/BossRush/Nioh3BossRush.dll": ("c" * 64, ["v2.0.28", "Nioh3BossRush.dll"]),
                               "Mods/Tools/PlayerLog/Nioh3PlayerLog.dll": ("b" * 64, ["v2.0.28", "Nioh3PlayerLog.dll"]),
                               "Performance/EngineFix/Nioh3EngineFix.dll": ("a" * 64, ["v2.0.28", "Nioh3EngineFix.dll"])})
        self.assertEqual([f["name"] for f in d["files"]], sorted(got))
        sf.updater_validate()(d)

    def test_real_layout_feed_has_every_layout_file(self):
        # the real 2.0.27 feed shape against this tree's layout: no retired / relocated entry stays, every layout file is in
        sl = sf.load_layout()
        raw = json.dumps({"schema": 2, "version": "2.0.27", "news": "old", "files": [
            {"name": "Mods/DarkRealm/Nioh3DarkRealm.dll", "sha256": "0" * 64,
             "url": "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/v2.0.27/Nioh3DarkRealm.dll"}]}, indent=2).encode()
        sums = {sl.asset_name(r): "a" * 64 for r in sl.SOURCES}
        d = json.loads(sf.build(raw, sums, "2.0.28", "2.0.28: n", sl=sl))
        self.assertEqual({f["name"] for f in d["files"]}, set(sl.SOURCES))
        # the first list after 2.0.31, from one with files that no layout knows any more
        raw = raw.replace(b"2.0.27", b"2.0.31").replace(b"Mods/DarkRealm/Nioh3DarkRealm.dll", b"Mods/Training/Nioh3Training_arenas.tsv")
        d = json.loads(sf.build(raw, sums, "3.0.0", "3.0.0: n", sl=sl))
        self.assertEqual({f["name"] for f in d["files"]}, set(sl.SOURCES))
        sf.updater_validate()(d)


class BuildShards(unittest.TestCase):
    """pyshim.py: a build.bat step handed to a parallel job must give build.bat the same output and exit code"""
    def setUp(self):
        import os
        import pyshim
        self.ps, self.os = pyshim, os
        self.td = tempfile.TemporaryDirectory()
        self.d = Path(self.td.name)
        self.cwd = str(self.d)
        self.args = ["-c", "import sys; print('scan done'); sys.exit(3)"]
        (self.d / "s").mkdir()
        (self.d / "shards.json").write_text(json.dumps([dict(cwd=self.cwd, args=self.args, dir=str(self.d / "s"))]))
        self.saved_env = {k: os.environ.get(k) for k in ("FASTREL_SHARDS", "FASTREL_SHIM_REALPY")}
        os.environ["FASTREL_SHARDS"] = str(self.d / "shards.json")
        os.environ["FASTREL_SHIM_REALPY"] = sys.executable
        self.saved_cwd = os.getcwd()
        os.chdir(self.cwd)

    def tearDown(self):
        self.os.chdir(self.saved_cwd)
        for k, v in self.saved_env.items():
            if v is None:
                self.os.environ.pop(k, None)
            else:
                self.os.environ[k] = v
        self.td.cleanup()

    def capture(self, fn, *a):
        buf = io.BytesIO()
        saved, w = sys.stdout, io.TextIOWrapper(buf, encoding="utf-8")
        sys.stdout = w
        try:
            rc = fn(*a)
            w.flush()
            val = buf.getvalue().decode()
        finally:
            sys.stdout = saved
            w.detach()
        return rc, val

    def test_shard_result_reaches_the_build(self):
        rc, _ = self.capture(self.ps.run_shard, self.d / "s", self.cwd, [sys.executable, *self.args])
        self.assertEqual(rc, 0, "the shard job itself never fails; the build decides")
        rc, out = self.capture(self.ps.shim, self.args)
        self.assertEqual(rc, 3)
        self.assertIn("scan done", out)

    def test_build_first_runs_it_inline_and_the_job_steps_aside(self):
        rc, out = self.capture(self.ps.shim, self.args)
        self.assertEqual((rc, "scan done" in out), (3, True))
        rc, out = self.capture(self.ps.run_shard, self.d / "s", self.cwd, [sys.executable, *self.args])
        self.assertEqual(rc, 0)
        self.assertIn("ran it itself", out)

    def test_unconsumed_shard_reports_its_own_exit_code(self):
        self.assertEqual(self.ps.unconsumed(self.d / "s"), -1)
        self.capture(self.ps.run_shard, self.d / "s", self.cwd, [sys.executable, *self.args])
        self.assertEqual(self.ps.unconsumed(self.d / "s"), 3, "a failing check nobody consumed must not pass")
        self.capture(self.ps.shim, self.args)
        self.assertIsNone(self.ps.unconsumed(self.d / "s"))

    def test_other_py_calls_pass_through(self):
        r = self.ps.shim(["-c", "import sys; sys.exit(5)"])
        self.assertEqual(r, 5)

    def test_other_cwd_is_not_the_shard(self):
        self.assertIsNone(self.ps.find_shard(self.args, str(self.d / "s")))
        self.assertIsNotNone(self.ps.find_shard(self.args, self.cwd))


class Pipeline(unittest.TestCase):
    def args(self, *extra):
        return ["--version", fr.mod_version(), "--prev-version", "0.0.1", "--sitelive", "x", "--news", "n", *extra]

    def test_base_other_than_previous_tag_refused(self):
        with self.assertRaises(SystemExit) as e:
            rl.main(self.args("--base", "HEAD", "--work", tempfile.mkdtemp()))
        self.assertIn("previous release tag", str(e.exception))

    def test_a_release_that_is_not_in_the_history(self):
        """the public repo has one commit per release, and this history does not have it"""
        box = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, box, True)
        run = lambda *a: subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false", *a], cwd=box, check=True,
                                        capture_output=True, text=True).stdout.strip()

        def commit(name):
            (box / name).write_text(name)
            run("add", "-A")
            run("commit", "-q", "-m", name)
            return run("rev-parse", "HEAD")
        run("init", "-q", "-b", "main")
        commit("first")
        run("tag", "v1.0.0")
        made_from = commit("second")
        run("checkout", "-q", "--orphan", "public")
        run("commit", "-q", "-m", "the release")
        run("tag", "v1.0.1")
        run("checkout", "-q", "main")
        commit("third")
        for name, value in (("ROOT", box), ("SOURCES", box / ".git/released_sources.json")):
            self.enterContext(mock.patch.object(fr, name, value))
        self.assertEqual(fr.source_of("v1.0.0"), "v1.0.0")
        self.assertEqual(fr.source_of("public"), "public")  # only a release tag has a recorded commit
        self.assertEqual(fr.default_base(), "v1.0.0")
        with self.assertRaises(SystemExit) as e:
            fr.source_of("v1.0.1")
        self.assertIn("has no commit for it", str(e.exception))
        fr.record_source("v1.0.1", made_from)
        self.assertEqual(fr.changed_files(fr.source_of("v1.0.1")), ["third"])
        self.assertEqual(fr.default_base(), "v1.0.1")
        fr.record_source("v1.0.1", run("rev-parse", "public"))
        with self.assertRaises(SystemExit) as e:
            fr.source_of("v1.0.1")
        self.assertIn("is not in it either", str(e.exception))

    def test_bench_never_publishes(self):
        with self.assertRaises(SystemExit) as e:
            rl.main(self.args("--base", "HEAD", "--bench", "--publish", "--work", tempfile.mkdtemp()))
        self.assertIn("never publish", str(e.exception))

    def test_linux_standin_only_for_bench_and_never_published(self):
        self.assertEqual(rl.linux_mode({"linux": "rebuild", "why_linux": "x"}, None, False, True), "new")  # 3.0: built here for both systems
        self.enterContext(mock.patch.object(rl.forge_app, "new", lambda: False))
        self.assertEqual(rl.linux_mode({"linux": "reuse", "why_linux": ""}, None, False, True, True), "reuse")  # --reuse-forge
        rl.reuse_forge_gate(["mod/Nioh3Training/src/training.c", "launcher/forge-core-tests/Checks.cs"])
        for f in ("launcher/forge-core/SelfUpdate.cs", "launcher/forge-app/App.axaml"):
            with self.assertRaises(SystemExit):
                rl.reuse_forge_gate([f])
        rebuild, reuse = {"linux": "rebuild", "why_linux": "shrine_lib.py"}, {"linux": "reuse", "why_linux": ""}
        self.assertEqual(rl.linux_mode(reuse, None, False, False), "reuse")
        self.assertEqual(rl.linux_mode(rebuild, "tmp-branch", False, True), "ci")
        self.assertEqual(rl.linux_mode(rebuild, None, True, False), "standin")
        with self.assertRaises(SystemExit) as e:  # a real release needs the Linux CI
            rl.linux_mode(rebuild, None, False, False)
        self.assertIn("--linux-ci-ref", str(e.exception))
        with self.assertRaises(SystemExit) as e:  # a stand-in can never publish
            rl.linux_mode(rebuild, None, True, True)
        self.assertIn("never be published", str(e.exception))

    def test_wrong_version_refused(self):
        with self.assertRaises(SystemExit) as e:
            rl.main(["--version", "9.9.9", "--prev-version", "0.0.1", "--sitelive", "x", "--news", "n", "--work", tempfile.mkdtemp()])
        self.assertIn("MOD_VERSION", str(e.exception))


class VersionGate(unittest.TestCase):
    def test_a_public_version_stops_before_the_build(self):
        sys.path.insert(0, str(fr.ROOT / "release"))
        import publish_github as pg
        with mock.patch.object(pg, "public_tags", return_value=["v" + fr.mod_version()]), \
             mock.patch.object(rl, "source_gate", side_effect=AssertionError("went on")), self.assertRaises(SystemExit) as cm:
            rl.main(["--version", fr.mod_version(), "--prev-version", "0.0.1", "--sitelive", "x", "--news", "n", "--work", tempfile.mkdtemp()])
        self.assertIn("already published", str(cm.exception))

    def test_packager_and_site_refuse_a_step_back(self):
        with tempfile.TemporaryDirectory() as td, self.assertRaises(SystemExit) as cm:
            pk.stage(Path(td) / "a", "2.0.28", "2.0.28", Path(td) / "b", set(), forge_exe="x")
        self.assertIn("not higher", str(cm.exception))
        with self.assertRaises(SystemExit) as cm:
            sf.build(SiteNews.RAW, {"a.dll": "a" * 64}, "2.0.26", "2.0.26: text.", sl=SiteNews.SL)
        self.assertIn("already offers 2.0.27", str(cm.exception))


class SourceGate(unittest.TestCase):
    def test_a_stale_table_stops_the_release_before_the_build(self):
        gone = types.SimpleNamespace(returncode=1, stdout="OK    a\nERROR gen_patch_notes: STALE x\nSUMMARY FAIL\n", stderr="")
        with mock.patch.object(rl.subprocess, "run", return_value=gone), self.assertRaises(SystemExit) as cm:
            rl.source_gate()
        self.assertIn("ERROR gen_patch_notes: STALE x", str(cm.exception))
        self.assertNotIn("OK    a", str(cm.exception))
        with mock.patch.object(rl.subprocess, "run", return_value=types.SimpleNamespace(returncode=0, stdout="", stderr="")):
            rl.source_gate()


class ReleaseNotes(unittest.TestCase):
    """tools/gen_patch_notes.py: the menu's Patch notes tab from the notes a release posts"""

    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location("gen_patch_notes", fr.ROOT / "tools/gen_patch_notes.py")
        cls.gen = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.gen)

    def test_todays_format(self):
        r = self.gen.parse_notes("v2.0.9", "## v2.0.9 \u2014 Two fixes\n\n### New\n- **A** new row\n\n### Fixes\n- Crash fix, GH #12\n\n"
                                 "### Notes\n- not a change\n\n### How to Install\n- unzip it\n", "2026-12-01T00:00:00Z")
        self.assertEqual((r["summary"], r["bullets"], r["date"]), ("Two fixes", ["A new row", "Crash fix, GH #12"], "2026-12-01"))
        self.assertEqual([(p["ref"], p["kind"]) for p in r["reports"]], [("#12", "fixed")])

    def test_a_long_bullet_keeps_whole_sentences(self):
        first = "The first sentence says what changed."
        self.assertEqual(self.gen.short(first + " " + "word " * 80), first.rstrip("."))
        self.assertLessEqual(len(self.gen.short("word " * 100)), self.gen.LINE)


class SiteNews(unittest.TestCase):
    RAW = json.dumps({"schema": 2, "version": "2.0.27", "news": "2.0.27: old text.", "files": [
        {"name": "a.dll", "sha256": "", "url": "https://h.example/v2.0.27/a.dll"}]}).encode()
    SL = types.SimpleNamespace(SOURCES={"a.dll": None}, layout=types.SimpleNamespace(RETIRED=(), RELOCATED={}, FILES=()), asset_name=lambda r: r)

    def test_news_of_another_version_or_the_last_release_is_refused(self):
        sums = {"a.dll": "a" * 64}
        for news, why in (("2.0.27: old text.", "must start with"), ("no version", "must start with"), ("2.0.28: ", "must start with"),
                          ("2.0.28: Old text.", "repeats")):
            with self.assertRaises(SystemExit) as cm:
                sf.build(self.RAW, sums, "2.0.28", news, sl=self.SL)
            self.assertIn(why, str(cm.exception))
        sf.build(self.RAW, sums, "2.0.28", "2.0.28: new text.", sl=self.SL)


class PackageAudit(unittest.TestCase):
    def test_a_zip_with_a_problem_is_refused(self):
        with tempfile.TemporaryDirectory() as td:
            z = Path(td) / "Nioh3-2.0.28-combined.zip"
            with zipfile.ZipFile(z, "w") as f:
                f.writestr("a.dll", b"x")
            seen = []
            sl = types.SimpleNamespace(audit=lambda files, inis: seen.append((sorted(files), inis)) or ["missing: b.dll"])
            with self.assertRaises(SystemExit) as cm:
                pk.audit([(z, False)], sl)
            self.assertIn("missing: b.dll", str(cm.exception))
            self.assertEqual(seen, [(["a.dll"], False)])


class BumpRelease(unittest.TestCase):
    def test_bump_touches_zero_cpp_files_and_updates_version_and_manifests(self):
        import bump_release as br
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "release").mkdir(parents=True)
            (root / "release/VERSION").write_text("2.0.28\n", encoding="utf-8")
            for rel in br.RUNTIME_MANIFESTS:
                p = root / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text("[Mod]\nName=Test\nVersion=2.0.28\n", encoding="utf-8")
            touched = br.bump("2.0.29", notes=None, root=root)
            self.assertEqual(len(touched), 4)
            self.assertFalse(any(t.endswith((".c", ".cpp", ".h")) for t in touched))
            self.assertEqual((root / "release/VERSION").read_text(encoding="utf-8").strip(), "2.0.29")
            for rel in br.RUNTIME_MANIFESTS:
                self.assertIn("Version=2.0.29", (root / rel).read_text(encoding="utf-8"))


class BuiltKeyCache(unittest.TestCase):
    def test_unrelated_python_test_edits_do_not_invalidate_dll_cache(self):
        mods = fr.modules()
        state = fr.tree_state()
        inp_wx = fr.module_inputs("weather", mods["weather"])
        inp_tr = fr.module_inputs("Nioh3Training", mods["Nioh3Training"])
        k_wx0 = fr.built_key("weather", mods, inp_wx, state)
        k_tr0 = fr.built_key("Nioh3Training", mods, inp_tr, state)
        # Editing mod/settings/test_catalog_blocks.py must not invalidate weather or Nioh3Training DLL cache
        s1 = dict(state, **{"mod/settings/test_catalog_blocks.py": "0" * 40})
        self.assertEqual(fr.built_key("weather", mods, inp_wx, s1), k_wx0)
        self.assertEqual(fr.built_key("Nioh3Training", mods, inp_tr, s1), k_tr0)
        # Editing mod/weather/weather.c must not invalidate Nioh3Training DLL cache (test_anybuild_patterns.py is a test, not a build input)
        s2 = dict(state, **{"mod/weather/weather.c": "1" * 40})
        self.assertEqual(fr.built_key("Nioh3Training", mods, inp_tr, s2), k_tr0)


if __name__ == "__main__":
    unittest.main()
