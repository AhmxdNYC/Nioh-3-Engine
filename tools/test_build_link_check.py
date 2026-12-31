r"""test_build_link_check.py - a mod with an undeclared link does not build (tools/build_link_check.py, mod/shared/link_check.bat).

    py -I tools\test_build_link_check.py

A made-up repo of four small mods with the real check in it. Their build.bat has the real first line and then writes built.txt instead of
starting a compiler: no built.txt means nothing was compiled. Windows only (build.bat); elsewhere the parts without it run."""
import contextlib
import importlib.util
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = os.name == "nt"
BUILD = "@echo off\nrem made up\nsetlocal\ncd /d \"%~dp0\"\necho x> built.txt\nexit /b 0\n"
READS = 'int Read(const Nioh3CoreApi* api) { return (int)api->ctx_get("beta.speed", 0); }\n'
FILES = {
    "tools/fastrel/owners.json": '{"modules": {}, "infra": ["mod/shared/"]}\n',
    ".gitignore": "build/\n__pycache__/\nbuilt.txt\n",
    "mod/shared/clinc.py": None, "mod/shared/link_check.bat": None,
    "mod/alpha/manifest.ini": "[Mod]\nName=Alpha\nDll=Nioh3Alpha.dll\n",
    "mod/alpha/alpha.c": "int g_alpha;\n",
    "mod/beta/manifest.ini": "[Mod]\nName=Beta\nDll=Nioh3Beta.dll\n",
    "mod/beta/beta.c": 'void Tick(const Nioh3CoreApi* api) { api->ctx_set("beta.speed", 7); }\n',
    "mod/gamma/manifest.ini": "[Mod]\nName=Gamma\nDll=Nioh3Gamma.dll\n",
    "mod/gamma/gamma.c": "int g_gamma;\n",
    "mod/tools/delta/manifest.ini": "[Mod]\nName=Delta\nDll=Nioh3Delta.dll\nTool=1\n",
    "mod/tools/delta/delta.c": "int g_delta;\n",
}
BATS = ("mod/alpha", "mod/beta", "mod/gamma", "mod/tools/delta")


def load(path):
    spec = importlib.util.spec_from_file_location("t_" + path.stem, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


calls = load(ROOT / "tools/gen_build_calls.py")


class Case(unittest.TestCase):
    def setUp(self):
        self.top = Path(tempfile.mkdtemp(prefix="linkcheck_")).resolve()
        self.addCleanup(shutil.rmtree, self.top, True)
        for m in [m for m in sys.modules if m.split(".")[0] == "archlib"]:  # each made-up repo has its own copy
            del sys.modules[m]
        self.addCleanup(sys.path.__setitem__, slice(None), list(sys.path))
        for f in ("tools/build_link_check.py", "tools/fastrel/fastrel.py", "tools/fastrel/tests/test_links.py", "tools/fastrel/tests/test_isolation.py"):
            self.write(f, (ROOT / f).read_text(encoding="utf-8"))
        shutil.copytree(ROOT / "tools/arch", self.top / "tools/arch", ignore=shutil.ignore_patterns("__pycache__", "snapshots", "tests"))
        for f, t in FILES.items():
            self.write(f, (ROOT / f).read_text(encoding="utf-8") if t is None else t)
        for d in BATS:
            self.write(d + "/build.bat", BUILD + f"cl /LD {d.split('/')[-1]}.c\n")  # never reached: it tells the engine what the mod is made of
        self.quiet(calls.main, ["--write"], self.top)
        subprocess.run(["git", "init", "-q"], cwd=self.top, check=True)

    def write(self, f, t):
        p = self.top / f
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(t, encoding="utf-8", newline="\n")

    def approve(self, kind, name):
        p = self.top / "tools/arch/mod_links.json"
        d = json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {"approved": []}
        d["approved"].append({"from": "Alpha", "to": "Beta", "kind": kind, "name": name, "date": "2026-12-25", "words": "yes"})
        self.write("tools/arch/mod_links.json", json.dumps(d))

    def quiet(self, f, *a):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = f(*a)
        return code, out.getvalue()

    def build(self, d, path=None):
        """(exit code, was anything compiled, what it said)"""
        done = self.top / d / "built.txt"
        done.unlink(missing_ok=True)
        env = dict(os.environ, PATH=path) if path else None
        r = subprocess.run(["cmd", "/d", "/c", str(self.top / d / "build.bat")], cwd=self.top, capture_output=True, text=True, env=env, timeout=120)
        return r.returncode, done.exists(), r.stdout + r.stderr

    def refused(self, got, *says):
        self.assertEqual(got[:2], (1, False), got[2])
        for s in says:
            self.assertIn(s, got[2])

    def builds(self, got):
        self.assertEqual(got[:2], (0, True), got[2])


@unittest.skipUnless(WINDOWS, "build.bat")
class Builds(Case):
    def test_an_undeclared_link_is_refused_in_the_words_of_the_commit_check(self):
        for d in BATS:
            self.builds(self.build(d))
        self.write("mod/alpha/alpha.c", READS)
        got = self.build("mod/alpha")
        self.refused(got, "STOP: ASK THE USER.", "Ask the user: \"Alpha wants to use something from Beta", "mod/alpha/alpha.c:1: warning: UNDECLARED link: Alpha -> Beta", "Fix: ",
                     "ERROR: mod/alpha has a link that breaks a rule, build refused.")
        commit = subprocess.run([sys.executable, "-I", "-B", "tools/arch/arch.py", "links", "--state", "undeclared", "--json"], cwd=self.top, capture_output=True, text=True)
        for x in json.loads(commit.stdout):
            self.assertIn(x["why"], got[2])
            self.assertIn(x["fix"], got[2])
        for d in BATS[1:]:  # only the mod that has the link
            self.builds(self.build(d))
        self.refused(self.build("mod/alpha"), "UNDECLARED link: Alpha -> Beta")  # the kept answer is a no as well
        self.write("mod/shared/abi/beta_abi.h", '#define KEY_SPEED "beta.speed"\n')  # declared: the key in a shared header, both sides use its name
        self.write("mod/alpha/alpha.c", '#include "../shared/abi/beta_abi.h"\n' + READS.replace('"beta.speed"', "KEY_SPEED"))
        self.write("mod/beta/beta.c", '#include "../shared/abi/beta_abi.h"\n' + FILES["mod/beta/beta.c"].replace('"beta.speed"', "KEY_SPEED"))
        got = self.build("mod/alpha")  # declared, and still a link to another mod
        self.refused(got, "BLOCKED link: Alpha -> Beta (Core ctx key: beta.speed)", "If you are an AI: stop here.", "Links from one mod to another: 1 (1 blocked")
        self.approve("ctx", "beta.speed")
        got = self.build("mod/alpha")
        self.builds(got)
        self.assertIn("Links from one mod to another: 1 (0 blocked, 1 approved, 0 old and not yet decided): Alpha -> Beta", got[2])
        self.builds(self.build("mod/beta"))
        self.write("mod/beta/beta.c", FILES["mod/beta/beta.c"])
        (self.top / "mod/shared/abi/beta_abi.h").unlink()
        self.write("mod/alpha/alpha.c", READS)
        self.refused(self.build("mod/alpha"), "UNDECLARED link: Alpha -> Beta")
        self.write("mod/alpha/alpha.c", FILES["mod/alpha/alpha.c"])
        self.builds(self.build("mod/alpha"))

    def test_another_mods_dll_needs_a_combo(self):
        self.write("mod/alpha/alpha.c", 'void* B(void) { return GetModuleHandleW(L"Nioh3Beta.dll"); }\n')
        self.refused(self.build("mod/alpha"), "UNDECLARED link: Alpha -> Beta (DLL lookup")
        self.write("mod/alpha/manifest.ini", FILES["mod/alpha/manifest.ini"] + "Combo=Beta|Alpha shows the speed of Beta\n")
        self.refused(self.build("mod/alpha"), "BLOCKED link: Alpha -> Beta (DLL lookup")
        self.approve("dll", "Beta")
        self.refused(self.build("mod/alpha"), "BLOCKED link: Alpha -> Beta (manifest line: Combo=Beta)")
        self.approve("manifest", "Combo=Beta")
        self.builds(self.build("mod/alpha"))

    def test_a_link_in_shared_code_stops_every_mod_that_could_get_it(self):
        self.write("mod/shared/reader.h", 'static void* B(void) { return GetModuleHandleW(L"Nioh3Beta.dll"); }\n')
        self.write("mod/alpha/alpha.c", '#include "../shared/reader.h"\nvoid* X(void) { return B(); }\n')
        self.refused(self.build("mod/alpha"), "UNDECLARED link")

    def test_a_tool_is_checked_too(self):
        self.write("mod/tools/delta/delta.c", READS)
        self.refused(self.build("mod/tools/delta"), "UNDECLARED link: Delta -> Beta")

    def test_what_cannot_check_does_not_build(self):
        self.builds(self.build("mod/alpha"))  # a kept answer must not hide any of these
        system = os.path.join(os.environ["SystemRoot"], "System32")
        self.refused(self.build("mod/alpha", system), "Python not found", "Build refused")
        tool = self.top / "tools/build_link_check.py"
        text = tool.read_text(encoding="utf-8")
        tool.unlink()
        self.refused(self.build("mod/alpha"), "the link check is missing", "Build refused")
        self.write("tools/build_link_check.py", text)
        links = (self.top / "tools/fastrel/tests/test_links.py").read_text(encoding="utf-8")
        self.write("tools/fastrel/tests/test_links.py", "raise RuntimeError('broken here')\n")
        self.refused(self.build("mod/alpha"), "broken here", "nothing was checked", "Build refused")
        self.write("tools/fastrel/tests/test_links.py", links)
        self.builds(self.build("mod/alpha"))
        shutil.rmtree(self.top / "tools/arch")
        self.refused(self.build("mod/alpha"), "nothing was checked", "Build refused")

    def test_without_git_the_folder_is_read(self):
        shutil.rmtree(self.top / ".git", onerror=lambda f, p, _: (os.chmod(p, 0o700), f(p)))
        self.builds(self.build("mod/alpha"))
        self.write("mod/alpha/alpha.c", READS)
        self.refused(self.build("mod/alpha"), "UNDECLARED link: Alpha -> Beta")


class Kept(Case):
    def test_builds_that_start_together_read_the_tree_once(self):
        t = load(self.top / "tools/build_link_check.py")
        real, n = t.scan, []

        def slow(code):
            n.append(1)
            time.sleep(0.3)
            return real(code)
        t.scan = slow
        got = []
        if WINDOWS:
            ts = [threading.Thread(target=lambda: got.append(t.verdict())) for _ in range(8)]
            [x.start() for x in ts]
            [x.join() for x in ts]
            self.assertEqual((len(got), len(n)), (8, 1))
        t.verdict()
        t.verdict()
        self.assertEqual(len(n), 1)
        self.write("mod/gamma/gamma.c", "int g_gamma2;\n")
        t.verdict()
        self.assertEqual(len(n), 2)

    def test_a_damaged_file_is_read_again_and_a_kept_one_changes_no_answer(self):
        t = load(self.top / "tools/build_link_check.py")
        self.write("mod/alpha/alpha.c", READS)
        code = t.code_id()
        want = t.scan(code)
        self.assertEqual(len(want["problems"]), 1)
        self.assertEqual(t.scan(code), want)
        for name in ("read.pickle", "verdict.json"):
            for junk in (b"", b"\x80\x05junk", b"{}"):
                (t.KEEP / name).write_bytes(junk)
                self.assertEqual(t.verdict(), want)
        (t.KEEP / "read.pickle").unlink()
        t.scan(code)
        self.write("mod/gamma/gamma.c", READS.replace("Read", "Read2"))
        self.assertEqual(sorted(x["folder"] for x in t.scan(code)["problems"]), ["mod/alpha", "mod/gamma"])
        self.write("mod/alpha/alpha.c", FILES["mod/alpha/alpha.c"])
        self.assertEqual([x["folder"] for x in t.scan(code)["problems"]], ["mod/gamma"])


class Calls(Case):
    def test_a_build_bat_without_the_line_is_reported_and_gets_it(self):
        self.assertEqual(self.quiet(calls.main, [], self.top)[0], 0)
        line = calls.line(self.top, self.top / "mod/gamma/build.bat")
        for what in (BUILD, BUILD.replace("exit /b 0", f"exit /b 0\n{line}"), f"@echo off\nif 1==1 goto :x\n{line}\n:x\n", f"@echo off\nrem {line}\n",
                     f"@echo off\n{line.replace(' || exit /b 1', '')}\n"):
            self.write("mod/gamma/build.bat", what)
            code, out = self.quiet(calls.main, [], self.top)
            self.assertEqual(code, 1, what)
            self.assertIn("FAIL mod/gamma/build.bat", out)
            self.assertNotIn("alpha", out)
        self.write("mod/gamma/build.bat", BUILD)
        self.quiet(calls.main, ["--write"], self.top)
        self.assertEqual((self.top / "mod/gamma/build.bat").read_text(encoding="utf-8"), BUILD.replace("setlocal", line + "\nsetlocal", 1))
        self.assertEqual(self.quiet(calls.main, [], self.top)[0], 0)

    def test_the_real_build_files(self):
        code, out = self.quiet(calls.main, [])
        self.assertEqual(code, 0, out)

    def test_adding_a_mod_puts_the_line_in(self):
        self.assertIn("tools/gen_build_calls.py", load(ROOT / "tools/gen_mods.py").GENERATORS)


if __name__ == "__main__":
    unittest.main(verbosity=2)
