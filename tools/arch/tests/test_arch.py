r"""test_arch.py - tools/arch on small made-up repos (git, two mods, two tools, Core, Engine Fix) and against the real guards.
Run: py -I tools/arch/tests/test_arch.py [-k part-of-a-name] [-j processes]
Nearly all the time is git starting up, so the tests run side by side in a few processes, and every made-up repo is a copy of one
that is made once. A test that never reported back is a failure."""
import argparse
import concurrent.futures
import contextlib
import io
import json
import os
import queue
import shutil
import socket
import stat
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
os.environ.pop("ARCH_BASE", None)  # fastrel sets it for the real repo
os.environ["ARCH_NOTIFY"] = "0"
for k in [k for k in os.environ if k.startswith("GIT_")]:  # run from a hook: these would point git at the real repo
    del os.environ[k]
import arch  # noqa: E402
from archlib import ask, checks, modlinks, notify, report, server, snapshots  # noqa: E402
from archlib.engine import Engine, load  # noqa: E402
from archlib.live import Live  # noqa: E402
from archlib.tree import NO_WINDOW  # noqa: E402

FILES = {
    "tools/fastrel/owners.json": json.dumps({"modules": {"alpha": ["mod/alpha/"], "beta": ["mod/beta/"], "n3engine": ["mod/n3engine/"],
                                                         "Nioh3EngineFix": ["mod/Nioh3EngineFix/", "mod/perf/", "mod/loading/"]},
                                             "infra": ["mod/shared/", "mod/common/", "mod/tools/", "mod/n3engine/src/core_api.h"]}),
    "mod/shared/feature_deps.json": '{"allowed": {}}',
    "mod/shared/abi/keys_abi.h": '#define KEY_HP "alpha.hp"\n#define N3PAGE_PREFIX "page."\n',
    "mod/shared/n3modlist.h": 'static const X k[] = {{L"Nioh3Alpha", L"Alpha"}};\n',
    "mod/n3engine/build.bat": "cl /LD src\\core.cpp\n",
    "mod/n3engine/src/core.cpp": '__declspec(dllexport) void* Nioh3Core_GetApi(int v) { return 0; }\n',
    "mod/alpha/build.bat": "cl /LD alpha.c\n",
    "mod/alpha/manifest.ini": "[Mod]\nName=Alpha\nVersion=1.0\nDll=Nioh3Alpha.dll\nUses=Tee\n",
    "mod/alpha/alpha.c": '#include "../shared/abi/keys_abi.h"\n__declspec(dllexport) int Nioh3Alpha_Open(int v) { N3_START_LOG(Log, api); return v; }\n',
    "mod/beta/build.bat": "cl /LD beta.c\n",
    "mod/beta/manifest.ini": "[Mod]\nName=Beta\nVersion=1.0\nDll=Nioh3Beta.dll\n",
    "mod/beta/beta.c": '#include "../shared/abi/keys_abi.h"\nvoid BetaIdle(void) { N3_START_LOG(Log, api); }\n',
    "mod/tools/tee/build.bat": "cl /LD tee.c\n",
    "mod/tools/tee/manifest.ini": "[Mod]\nName=Tee\nVersion=1.0\nDll=Nioh3Tee.dll\nTool=1\n",
    "mod/tools/tee/tee.c": 'void TeeInit(const Nioh3CoreApi* c) { N3_START_LOG(Log, c); c->svc_publish("tee", 1, 0); }\n',
    "mod/Nioh3EngineFix/build.bat": "py ..\\shared\\clinc.py cl /LD src\\dllmain.cpp ..\\perf\\perf.cpp ..\\loading\\loading.cpp\n",
    "mod/Nioh3EngineFix/manifest.ini": "[Mod]\nName=EngineFix\nVersion=1.0\nDll=Nioh3EngineFix.dll\n",
    "mod/Nioh3EngineFix/src/dllmain.cpp": "int g_main; void Init(void) { N3_START_LOG(Log, api); }\n",
    "mod/perf/perf.cpp": "int g_perf;\n",
    "mod/loading/loading.cpp": "int g_loading;\n",
    "mod/loading/loading.h": "extern int g_loading;\n",
}
ALPHA, BETA = "mod/alpha/alpha.c", "mod/beta/beta.c"


def rmtree(p):
    def force(fn, path, _exc):
        os.chmod(path, stat.S_IWRITE)
        for wait in (0.2, 1, 3, 0):  # Windows: a git or server that has just ended still holds the folder for a moment on a busy PC
            try:
                return fn(path)
            except PermissionError:
                if not wait:
                    raise
                time.sleep(wait)
    shutil.rmtree(p, onerror=force)


def make_template(d):
    """the committed repo every test starts from; its history in one pack, so a copy is a few files"""
    Path(d).mkdir()
    r = Fake(d)
    r.git("init", "-q", "-b", "main", "--template=")
    for f, t in FILES.items():
        r.write(f, t)
    r.commit()
    r.git("repack", "-adq")


def make_guarded(d, plain):
    """the same repo with the real guards and the real hooks, installed by install.sh. The guards can import what they like: every script
    of tools/, release/ and mod/shared is there, no list of them is kept"""
    shutil.copytree(plain, d, dirs_exist_ok=True)
    r = Fake(d)
    for f in subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "-z", "--", "tools/*.py", "release/*.py", "mod/shared/*.py", "tools/hooks", "tools/fastrel/quarantine.json"],
                            cwd=ROOT, capture_output=True, check=True).stdout.decode().split("\0"):
        if f and (ROOT / f).is_file() and not f.startswith("mod/shared/tests/"):
            (r.root / f).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(ROOT / f, r.root / f)
    r.write("tools/fastrel/suites.json", json.dumps({"suites": [{"id": "guard:arch", "cmd": []}, {"id": "forge:x", "cmd": []}]}, indent=1))
    r.write(".gitignore", "__pycache__/\n")
    r.commit()
    r.git("repack", "-adq")
    sh = shutil.which("sh") or str(Path(shutil.which("git")).parents[1] / "bin" / "sh.exe")
    got = subprocess.run([sh, "tools/hooks/install.sh"], cwd=r.root, capture_output=True, text=True)
    assert got.returncode == 0, got.stderr


class Fake:
    template = guarded = None  # set by main() before any test runs

    def __init__(self, root=None, template=None):
        self.root = Path(root or tempfile.mkdtemp(prefix="arch_"))
        if not root:
            shutil.copytree(template or self.template, self.root, dirs_exist_ok=True)

    def git(self, *a):
        r = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c", "core.autocrlf=false", "-c", "commit.gpgsign=false", "-c", "core.hooksPath=none",
                            *a], cwd=self.root, capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        return r.stdout

    def write(self, f, t):
        p = self.root / f
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(t, encoding="utf-8", newline="\n")

    def add(self, f, t):
        self.write(f, (self.root / f).read_text(encoding="utf-8") + t)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")

    def approve(self, words="yes, link them", to=modlinks.APPROVED):
        """an entry for every link that is blocked now"""
        p = self.root / modlinks.FILE
        d = json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}
        more = dict(date="2026-12-25", words=words) if to == modlinks.APPROVED else {}
        d.setdefault(to, []).extend({**{f: x[f] for f in modlinks.FIELDS}, **more} for x in self.links(state="blocked"))
        self.write(modlinks.FILE, modlinks.write(d))

    def links(self, **want):
        return [x for x in Engine(self.root).worktree().links if all(x[k] == v for k, v in want.items())]


def alone(test):
    """for a test that measures time: it runs when no other test does"""
    test.alone = True
    return test


class Case(unittest.TestCase):
    def setUp(self):
        self.r = Fake()
        self.addCleanup(rmtree, self.r.root)

    def one(self, **want):
        xs = self.r.links(**want)
        self.assertEqual(len(xs), 1, (want, xs))
        return xs[0]


class Kinds(Case):
    def test_clean_repo(self):
        s = Engine(self.r.root).worktree()
        self.assertEqual([report.message(x) for x in s.problems()], [])
        self.assertEqual({m["role"] for m in s.modules.values()}, {"core", "mod", "tool"})

    def test_dll(self):
        self.r.add(BETA, 'void F(void) {\n GetModuleHandleW(L"Nioh3Alpha.dll");\n GetModuleHandleW(L"Nioh3Tee.dll"); }\n')
        self.r.add(ALPHA, 'void G(void) { GetModuleHandleW(L"Nioh3Tee.dll"); }\n')
        x = self.one(kind="dll", **{"from": "Beta", "to": "Alpha"})
        self.assertEqual((x["state"], x["file"], x["line"]), ("undeclared", BETA, 4))
        self.assertIn("mod/beta/manifest.ini", x["fix"])
        self.assertEqual(self.one(kind="dll", **{"from": "Beta", "to": "Tee"})["state"], "undeclared")
        self.assertEqual(self.one(kind="dll", **{"from": "Alpha", "to": "Tee"})["state"], "declared")
        self.r.add("mod/beta/manifest.ini", "Combo=Alpha|more\nUses=Tee\n")
        self.assertEqual(self.r.links(state="undeclared"), [])

    def test_dll_unresolved(self):
        self.r.add(BETA, "void F(const wchar_t* any) { GetModuleHandleW(any); }\n")
        self.assertEqual(self.one(kind="dll", state="unresolved")["from"], "Beta")

    def test_dll_name_behind_a_helper(self):
        """the lookup line has no name (unresolved); the names given to the helper and in a table are the links"""
        self.r.add(BETA, '#define LOG_TAG "Nioh3Alpha"\nHMODULE Find(const wchar_t* base) { return GetModuleHandleW(base); }\nvoid F(void) { Find(L"Nioh3Alpha"); }\n'
                         'static const char* const kRoster[] = {"Nioh3Tee.dll", "Nioh3Beta.dll"};\n'
                         'void L(const char* s) { strcmp(s, "Nioh3Alpha"); printf("Nioh3Alpha"); }\n')
        self.assertEqual([(x["to"], x["line"], x["state"]) for x in self.r.links(kind="dll", **{"from": "Beta"}) if x["to"]],
                         [("Alpha", 5, "undeclared"), ("Tee", 6, "undeclared")])

    def test_switch(self):
        self.r.add(BETA, 'void F(const Nioh3CoreApi* c) { c->mod_flag("Alpha"); c->mod_flag("Beta"); c->mod_flag("Nope"); }\n')
        self.assertEqual([(x["name"], x["state"]) for x in self.r.links(kind="switch")], [("Nope", "broken"), ("Alpha", "undeclared")])

    def test_export_through_a_wrapper(self):
        """the Boss Rematch case: one lookup line in a wrapper, many exports at many places"""
        self.r.add(ALPHA, "__declspec(dllexport) int Nioh3Alpha_Close(void) { return 0; }\n__declspec(dllexport) int Nioh3Alpha_Dead(void) { return 0; }\n"
                          'void Own(HMODULE me) { GetProcAddress(me, "Nioh3Alpha_Open"); }\n')
        self.r.add(BETA, 'void* AlphaExport(const char* name) {\n HMODULE h = GetModuleHandleW(L"Nioh3Alpha.dll");\n return h ? GetProcAddress(h, name) : 0;\n}\n'
                         'void A(void) { AlphaExport("Nioh3Alpha_Open"); }\nvoid B(void) { AlphaExport("Nioh3Alpha_Open"); }\n'
                         'void C(void) { AlphaExport("Nioh3Alpha_Close"); }\n')
        xs = self.r.links(kind="export", **{"from": "Beta"})
        self.assertEqual([(x["to"], x["name"], x["line"], x["state"]) for x in xs],
                         [("Alpha", "Nioh3Alpha_Close", 9, "undeclared"), ("Alpha", "Nioh3Alpha_Open", 7, "undeclared"), ("Alpha", "Nioh3Alpha_Open", 8, "undeclared")])
        self.assertEqual([x["name"] for x in self.r.links(kind="export", **{"from": "Alpha"})], ["Nioh3Alpha_Dead"])  # odd: nobody looks it up
        self.assertEqual(self.one(kind="export", name="Nioh3Alpha_Dead")["state"], "odd")

    def test_export_in_a_table_and_macro(self):
        self.r.add(BETA, '#define OPEN_NAME "Nioh3Alpha_Open"\nstruct { const char* n; } t[] = { { "Nioh3Alpha_Open" } };\nvoid F(void) { Later(OPEN_NAME); }\n')
        self.assertEqual([x["line"] for x in self.r.links(kind="export", **{"from": "Beta", "to": "Alpha"})], [4, 5])

    def test_export_nobody_has(self):
        self.r.add(BETA, 'void F(void* h) { GetProcAddress(h, "Nioh3Alpha_Gone"); GetProcAddress(h, "CreateFileW"); }\n')
        self.assertEqual(self.one(kind="export", **{"from": "Beta"})["state"], "broken")

    def test_service(self):
        self.r.add(BETA, 'void F(const Nioh3CoreApi* c) { c->svc_get("tee", 1);\n c->svc_get("nothere", 1); }\n')
        self.assertEqual(self.one(kind="service", **{"from": "Beta", "to": "Tee"})["state"], "undeclared")
        self.assertEqual(self.one(kind="service", name="nothere")["state"], "broken")
        self.r.add("mod/beta/manifest.ini", "Uses=Tee\n")
        self.assertEqual(self.one(kind="service", **{"from": "Beta", "to": "Tee"})["state"], "declared")

    def test_a_service_core_itself_publishes(self):
        self.r.add("mod/n3engine/src/core.cpp", 'void P(const char* any) { g_api.svc_publish("modules", 1, 0); g_api.svc_publish(any, 1, 0); }\n')
        self.r.add(BETA, 'void F(const Nioh3CoreApi* c) { c->svc_get("modules", 1);\n c->svc_get("modulez", 1); }\n')
        self.assertEqual(self.one(kind="service", name="modules")["state"], "declared")
        self.assertEqual(self.one(kind="service", name="modulez")["state"], "broken")

    def test_service_without_a_user(self):
        x = self.one(kind="service", name="tee")
        self.assertEqual((x["from"], x["to"], x["state"]), ("Tee", "", "odd"))

    def test_ctx(self):
        self.r.add(ALPHA, 'void W(const Nioh3CoreApi* c) { c->ctx_set(KEY_HP, 1); c->ctx_set("alpha.raw", 1); c->ctx_set("alpha.lonely", 1); }\n')
        self.r.add(BETA, 'void R(const Nioh3CoreApi* c) { c->ctx_get(KEY_HP, 0); c->ctx_get("alpha.raw", 0); c->ctx_get("beta.nowriter", 0); }\n'
                         "void U(const Nioh3CoreApi* c, const char* k) { c->ctx_get(k, 0); }\n")
        got = {x["name"]: x["state"] for x in self.r.links(kind="ctx")}
        self.assertEqual({k: got.get(k) for k in ("alpha.hp", "alpha.raw", "alpha.lonely", "beta.nowriter")},
                         {"alpha.hp": "blocked", "alpha.raw": "undeclared", "alpha.lonely": "odd", "beta.nowriter": "broken"})
        self.assertIn("unresolved", got.values())

    def test_ctx_the_loader_writes(self):
        self.r.add("mod/n3engine/src/core.cpp", '__declspec(dllexport) void* Nioh3Core_GetApi(int v) { return 0; }\n'
                   'void Done(const Nioh3CoreApi* c, const char* k) { c->ctx_set(KEY_HP, 1); c->ctx_set("core.raw", 1); c->ctx_set(k, 1); }\n')
        self.r.add(BETA, 'void R(const Nioh3CoreApi* c) { c->ctx_get(KEY_HP, 0); c->ctx_get("core.raw", 0); c->ctx_get("beta.nowriter", 0); }\n')
        got = {x["name"]: (x["to"], x["state"]) for x in self.r.links(kind="ctx", **{"from": "Beta"})}
        self.assertEqual(got, {"alpha.hp": ("core", "declared"), "core.raw": ("core", "undeclared"), "beta.nowriter": ("", "broken")})

    def test_page(self):
        self.r.add(ALPHA, 'void P(const Nioh3CoreApi* c) { c->svc_publish("page.Alpha", 1, 0); }\n')
        self.r.add(BETA, 'void Q(const Nioh3CoreApi* c) { c->svc_get("page.Alpha", 1); c->svc_get("page.Gone", 1); }\n')
        self.assertEqual(self.one(kind="page", **{"from": "Beta", "to": "Alpha"})["state"], "blocked")
        self.r.add("mod/tools/tee/tee.c", 'void Q(const Nioh3CoreApi* c) { c->svc_get("page.Alpha", 1); }\n')
        self.assertEqual(self.one(kind="page", **{"from": "Tee", "to": "Alpha"})["state"], "declared")  # the menu is a tool
        self.assertEqual(self.one(kind="page", name="page.Gone")["state"], "broken")

    def test_manifest(self):
        self.r.add("mod/beta/manifest.ini", "Uses=Nobody\nCombo=Alpha|a bonus\n")
        self.assertEqual(self.one(kind="manifest", name="Uses=Nobody")["state"], "undeclared")
        self.assertEqual(self.one(kind="manifest", name="Combo=Alpha")["state"], "blocked")
        self.r.approve()
        self.assertEqual(self.one(kind="manifest", name="Combo=Alpha")["state"], "odd")  # no link in the code
        self.assertEqual(self.one(kind="manifest", name="Uses=Tee")["state"], "odd")
        self.r.add(BETA, 'int G(void) { return N3ComboIsOn(&s, g_core, "Beta", "Tee", 0); }\n')  # another combo's switch is no proof
        self.assertEqual(self.one(kind="manifest", name="Combo=Alpha")["state"], "odd")
        self.r.add(BETA, 'int H(void) { return N3ComboIsOn(&s, g_core, "Beta", "Alpha", 0); }\n')  # a combo through a tool: the code asks its switch
        self.assertEqual(self.one(kind="manifest", name="Combo=Alpha")["state"], "declared")

    def test_module_on_hold(self):
        """manifest.hold.ini (built, not in a release list yet) declares links as manifest.ini does; beside a manifest.ini it counts for nothing"""
        self.r.add(BETA, 'void F(const Nioh3CoreApi* c) { c->svc_get("tee", 1);\n GetModuleHandleW(L"Nioh3Tee.dll");\n GetModuleHandleW(L"Nioh3Alpha.dll"); }\n')
        held = FILES["mod/beta/manifest.ini"]
        (self.r.root / "mod/beta/manifest.ini").rename(self.r.root / "mod/beta/manifest.hold.ini")
        bad = [(x["kind"], x["to"]) for x in self.r.links(state="undeclared")]
        self.assertEqual(sorted(bad), [("dll", "Alpha"), ("dll", "Tee"), ("service", "Tee")])  # on hold is no exemption
        self.assertIn("mod/beta/manifest.hold.ini", self.one(kind="service", **{"from": "Beta", "to": "Tee"})["fix"])
        self.r.write("mod/beta/manifest.hold.ini", held + "Uses=Tee\nCombo=Alpha|more\n")
        self.assertEqual(self.r.links(state="undeclared"), [])
        self.assertEqual(self.one(kind="manifest", name="Uses=Tee", **{"from": "Beta"})["file"], "mod/beta/manifest.hold.ini")
        self.r.write("mod/beta/manifest.ini", held)  # shipping again: only this file is read
        self.assertEqual(sorted((x["kind"], x["to"]) for x in self.r.links(state="undeclared")), sorted(bad))

    def test_file(self):
        self.r.add(BETA, 'const wchar_t* a = L"Nioh3Alpha.ini";\nconst wchar_t* b = L"Nioh3Beta.log";\nconst char* c = "see Nioh3Alpha.log for more";\n')
        x = self.one(kind="file", **{"from": "Beta"})
        self.assertEqual((x["to"], x["name"], x["state"], x["line"]), ("Alpha", "Nioh3Alpha.ini", "undeclared", 3))

    def test_source(self):
        self.r.write("mod/alpha/calc.h", "int calc;\n")
        self.r.add(ALPHA, '#include "calc.h"\n')
        self.r.add(BETA, '#include "../alpha/calc.h"\n')
        xs = self.r.links(kind="source", **{"from": "Beta", "to": "Alpha"})
        self.assertTrue(xs and all(x["state"] == "undeclared" for x in xs), xs)
        self.assertIn((BETA, 3), {(x["file"], x["line"]) for x in xs})

    def test_a_shared_source_cannot_be_listed_away(self):
        """no file accepts a rule-12 violation: a list in the shape the guard once read changes nothing, committed or not"""
        self.r.write("mod/alpha/calc.h", "int calc;\n")
        self.r.add(ALPHA, '#include "calc.h"\n')
        self.r.add(BETA, '#include "../alpha/calc.h"\n')
        eng = Engine(self.r.root)
        pl = eng.planner(eng.repo.worktree())
        self.assertTrue(pl["rb"] and pl["inc"])
        bad = sorted(x.key for x in self.r.links(kind="source", state="undeclared"))
        self.r.write("tools/fastrel/isolation_allow.json", json.dumps({"rebuild": pl["rb"], "include": pl["inc"]}))
        self.assertEqual(sorted(x.key for x in self.r.links(kind="source", state="undeclared")), bad)
        self.r.commit()
        cur, old, name = arch.with_base(Engine(self.r.root), "HEAD")
        self.assertEqual(sorted(x.key for x in report.problems(cur, report.news(cur, old)[0]) if x["kind"] == "source"), bad)

    def test_a_file_named_by_a_generator_bat(self):
        """a file only a module's own generator .bat names belongs to that module's build, not to everybody's"""
        self.r.write("mod/loading/look.hlsl", "float4 main() : SV_Target { return 1; }\n")
        self.r.write("mod/Nioh3EngineFix/tools/gen.bat", 'cd /d "%~dp0.."\nfxc /Fh build\\look.h ..\\loading\\look.hlsl\n')
        eng = Engine(self.r.root)
        pl = eng.planner(eng.repo.worktree())
        self.assertNotIn("mod/loading/look.hlsl", pl["rb"])
        self.assertEqual([m for m, ins in pl["ins"].items() if "mod/loading/look.hlsl" in ins], ["Nioh3EngineFix"])

    def test_feature(self):
        self.r.add("mod/perf/perf.cpp", '#include "../loading/loading.h"\n')
        x = self.one(kind="feature")
        self.assertEqual((x["from"], x["to"], x["state"], x["line"]), ("feature:perf", "feature:loading", "undeclared", 2))
        self.r.write("mod/shared/feature_deps.json", '{"allowed": {"perf": ["loading/loading.h", "loading/old.h"]}}')
        self.assertEqual(sorted(x["state"] for x in self.r.links(kind="feature")), ["declared", "odd"])

    def test_feature_of_shared_code(self):
        """the build's gate looks at a source file of mod/common like at any other (clinc.feature_check)"""
        self.r.write("mod/common/client.cpp", '#include "../loading/loading.h"\n')
        self.r.add("mod/Nioh3EngineFix/build.bat", "py ..\\shared\\clinc.py cl /c ..\\common\\client.cpp\n")
        self.assertEqual({x["state"] for x in self.r.links(kind="feature", **{"from": "feature:common"})}, {"undeclared"})
        self.r.write("mod/shared/feature_deps.json", '{"allowed": {"common": ["loading/loading.h"]}}')
        self.assertEqual({x["state"] for x in self.r.links(kind="feature")}, {"declared"})

    def test_hook(self):
        for f in (ALPHA, BETA):
            self.r.add(f, "void H(const Nioh3CoreApi* c) { c->hook_claim(g_base + 0x123456, 0); }\n")
        xs = self.r.links(kind="hook", state="odd")
        self.assertEqual([(x["from"], x["to"], x["name"]) for x in xs], [("Alpha", "Beta", "+123456")])

    def test_a_pipe_two_mods_name(self):
        name = '"' + r"\\\\.\\pipe\\nioh3alpha" + '"'
        self.r.add(ALPHA, f"void S(void) {{ CreateNamedPipeW(L{name}, 3); }}\n")
        self.assertEqual(self.r.links(kind="object"), [])  # its own
        self.r.add(BETA, f"void C(void) {{ CreateFileA({name}, 3); }}\n")
        x = self.one(kind="object")
        self.assertEqual((x["from"], x["to"], x["name"], x["state"], x["to_file"]), ("Beta", "Alpha", r"\\.\pipe\nioh3alpha", "undeclared", ALPHA))

    def test_shared_code_counts_for_who_builds_it(self):
        self.r.write("mod/common/ask.h", 'static void Ask(const Nioh3CoreApi* c) { c->svc_get("tee", 1); }\n')
        self.r.add(BETA, '#include "../common/ask.h"\nvoid Z(void) { Ask(0); }\n')
        self.assertEqual([x["from"] for x in self.r.links(kind="service", to="Tee")], ["Beta"])

    def test_comments_strings_and_tests_are_no_links(self):
        self.r.add(BETA, '// GetModuleHandleW(L"Nioh3Alpha.dll")\nconst char* s = "GetModuleHandleW(L\\"Nioh3Alpha.dll\\")";\n')
        self.r.write("mod/beta/tests/t.c", 'void F(void) { GetModuleHandleW(L"Nioh3Alpha.dll"); }\n')
        self.assertEqual(self.r.links(kind="dll"), [])


UNDECLARED = 'void New(void) { GetModuleHandleW(L"Nioh3Alpha.dll"); }\n'
UNDECLARED_TOOL = 'void Too(void) { GetModuleHandleW(L"Nioh3Tee.dll"); }\n'


# a link from Beta to Alpha, its name hidden in one way each: {way: (kind, code)}. The name must be followed to the link
HIDDEN = {
    "a table row": ("switch", 'struct Row { const char* mod; int n; };\nstatic const Row kRows[] = {{"Beta", 1}, {"Alpha", 2}};\n'
                              'void F(const Nioh3CoreApi* c) { for (int i = 0; i < 2; ++i) c->mod_flag(kRows[i].mod); }\n'),
    "a range loop over a table": ("switch", 'struct Row { const char* mod; int n; };\nstatic const Row kRows[] = {{"Alpha", 2}};\n'
                                            'void F(const Nioh3CoreApi* c) { for (const Row& r : kRows) c->mod_flag(r.mod); }\n'),
    "an argument through two helpers": ("switch", 'int On(const Nioh3CoreApi* c, const char* who) { return *c->mod_flag(who); }\n'
                                                  'int Both(const Nioh3CoreApi* c, const char* a) { return On(c, a); }\nvoid F(const Nioh3CoreApi* c) { Both(c, "Alpha"); }\n'),
    "a field of an argument": ("switch", 'struct Info { const char* name; int v; };\nint On(const Nioh3CoreApi* c, const Info& i) { return *c->mod_flag(i.name); }\n'
                                         'void F(const Nioh3CoreApi* c) { static const Info k = {"Alpha", 1}; On(c, k); }\n'),
    "a constant": ("switch", 'constexpr const char* kWho = "Alpha";\nvoid F(const Nioh3CoreApi* c) { c->mod_flag(kWho); }\n'),
    "a macro": ("switch", '#define WHO "Alpha"\nvoid F(const Nioh3CoreApi* c) { c->mod_flag(WHO); }\n'),
    "a default argument": ("dll", 'HMODULE Find(const wchar_t* dll = L"Nioh3Alpha.dll") { return GetModuleHandleW(dll); }\nvoid F(void) { Find(); }\n'),
    "a text put together": ("dll", 'void F(const std::wstring& dir) { std::wstring p = dir; p += L"Nioh3Alpha.dll"; LoadLibraryW(p.c_str()); }\n'),
    "a prefix and a name": ("dll", 'HMODULE Find(const std::wstring& n) { return GetModuleHandleW((L"Nioh3" + n + L".dll").c_str()); }\nvoid F(void) { Find(L"Alpha"); }\n'),
    "a name in a printed text": ("dll", 'HMODULE Find(const wchar_t* n) { wchar_t p[99]; swprintf(p, 99, L"Nioh3%s.dll", n); return GetModuleHandleW(p); }\nvoid F(void) { Find(L"Alpha"); }\n'),
    "a name a function puts together": ("dll", 'std::wstring Full(const std::wstring& n) { return L"Nioh3" + n + L".dll"; }\nvoid F(void) { GetModuleHandleW(Full(L"Alpha").c_str()); }\n'),
    "a lambda": ("switch", 'void F(const Nioh3CoreApi* c) { auto on = [&](const char* who) { return *c->mod_flag(who); }; on("Alpha"); }\n'),
    "a service from a field": ("service", 'struct Part { const char* svc; };\nstatic const Part kPart = {"alphasvc"};\nvoid F(const Nioh3CoreApi* c) { c->svc_get(kPart.svc, 1); }\n'),
    "a ctx key from a helper": ("ctx", 'int64_t Get(const Nioh3CoreApi* c, const char* k) { return c->ctx_get(k, 0); }\nvoid F(const Nioh3CoreApi* c) { Get(c, "alpha.raw"); }\n'),
}
ALPHA_OFFERS = 'void Offers(const Nioh3CoreApi* c) { c->svc_publish("alphasvc", 1, 0); c->ctx_set("alpha.raw", 1); }\n'


class Names(Case):
    """a name that does not stand at the call itself is followed to where it comes from"""

    def test_every_hidden_link_is_found_and_fails_the_check(self):
        self.r.add(ALPHA, ALPHA_OFFERS)
        self.r.commit()
        clean = self.r.links()
        for way, (kind, code) in HIDDEN.items():
            with self.subTest(way):
                self.r.write(BETA, FILES[BETA] + code)
                xs = self.r.links(kind=kind, **{"from": "Beta", "to": "Alpha"})
                self.assertEqual({x["state"] for x in xs}, {"undeclared"}, xs)
                self.assertEqual(self.r.links(kind=kind, state="unresolved"), [])
                rc, said = New.run_cli(self, "check")
                self.assertEqual(rc, 1)
                self.assertIn("UNDECLARED", said)
        self.r.write(BETA, FILES[BETA])
        self.assertEqual(sorted(x.key for x in self.r.links()), sorted(x.key for x in clean))

    def test_a_modules_own_switch_is_no_link(self):
        """one shared helper, built into both: each asks for itself, and that is no link and nothing unknown"""
        self.r.write("mod/common/gate.h", 'static const Nioh3CoreApi* g_c;\nstatic int GateOn(const char* who) { return *g_c->mod_flag(who); }\n')
        for f, n in ((ALPHA, "Alpha"), (BETA, "Beta")):
            self.r.add(f, f'#include "../common/gate.h"\nvoid G(void) {{ GateOn("{n}"); }}\n')
        self.assertEqual(self.r.links(kind="switch"), [])
        self.r.add(BETA, 'void H(void) { GateOn("Alpha"); }\n')  # and the one that asks for another mod is seen
        self.assertEqual(self.one(kind="switch")["state"], "undeclared")

    def test_what_only_the_running_game_knows_is_one_line_per_helper(self):
        self.r.write("mod/common/any.h", 'static HMODULE Any(int i) { wchar_t n[99]; ReadFile(g_f, n, 99, 0, 0); return GetModuleHandleW(n); }\n'
                                         'static HMODULE More(void) { wchar_t n[99]; ReadFile(g_f, n, 99, 0, 0); GetModuleHandleW(n); return GetModuleHandleW(n + 1); }\n')
        for f in (ALPHA, BETA):
            self.r.add(f, '#include "../common/any.h"\nvoid G(void) { Any(1); More(); }\n')
        xs = {x["name"]: x for x in self.r.links(state="unresolved")}
        self.assertEqual(sorted(xs), ["Any", "More"])
        self.assertEqual([(x["mods"], len(x["places"])) for x in (xs["Any"], xs["More"])], [(["Alpha", "Beta"], 1), (["Alpha", "Beta"], 2)])
        self.assertIn("Alpha, Beta -> (unknown)", report.what(xs["Any"]))

    def test_hook_addresses(self):
        """the same address, reached by a number in one mod and in another way in the other, is one address"""
        self.r.write("mod/shared/sites_gen.h", 'struct Def { const char* name; const char* native; unsigned rva; const char* pattern; };\n'
                                               'static const Def kDefs[] = {\n {"JumpSite", "Player::Jump", 0x123456, "48 8B C4 48 89 58 08 57 48 83 EC 20 48 8B D9"},\n'
                                               ' {"RunSite", 0, 0x223344, "40 53 48 83 EC 30 48 8B D9 E8 11 22"},\n};\n')
        self.r.add(ALPHA, "void H(const Nioh3CoreApi* c) { c->hook_claim(g_base + 0x123456, 0); }\n")
        sites = '#include "../shared/sites_gen.h"\nuintptr_t Site(const char* n) { for (const Def& d : kDefs) if (!strcmp(d.name, n)) return g_base + d.rva; return 0; }\n'
        ways = {"a table": 'static const unsigned kAt[] = {0x999990, 0x123456};\nvoid H(const Nioh3CoreApi* c) { for (int i = 0; i < 2; ++i) c->hook_claim(g_base + kAt[i], 0); }\n',
                "a constant": 'enum { RVA_JUMP = 0x123456 };\nvoid H(const Nioh3CoreApi* c) { c->hook_claim(g_base + RVA_JUMP, 0); }\n',
                "a helper": 'void Put(const Nioh3CoreApi* c, uintptr_t rva) { c->hook_claim(g_base + rva, 0); }\nvoid H(const Nioh3CoreApi* c) { Put(c, 0x123456); }\n',
                "the name of a site": sites + 'void H(const Nioh3CoreApi* c) { c->hook_claim(Site("JumpSite"), 0); }\n',
                "a function of the game's scripts": sites + 'void H(const Nioh3CoreApi* c) { c->hook_claim(Site("Player::Jump"), 0); }\n',
                "a byte pattern": 'uintptr_t Find(const char* bytes);\nvoid H(const Nioh3CoreApi* c) { c->hook_claim(Find("48 8B C4 48 89 58 08 57 48 83 EC 20 48 8B D9"), 0); }\n'}
        for way, code in ways.items():
            with self.subTest(way):
                self.r.write(BETA, FILES[BETA] + code)
                self.assertIn(("Alpha", "Beta", "+123456"), [(x["from"], x["to"], x["name"]) for x in self.r.links(kind="hook", state="odd")])

    def test_an_export_macro_that_says_static_exports_nothing(self):
        """one header, two mods: EXP is dllexport in Alpha and static in Beta"""
        self.r.write("mod/common/both.h", "EXP int Nioh3Alpha_Both(void) { return 1; }\n")
        self.r.add(ALPHA, '#define EXP __declspec(dllexport)\n#include "../common/both.h"\n')
        self.r.add(BETA, '#define EXP static\n#include "../common/both.h"\n')
        self.assertEqual([x["from"] for x in self.r.links(kind="export", name="Nioh3Alpha_Both")], ["Alpha"])

    def test_offered_to_others(self):
        """said where it is declared: shown as that, no longer odd. It is no leave to use it: a mod that does is undeclared as before"""
        self.r.add(ALPHA, "__declspec(dllexport) int Nioh3Alpha_Api(void) { return 1; }  // offered to others: how many\n"
                          "__declspec(dllexport) int Nioh3Alpha_Old(void) { return 1; }  // offered to others:\n")
        self.r.add("mod/shared/abi/keys_abi.h", '#define TEE_SVC "tee"  // offered to others: the tee\n')
        x = self.one(kind="export", name="Nioh3Alpha_Api")
        self.assertEqual((x["state"], x["why"]), ("offered", "offered to others: how many"))
        self.assertEqual(self.one(kind="export", name="Nioh3Alpha_Old")["state"], "odd")  # without a reason it says nothing
        self.assertEqual(self.one(kind="service", name="tee")["state"], "offered")
        self.r.add(BETA, 'void F(void* h) { GetProcAddress(h, "Nioh3Alpha_Api"); }\n')
        self.assertEqual(self.one(kind="export", name="Nioh3Alpha_Api")["state"], "undeclared")

    def test_files_without_a_module(self):
        """an earlier mod's files belong to the module that took its place; a file only shared code names is the shared code's own"""
        self.r.write("mod/alpha/ship.ini", "[Ship]\nReplaces=Gamma, Delta\n")
        self.r.add(ALPHA, 'const wchar_t* a = L"Nioh3Gamma.ini";\n')
        self.assertEqual(self.r.links(kind="file"), [])
        self.r.add(BETA, 'const wchar_t* a = L"Nioh3Delta_rows.tsv";\nconst wchar_t* b = L"Nioh3Nobody.txt";\n')
        self.assertEqual({(x["to"], x["name"], x["state"]) for x in self.r.links(kind="file")},
                         {("Alpha", "Nioh3Delta_rows.tsv", "undeclared"), ("", "Nioh3Nobody.txt", "odd")})
        self.r.write(BETA, FILES[BETA] + '#include "../shared/quiet.h"\n')
        self.r.write("mod/shared/quiet.h", 'static const wchar_t* kQuiet = L"Nioh3Quiet.txt";\n')
        self.assertEqual([(x["name"], x["state"]) for x in self.r.links(kind="file")], [("Nioh3Quiet.txt", "declared")])


class New(Case):
    def run_cli(self, *a):
        old, out = arch.ROOT, io.StringIO()
        arch.ROOT = self.r.root
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                rc = arch.main(list(a))
        finally:
            arch.ROOT = old
        return rc, out.getvalue()

    def test_diff_against_the_main_branch(self):
        self.r.git("checkout", "-q", "-b", "feat/x")
        self.r.add(BETA, UNDECLARED)
        self.r.commit()
        rc, out = self.run_cli("diff")
        self.assertEqual(rc, 0)
        self.assertIn(f"{BETA}:3: warning: NEW UNDECLARED link: Beta -> Alpha", out)
        self.assertIn("since main: 1 added (1 a problem), 0 removed", out)
        self.r.add(BETA, "\n\n")  # other lines move, no new link
        rc, out = self.run_cli("diff", "HEAD")
        self.assertIn("since HEAD: 0 added", out)
        self.r.write(BETA, FILES[BETA])
        self.assertIn("- gone: Beta -> Alpha", self.run_cli("diff", "HEAD")[1])

    def test_moved_code_is_not_new(self):
        self.r.add(BETA, UNDECLARED)
        self.r.commit()
        self.r.write(BETA, "\n\n\n" + FILES[BETA] + UNDECLARED)
        self.assertIn("0 added", self.run_cli("diff", "HEAD")[1])

    def test_a_lost_declaration_is_new(self):
        self.r.add(ALPHA, 'void G(void) { GetModuleHandleW(L"Nioh3Tee.dll"); }\n')
        self.r.commit()
        self.r.write("mod/alpha/manifest.ini", FILES["mod/alpha/manifest.ini"].replace("Uses=Tee\n", ""))
        self.assertIn("1 a problem", self.run_cli("diff", "HEAD")[1])

    def test_check(self):
        self.assertEqual(self.run_cli("check")[0], 0)
        self.r.add(BETA, UNDECLARED)
        self.assertEqual(self.run_cli("check")[0], 1)
        self.assertEqual(self.run_cli("check", "--new")[0], 1)
        self.r.commit()
        rc, out = self.run_cli("check", "--new", "--base", "HEAD")
        self.assertEqual(rc, 0)
        self.assertIn("1 problem were there at HEAD already".replace("were", "was"), out)
        self.assertEqual(self.run_cli("check", "--base", "HEAD")[0], 1)
        self.assertIn("links with a problem from before HEAD: 1", self.run_cli("diff", "HEAD", "--brief")[1])  # fastrel's summary
        self.assertEqual(self.run_cli("check", "--base", "no-such-ref")[0], 2)

    def test_links_json_and_filters(self):
        self.r.add(BETA, UNDECLARED)
        rc, out = self.run_cli("links", "--json", "-m", "beta", "-k", "dll")
        self.assertEqual([(x["from"], x["to"]) for x in json.loads(out)], [("Beta", "Alpha")])
        self.assertIn("0 links", self.run_cli("links", "-k", "dll", "--at", "HEAD")[1])

    def test_mod_to_mod(self):
        self.r.add(ALPHA, 'void P(const Nioh3CoreApi* c) { c->svc_publish("page.Alpha", 1, 0); c->svc_get("tee", 1); }\n')
        self.r.add("mod/tools/tee/tee.c", 'void Q(const Nioh3CoreApi* c) { c->svc_get("page.Alpha", 1); c->mod_flag("Alpha"); }\n')
        rc, out = self.run_cli("links", "--mods")
        self.assertEqual((rc, out.strip()), (0, "No problems between mods. 0 declared combos\nLinks from one mod to another: none"))  # a menu page and a tool are not mod to mod
        self.r.add(BETA, UNDECLARED)
        out = self.run_cli("links", "--mods")[1]
        self.assertIn("1 problem between mods, in 1 pair", out)
        self.assertIn("Alpha + Beta: no combo declared", out)
        self.r.add("mod/beta/manifest.ini", "Combo=Alpha|double jump\n")
        out = self.run_cli("links", "--mods")[1]
        self.assertIn("2 problems between mods, in 1 pair", out)  # declared, and still without the owner's yes
        self.assertIn("(2 blocked, 0 approved, 0 old and not yet decided): Beta -> Alpha", out)
        self.r.approve()
        out = self.run_cli("links", "--mods")[1]
        self.assertIn("(0 blocked, 2 approved, 0 old and not yet decided): Beta -> Alpha", out)
        self.assertIn("No problems between mods. 1 declared combo", out)
        self.assertIn("Alpha + Beta: double jump", out)
        self.r.add("mod/beta/beta.c", 'const wchar_t* a = L"Nioh3Alpha.ini";\n')
        pairs = report.mod_pairs(Engine(self.r.root).worktree())
        self.assertEqual([(p["a"], p["b"], p["group"], p["gives"], p["bad"]) for p in pairs], [("Alpha", "Beta", "problem", ["double jump"], 1)])
        kinds = {x["kind"] for x in json.loads(self.run_cli("links", "--mods", "--json")[1])}
        self.assertEqual(kinds, {"dll", "manifest", "file"})

    def test_a_tool_and_a_part_are_not_mods(self):
        """Tool=1 in its manifest makes a module a tool; Engine Fix's extra DLLs count as Engine Fix"""
        self.r.write("mod/framepacing/build.bat", "cl /LD fp.c\n")
        self.r.write("mod/framepacing/fp.c", 'void F(void) { GetModuleHandleW(L"Nioh3EngineFix.dll"); GetModuleHandleW(L"Nioh3Alpha.dll"); }\n')
        self.r.write("tools/fastrel/owners.json", FILES["tools/fastrel/owners.json"].replace('"alpha":', '"framepacing": ["mod/framepacing/"], "alpha":'))
        self.r.write("mod/shared/n3modlist.h", 'static const X k[] = {{L"Nioh3Alpha", L"Alpha"}, {L"Nioh3FramePacing", L"FramePacing"}};\n')
        pairs = report.mod_pairs(Engine(self.r.root).worktree())
        self.assertEqual([(p["a"], p["b"]) for p in pairs], [("Alpha", "EngineFix")])
        self.r.add("mod/alpha/manifest.ini", "Tool=1\n")
        self.assertEqual(report.mod_pairs(Engine(self.r.root).worktree()), [])

    def test_explain(self):
        self.r.add(ALPHA, 'void G(const Nioh3CoreApi* c) { c->svc_get("tee", 1); }\n')
        rc, out = self.run_cli("explain", "tee")
        self.assertEqual(rc, 0)
        self.assertIn("Alpha gets no answer when it asks Core for tee", out)
        self.assertEqual(self.run_cli("explain", "zzz")[0], 2)

    def test_hook_looks_at_what_is_staged(self):
        hook = lambda: self.run_cli("hook")
        self.r.add(BETA, UNDECLARED)
        self.assertEqual(hook()[0], 0)  # not staged
        self.r.git("add", "-A")
        rc, out = hook()
        self.assertEqual(rc, 1)
        self.assertIn("NEW UNDECLARED", out)
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"] + "Combo=Alpha|more\n")
        self.r.approve()
        self.assertEqual(hook()[0], 1)  # neither the declaration nor the approval is in the commit yet
        self.r.git("add", "-A")
        rc, out = hook()
        self.assertEqual(rc, 0)
        self.assertIn("NEW link: Beta -> Alpha", out)

    def test_hook_refuses_an_older_undeclared_lookup_until_it_is_fixed(self):
        self.r.add(BETA, UNDECLARED)
        self.r.git("add", "-A")
        self.r.commit()
        self.r.add(ALPHA, "int more;\n")
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1, out)
        self.assertIn("1 older problem, not from this commit", out)
        self.assertIn("UNDECLARED link: Beta -> Alpha", out)
        self.assertNotIn("NEW UNDECLARED", out)
        self.r.write(BETA, FILES[BETA])  # the fix itself can be committed
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 0, out)

    def conflict(self, side, main):
        """a merge of branch `side` into main that stops on a conflict in shared.h, resolved by hand and staged"""
        self.r.write("mod/shared/shared.h", "int v = 0;\n")
        self.r.commit()
        self.r.git("checkout", "-q", "-b", "side")
        self.r.write("mod/shared/shared.h", "int v = 1;\n")
        side()
        self.r.commit()
        self.r.git("checkout", "-q", "main")
        self.r.write("mod/shared/shared.h", "int v = 2;\n")
        main()
        self.r.commit()
        with self.assertRaises(AssertionError):
            self.r.git("merge", "side")
        self.assertIn("<<<<<<<", (self.r.root / "mod/shared/shared.h").read_text(encoding="utf-8"))
        self.r.write("mod/shared/shared.h", "int v = 3;\n")

    def test_hook_refuses_a_merge_that_brings_an_old_problem(self):
        self.conflict(lambda: self.r.add(BETA, UNDECLARED), lambda: None)
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1, out)
        self.assertIn("1 older problem, not from this commit", out)
        self.r.add(ALPHA, 'const wchar_t* a = L"Nioh3Beta.ini";\n')  # added while resolving: in neither branch
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1, out)
        self.assertIn("NEW UNDECLARED link: Alpha -> Beta", out)
        self.assertNotIn("NEW UNDECLARED link: Beta -> Alpha", out)

    def test_hook_refuses_a_problem_the_merge_makes(self):
        """main uses the tool and declares it; the branch dropped the unused declaration: each is fine, joined they are not"""
        self.conflict(lambda: self.r.write("mod/alpha/manifest.ini", FILES["mod/alpha/manifest.ini"].replace("Uses=Tee\n", "")),
                      lambda: self.r.add(ALPHA, 'void G(void) { GetModuleHandleW(L"Nioh3Tee.dll"); }\n'))
        eng = Engine(self.r.root)
        self.assertEqual([eng.scan(eng.repo.ref(ref)).problems() for ref in ("HEAD", "side")], [[], []])
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1, out)
        self.assertIn("NEW UNDECLARED link: Alpha -> Tee", out)

    def test_hook_refuses_older_problems_of_other_kinds(self):
        self.r.add(BETA, 'const wchar_t* a = L"Nioh3Alpha.ini";\n')
        self.r.commit()
        self.r.add(ALPHA, "int more;\n")
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1, out)
        self.assertIn("1 older problem, not from this commit", out)


READS_HP = 'void R(const Nioh3CoreApi* c) { c->ctx_get(KEY_HP, 0); }\n'
WRITES_HP = 'void W(const Nioh3CoreApi* c) { c->ctx_set(KEY_HP, 1); }\n'


class ModToMod(Case):
    """one mod uses another: stopped in every form, until exactly this link is in the list"""
    run_cli = New.run_cli
    COMBO = "Combo=Alpha|more\n"
    FORMS = {  # form: (kind, what Alpha gets, what Beta gets, Beta's manifest line)
        "key": ("ctx", WRITES_HP, READS_HP, ""),
        "service": ("service", 'void P(const Nioh3CoreApi* c) { c->svc_publish("alpha", 1, 0); }\n', 'void F(const Nioh3CoreApi* c) { c->svc_get("alpha", 1); }\n', COMBO),
        "export": ("export", "", 'void F(void* h) { GetProcAddress(h, "Nioh3Alpha_Open"); }\n', COMBO),
        "dll": ("dll", "", 'void New(void) { GetModuleHandleW(L"Nioh3Alpha.dll"); }\n', COMBO),
        "switch": ("switch", "", 'void F(const Nioh3CoreApi* c) { c->mod_flag("Alpha"); }\n', COMBO),
        "page": ("page", 'void P(const Nioh3CoreApi* c) { c->svc_publish("page.Alpha", 1, 0); }\n', 'void F(const Nioh3CoreApi* c) { c->svc_get("page.Alpha", 1); }\n', ""),
        "combo": ("manifest", "", "", COMBO),
    }

    def put(self, form):
        kind, alpha, beta, line = self.FORMS[form]
        self.r.add(ALPHA, alpha)
        self.r.add(BETA, beta)
        self.r.add("mod/beta/manifest.ini", line)
        return kind

    def test_every_form_is_blocked_and_one_yes_lets_it_through(self):
        clean = {f: (self.r.root / f).read_text(encoding="utf-8") for f in (ALPHA, BETA, "mod/beta/manifest.ini")}
        for form in self.FORMS:
            with self.subTest(form):
                for f, t in clean.items():
                    self.r.write(f, t)
                (self.r.root / modlinks.FILE).unlink(missing_ok=True)
                kind = self.put(form)
                rc, out = self.run_cli("check")
                self.assertEqual(rc, 1, out)
                self.assertIn((kind, "blocked"), {(x["kind"], x["state"]) for x in self.r.links(**{"from": "Beta", "to": "Alpha"})})
                self.assertIn(modlinks.AI, out)
                self.assertNotIn("No undeclared", out)
                self.r.approve()
                rc, out = self.run_cli("check")
                self.assertEqual(rc, 0, out)
                self.assertIn("approved, 0 old and not yet decided): Beta -> Alpha", out)  # said also when all is well

    def test_a_file_of_another_mod_stays_refused_with_or_without_a_yes(self):
        self.r.add(BETA, 'const wchar_t* a = L"Nioh3Alpha.ini";\n')
        self.assertEqual(self.one(kind="file")["state"], "undeclared")
        self.r.write(modlinks.FILE, modlinks.write({"approved": [dict({f: self.one(kind="file")[f] for f in modlinks.FIELDS}, date="2026-12-25", words="yes")]}))
        self.assertEqual(self.run_cli("check")[0], 1)

    def test_a_tool_needs_no_yes(self):
        self.r.add(BETA, 'void F(const Nioh3CoreApi* c) { c->svc_get("tee", 1); GetModuleHandleW(L"Nioh3Tee.dll"); }\n')
        self.r.add("mod/beta/manifest.ini", "Uses=Tee\n")
        rc, out = self.run_cli("check")
        self.assertEqual(rc, 0, out)
        self.assertIn("Links from one mod to another: none", out)

    def test_a_yes_is_for_one_link_only(self):
        self.put("key")
        self.r.approve()
        self.r.add("mod/shared/abi/keys_abi.h", '#define KEY_KI "alpha.ki"\n')
        self.r.add(ALPHA, 'void W2(const Nioh3CoreApi* c) { c->ctx_set(KEY_KI, 1); }\n')
        self.r.add(BETA, 'void R2(const Nioh3CoreApi* c) { c->ctx_get(KEY_KI, 0); }\n')
        self.assertEqual([x["name"] for x in self.r.links(state="blocked")], ["alpha.ki"])

    def test_a_broken_entry_approves_nothing(self):
        self.put("key")
        good = dict({f: self.one(kind="ctx", state="blocked")[f] for f in modlinks.FIELDS}, date="2026-12-25", words="yes")
        for d in (dict(good, name="*"), dict(good, name="alpha.*"), dict(good, **{"from": "*"}), dict(good, words=""), dict(good, words="<what the project owner said>"), dict(good, date="today"),
                  {k: v for k, v in good.items() if k != "words"}, dict(good, note="x")):
            self.r.write(modlinks.FILE, json.dumps({"approved": [d]}))
            self.assertEqual(self.one(kind="ctx", **{"from": "Beta"})["state"], "blocked", d)
            self.assertEqual(self.run_cli("check")[0], 1)
        for t in ('{"approved": [', '{"approved": {}, "x": []}', "[]"):
            self.r.write(modlinks.FILE, t)
            self.assertEqual(self.one(kind="ctx", **{"from": "Beta"})["state"], "blocked", t)
            self.assertEqual(self.one(kind="approval")["state"], "broken")
        self.r.write(modlinks.FILE, json.dumps({"approved": [good, good]}))
        self.assertIn("listed twice", self.one(kind="approval")["why"])
        self.r.write(modlinks.FILE, json.dumps({"approved": [good]}))
        self.assertEqual(self.run_cli("check")[0], 0)

    def test_an_entry_goes_with_its_link(self):
        self.put("key")
        self.put("combo")
        self.r.approve()
        self.r.write(BETA, FILES[BETA])
        rc, out = self.run_cli("check")
        self.assertEqual(rc, 1)
        self.assertIn("an entry in approved for a link that is not in the code", out)
        self.assertIn("1 entry of links", self.run_cli("approvals", "--drop-gone")[1])
        self.assertEqual(self.run_cli("check")[0], 0)
        self.assertEqual([e["name"] for e in json.loads((self.r.root / modlinks.FILE).read_text(encoding="utf-8"))["approved"]], ["Combo=Alpha"])

    def test_the_hook_and_a_missing_list(self):
        self.put("key")
        self.r.git("add", "-A")
        rc, out = self.run_cli("hook")
        self.assertEqual(rc, 1)
        self.assertIn("NEW BLOCKED link: Beta -> Alpha (Core ctx key: alpha.hp)", out)
        self.assertIn("Links from one mod to another: 1 (1 blocked", out)
        self.r.approve()
        self.r.git("add", "-A")
        self.assertEqual(self.run_cli("hook")[0], 0)
        self.r.commit()
        (self.r.root / modlinks.FILE).unlink()  # without the list nothing is approved
        self.r.git("add", "-A")
        self.assertEqual(self.run_cli("hook")[0], 1)
        self.assertEqual(self.run_cli("check")[0], 1)

    def test_the_commit_that_showed_the_gap(self):
        """the AI overhaul of 22 December 2026 made Enemy AI read three keys of Training. Every check passed it"""
        sha = "6c9db5b76"
        if subprocess.run(["git", "cat-file", "-e", sha + "^{commit}"], cwd=ROOT, capture_output=True).returncode:
            self.skipTest("this clone does not have that commit")
        eng = Engine(ROOT)
        before = eng.scan(eng.repo.ref(sha + "^"))
        known = modlinks.write({modlinks.OPEN: [{f: x[f] for f in modlinks.FIELDS} for x in {x.key: x for x in modlinks.direct(before.links, before.modules)}.values()]})
        got = eng.scan(eng.repo.ref(sha), approvals=known)
        self.assertEqual({(x["from"], x["to"], x["name"]) for x in got.links if x["state"] == "blocked"},
                         {("EnemyAI", "Training", k) for k in ("session.mode", "training.active", "training.beat")})
        self.assertEqual([x for x in eng.scan(eng.repo.ref(sha)).links if x["state"] == "blocked"], [])  # an old commit is not judged by itself


class Watch(Case):
    @alone
    def test_latency_and_messages(self):
        live = Live(self.r.root)
        self.assertIsNone(live.step())
        self.r.add(BETA, UNDECLARED)
        t = time.time()
        ch = live.step()
        self.assertLess(time.time() - t, 1.0)
        self.assertEqual([(x["from"], x["to"], x["state"]) for x in ch.added], [("Beta", "Alpha", "undeclared")])
        self.r.add(BETA, "int other;\n")
        self.assertEqual(live.step().added, [])  # told once
        self.r.add("mod/beta/manifest.ini", "Combo=Alpha|more\n")
        self.assertEqual({(x["kind"], x["state"]) for x in live.step().added}, {("manifest", "blocked"), ("dll", "blocked")})
        self.r.approve()
        self.assertEqual({(x["kind"], x["state"]) for x in live.step().added}, {("manifest", "declared"), ("dll", "declared")})  # the list is watched too
        self.r.write(BETA, FILES[BETA])
        self.assertTrue(live.step().gone)

    def test_new_file_and_half_saved_table(self):
        live = Live(self.r.root)
        self.r.write("mod/beta/extra.c", UNDECLARED)
        self.assertEqual(len(live.step().added), 1)
        self.r.write("tools/fastrel/owners.json", '{"modules"')
        self.assertIn("owners.json", live.step().error)
        self.r.write("tools/fastrel/owners.json", FILES["tools/fastrel/owners.json"])
        ch = live.step()
        self.assertEqual((ch.error, ch.added), ("", []))

    def test_a_commit_is_no_new_link(self):
        live = Live(self.r.root)
        self.r.add(BETA, UNDECLARED)
        self.assertEqual(len(live.step().added), 1)
        self.r.commit()
        self.assertEqual(live.step().added, [])
        self.assertEqual(live.uncommitted(), [])

    def test_watch_command(self):
        """the real command in its own process: a save is reported with file:line; --vscode frames each run for the problem matcher"""
        code = f"import sys; sys.path.insert(0, {str(HERE.parent)!r}); import arch; from pathlib import Path; arch.ROOT = Path({str(self.r.root)!r}); arch.main(['watch', '--vscode'])"
        p = subprocess.Popen([sys.executable, "-I", "-B", "-c", code], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8")
        lines = queue.Queue()
        threading.Thread(target=lambda: [lines.put(x) for x in p.stdout], daemon=True).start()

        def until(part):
            end, seen = time.time() + 60, []
            while time.time() < end:
                with contextlib.suppress(queue.Empty):
                    seen.append(lines.get(timeout=0.5))
                    if part in seen[-1]:
                        return seen
            self.fail(f"no {part!r} in {seen}")
        try:
            until("Watching")
            self.r.add(BETA, UNDECLARED)
            seen = "".join(until("WARNING"))
            self.assertIn("[arch] check started\n", seen)
            self.assertIn(f"{BETA}:3: warning: UNDECLARED link: Beta -> Alpha", seen)
            self.assertIn("[arch] check finished\n", seen)
        finally:
            p.kill()
            p.wait()
            p.stdout.close()


class Page:
    """a page in a browser without a window, asked over its debugging socket (standard library only)"""

    def __init__(self, url, w, h):
        self.dir, self.n, self.errors = tempfile.mkdtemp(prefix="arch_page_"), 0, []
        self.p = subprocess.Popen([server.browser(), "--headless=new", "--disable-gpu", "--disable-extensions", "--no-first-run", "--remote-debugging-port=0",
                                   f"--user-data-dir={self.dir}", f"--window-size={w},{h}", "about:blank"],
                                  stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=NO_WINDOW)
        try:
            port = self.wait(lambda: (Path(self.dir) / "DevToolsActivePort").read_text().split()[0])
            tab = self.wait(lambda: next(t for t in json.loads(urllib.request.urlopen(f"http://127.0.0.1:{port}/json", timeout=5).read()) if t["type"] == "page"))
            self.s = socket.create_connection(("127.0.0.1", int(port)), 30)
            self.f = self.s.makefile("rb")
            self.s.sendall(f"GET {urllib.parse.urlsplit(tab['webSocketDebuggerUrl']).path} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\n"
                           "Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: YXJjaGl0ZWN0dXJlIDEyMw==\r\n\r\n".encode())
            while self.f.readline() not in (b"\r\n", b""):
                pass
            self.call("Emulation.setDeviceMetricsOverride", width=w, height=h, deviceScaleFactor=1, mobile=False)
            self.call("Runtime.enable")
            self.call("Page.navigate", url=url)
        except BaseException:
            self.close()
            raise

    @staticmethod
    def wait(get, secs=30):
        end = time.time() + secs
        while True:
            try:
                return get()
            except (OSError, IndexError, StopIteration, ValueError):
                if time.time() > end:
                    raise
                time.sleep(0.05)

    def message(self):
        data, last = b"", False
        while not last:
            a, n = self.f.read(2)
            last, n = a & 0x80, int.from_bytes(self.f.read({126: 2, 127: 8}[n]), "big") if n > 125 else n
            data += self.f.read(n)
        return json.loads(data) if a & 15 < 8 else {}

    def call(self, method, **params):
        self.n += 1
        data = json.dumps({"id": self.n, "method": method, "params": params}).encode()  # frames to the browser carry a mask; 0 is one
        self.s.sendall(b"\x81\xfe" + len(data).to_bytes(2, "big") + bytes(4) + data)
        while True:
            m = self.message()
            if m.get("method") == "Runtime.exceptionThrown":
                self.errors.append(m["params"]["exceptionDetails"])
            if m.get("id") == self.n:
                return m.get("result") or {}

    def ask(self, js):
        r = self.call("Runtime.evaluate", expression=js, returnByValue=True)
        if "exceptionDetails" in r:
            raise AssertionError(f"{js}: {r['exceptionDetails']}")
        return r.get("result", {}).get("value")

    def until(self, js, secs=30):
        end = time.time() + secs
        while not self.ask(js):
            if time.time() > end:
                raise AssertionError(f"never true: {js}")
            time.sleep(0.05)

    def close(self):
        if hasattr(self, "s"):
            with contextlib.suppress(OSError, ValueError):
                self.call("Browser.close")
            self.f.close()
            self.s.close()
        try:
            self.p.wait(10)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
        shutil.rmtree(self.dir, ignore_errors=True)


class Ui(Case):
    def test_server(self):
        srv, st, url = server.start(self.r.root, toast=False)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        self.addCleanup(st.watcher.join, 30)  # it runs git in the folder that is deleted next
        self.addCleanup(st.stop.set)
        host, token = url.split("/?t=")

        def get(path, method="GET", **head):
            try:
                with urllib.request.urlopen(urllib.request.Request(host + path, method=method, headers=head), timeout=20) as r:
                    return r.status, r.read()
            except urllib.error.HTTPError as e:
                return e.code, b""
        self.assertEqual(srv.server_address[0], "127.0.0.1")
        self.assertEqual(get("/")[0], 403)
        self.assertEqual(get("/state?t=wrong")[0], 403)
        self.assertEqual(get(f"/state?t={token}", Host="evil.example")[0], 403)
        self.assertEqual(get(f"/state?t={token}", Origin="http://evil.example")[0], 403)
        end = time.time() + 30
        while not st.live and time.time() < end:
            time.sleep(0.05)
        self.r.add(BETA, UNDECLARED)
        while b'"undeclared"' not in get(f"/state?t={token}")[1] and time.time() < end:
            time.sleep(0.05)
        d = json.loads(get(f"/state?t={token}")[1])
        self.assertEqual((d["bad"], len(d["fresh"]), len(d["added"])), (1, 1, 1))
        self.assertEqual(get(f"/code?t={token}&f={BETA}&l=3")[0], 200)
        for f in ("../x", "C:/Windows/win.ini", ".git/config", ""):
            self.assertEqual(get(f"/code?t={token}&f={f}&l=1")[0], 404)
            self.assertEqual(get(f"/open?t={token}&f={f}&l=1", "POST")[0], 404)
        self.assertEqual([(p["a"], p["b"], p["bad"]) for p in d["pairs"]], [("Alpha", "Beta", 1)])
        self.assertEqual(json.loads(get(f"/checks?t={token}")[1])["state"], "No full test run in this checkout yet.")
        self.assertEqual(get(f"/explain?t={token}&m=Beta")[0], 200)
        while b'"measuring": false' not in get(f"/snapshots?t={token}")[1] and time.time() < end:
            time.sleep(0.05)
        d = json.loads(get(f"/snapshots?t={token}")[1])
        self.assertEqual([x["id"] for x in d["list"]], snapshots.names())
        self.assertEqual(d["list"][-1]["numbers"]["undeclared"], 1)
        self.assertIn("added", json.loads(get(f"/compare?t={token}&a=old&b=now")[1]))
        self.assertEqual(get(f"/compare?t={token}&a=old&b=../x")[0], 404)
        self.assertEqual(get("/snapshots?t=wrong")[0], 403)
        page = get(f"/?t={token}")[1].decode()
        self.assertNotRegex(page.replace("http://www.w3.org/2000/svg", ""), r"https?://|//cdn|%NONCE%")

    @unittest.skipUnless(server.browser(), "no Edge or Chrome to draw the page")
    def test_the_full_map(self):
        """in a real browser without a window: the page opens on it, a new bad link shows by itself, a picked module keeps its links"""
        srv, st, url = server.start(self.r.root, toast=False)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        self.addCleanup(st.watcher.join, 30)  # it runs git in the folder that is deleted next
        self.addCleanup(st.stop.set)
        page = Page(url, 1500, 950)
        self.addCleanup(page.close)
        tab = "document.querySelector('#tabs .on')?.textContent"
        many = lambda css: f"document.querySelectorAll({css!r}).length"
        page.until(many(".net [data-id]"))
        self.assertEqual(page.ask(tab), "Full map")
        self.assertEqual(page.ask(many(".net.layers")), 1)  # the view it opens with
        self.assertEqual(page.ask(many(".net [data-id]")), len(json.loads(st.body)["modules"]))
        self.assertEqual(page.ask(many(".net path.bad, .net .tag")), 0)
        self.assertIn("bad link", page.ask("document.querySelector('.key').textContent"))  # the key shows red also when nothing is bad
        box = page.ask("(r => [r.left, r.right])(document.querySelector('.net').getBoundingClientRect())")
        self.assertTrue(box[0] < 40 and box[1] > 1440, box)  # the whole width
        self.r.add(BETA, UNDECLARED)
        page.until(many(".net path.bad.new"))
        self.assertEqual(page.ask(many(".net .tag.bad")), 1)
        self.assertTrue(page.ask("[...document.querySelectorAll('.net path:not(.hit)')].at(-1).matches('.bad')"))  # on top of the others
        page.ask("document.querySelector('.net g[aria-label=Beta]').dispatchEvent(new MouseEvent('click')), 1")
        self.assertEqual(page.ask(many(".net .sel")), 1)
        self.assertEqual(page.ask(many(".net path.bad.hot:not(.halo)")), 1)
        self.assertEqual(page.ask(many(".net path:not(.hot):not(.off):not(.hit)")), 0)  # every other line fades
        side = page.ask("document.querySelector('#side').innerText")
        self.assertIn("Alpha", side)
        self.assertIn("1 undeclared", side)
        page.ask("[...document.querySelectorAll('#side button')].find(b => b.textContent === 'Open its page').click(), 1")
        self.assertEqual(page.ask(tab), "One module")
        self.assertEqual(page.ask("document.querySelector('h2').textContent"), "Beta")
        self.assertEqual(page.errors, [])

    @unittest.skipUnless(server.browser(), "no Edge or Chrome to draw the page")
    def test_the_views_of_a_map(self):
        """every view and switch on every map: a bad link is never hidden, the panel works, and the choice is there at the next start"""
        self.r.add(BETA, UNDECLARED)
        srv, st, url = server.start(self.r.root, toast=False)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        self.addCleanup(st.watcher.join, 30)
        self.addCleanup(st.stop.set)
        page = Page(url, 1366, 768)
        self.addCleanup(page.close)
        many = lambda css: f"document.querySelectorAll({css!r}).length"
        press = lambda what: page.ask(f"document.querySelector('[data-look={what}]').click(), 1")
        point = lambda kind, css: page.ask(f"document.querySelector({css!r}).dispatchEvent(new PointerEvent({kind!r}, {{bubbles: true}})), 1")
        page.until(many(".net [data-id]"))
        self.assertEqual(page.ask("[...document.querySelectorAll('.seg button')].map(b => b.dataset.look)"), ["layers", "combos", "grid", "web"])
        roles = [m["role"] for m in json.loads(st.body)["modules"].values()]
        bad = {"layers": ".net path.bad:not(.halo)", "combos": ".net .say.bad", "grid": ".net .cell.bad", "web": ".net path.bad:not(.halo)"}
        for v, css in bad.items():
            press(v)
            self.assertEqual(page.ask(many(f".net.{v}")), 1)
            self.assertEqual(page.ask("document.querySelector('.seg [aria-pressed=true]').dataset.look"), v)
            self.assertGreater(page.ask(many(css)), 0, v)
            self.assertIn("bad link", page.ask("document.querySelector('.key').textContent"))
            self.assertGreater(page.ask(many(".net [data-id][role=button][tabindex='0'][aria-label]")), 1)
            point("pointerover", ".net [data-id][aria-label=Beta]")
            self.assertGreater(page.ask(many(".net .hot")), 0, v)
            point("pointerleave", ".net")
            self.assertEqual(page.ask(many(".net .hot, .net .off")), 0, v)
            page.ask("document.querySelector('.net [data-id][aria-label=Beta]').dispatchEvent(new KeyboardEvent('keydown', {key: 'Enter'})), 1")
            self.assertIn("1 undeclared", page.ask("document.querySelector('#side').innerText"), v)
            page.ask("dispatchEvent(new KeyboardEvent('keydown', {key: 'Escape'})), 1")
            self.assertEqual(page.ask(many(".net .sel")), 0)
        for name, role in (("tools", "tool"), ("core", "core")):
            self.assertEqual(page.ask(many(f".net [data-id].{role}")), roles.count(role))
            press(name)
            self.assertEqual(page.ask(many(f".net [data-id].{role}")), 0)
        press("only")
        self.assertEqual(page.ask(many(".net path:not(.hit):not(.halo):not(.bad):not(.combo)")), 0)
        self.assertGreater(page.ask(many(bad["web"])), 0)
        press("names")
        self.assertIn("undeclared", page.ask("document.querySelector('.net .lab.bad').textContent"))
        # a link to a tool that is bad stays, also with the tools switched off
        self.r.add(BETA, UNDECLARED_TOOL)
        page.until(many(".net [data-id].tool"))
        self.assertEqual(page.ask(many(bad["web"])), 2)
        press("combos")
        self.assertIn("1 problem with a tool", page.ask("document.querySelector('.net .alarm').textContent"))
        # the other two maps, with every view
        for tab in ("One module", "Over time"):
            page.ask(f"[...document.querySelectorAll('#tabs button')].find(b => b.textContent === {tab!r}).click(), 1")
            for v in bad:
                press(v)
                page.until(many("#map" if (tab, v) == ("One module", "web") else f".net.{v}"))
        # the next start has another port
        press("grid")
        srv2, st2, url2 = server.start(self.r.root, toast=False)
        threading.Thread(target=srv2.serve_forever, daemon=True).start()
        self.addCleanup(srv2.server_close)
        self.addCleanup(srv2.shutdown)
        self.addCleanup(st2.watcher.join, 30)
        self.addCleanup(st2.stop.set)
        page.call("Page.navigate", url=url2)
        page.until(many(".net.grid"), 90)  # a busy PC lets the browser wait
        self.assertEqual(page.ask("[...document.querySelectorAll('.sw button')].map(b => b.getAttribute('aria-checked'))"), ["false", "false", "true", "true"])
        page.call("Emulation.setEmulatedMedia", features=[{"name": "prefers-reduced-motion", "value": "reduce"}])
        press("layers")
        self.assertEqual(page.ask("(s => [s.animationName, s.transitionDuration])(getComputedStyle(document.querySelector('.net')))"), ["none", "0s"])
        self.assertEqual(page.errors, [])

    @unittest.skipUnless(server.browser(), "no Edge or Chrome to draw the page")
    def test_live_groups_and_marks(self):
        """a closed group shows what is wrong and who works in it, the search opens it, and every agent is on the map by name, also after an update"""
        self.r.add(BETA, UNDECLARED)
        pulses = Path(self.r.root) / ".git" / "arch-pulse"
        pulses.mkdir()

        def pulse(name, module, doing):
            (pulses / f"{name}.json").write_text(json.dumps({"worker": name, "phase": "building", "module": module, "detail": f"{name}: {doing}", "ts": time.time() + 600}), encoding="utf-8")
        pulse("Anna", "Beta", "first thing")
        pulse("Ben", "Beta", "other thing")
        srv, st, url = server.start(self.r.root, toast=False)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        self.addCleanup(st.watcher.join, 30)
        self.addCleanup(st.stop.set)
        page = Page(url, 1366, 900)
        self.addCleanup(page.close)
        many = lambda css: f"document.querySelectorAll({css!r}).length"
        click = lambda css: page.ask(f"document.querySelector({css!r}).click(), 1")
        text = lambda css: page.ask(f"document.querySelector({css!r}).innerText")
        page.until("CREW.length > 1 && " + many(".net .mark") + " > 1")  # the normal map has the marks too
        self.assertEqual(sorted(page.ask("[...document.querySelectorAll('.net .mark')].map(m => m.textContent)"))[:2], ["Anna, building", "Ben, building"])
        click("#livepill")
        page.until(many(".wcard") + " > 1")
        self.assertIn("first thing", text(".view"))
        self.assertEqual(page.ask(many("nav .fold[aria-expanded=true]")), 0)
        mods = text("[data-fold='nav|mod']")
        self.assertIn("1 problem", mods)
        self.assertIn("1 active", mods)
        page.ask("(i => { i.value = 'beta'; i.oninput(); })(document.querySelector('#find')), 1")
        self.assertEqual(page.ask("[...document.querySelectorAll('nav .fbody button span')].map(b => b.textContent)"), ["Beta"])
        page.ask("(i => { i.value = ''; i.oninput(); })(document.querySelector('#find')), 1")
        for v in ("full", "mods", "map"):
            click(f"[data-lv={v}]")
            page.until(many(".net .mark") + " > 1")
            self.assertEqual(page.ask(many(".strip .who b") + " >= 2"), True)
        click("[data-lv=full]")
        page.until(many(".net .mark") + " > 1")
        page.ask("[...document.querySelectorAll('.strip .who')].find(b => b.textContent.includes('Anna')).click(), 1")
        self.assertIn("first thing", text(".bub"))
        # an update moves the marks and keeps the picture and the choice
        page.ask("document.querySelector('.net').kept = true")
        pulse("Anna", "Beta", "second thing")
        page.until("(document.querySelector('.bub') || {innerText: ''}).innerText.includes('second thing')")
        self.assertTrue(page.ask("document.querySelector('.net').kept"))
        # the list of links: the closed group says that there is a problem in it
        page.ask("[...document.querySelectorAll('#tabs button')].find(b => b.textContent.startsWith('All links')).click(), 1")
        self.assertEqual(page.ask(many("#mid table")), 0)
        self.assertIn("1 problem", text("#mid .fold"))
        click("#mid .fold")
        self.assertEqual(page.ask(many("#mid td.undeclared")), 1)
        self.assertEqual(page.errors, [])

    def test_editor_command_has_no_shell(self):
        os.environ["ARCH_EDITOR"] = "ed {file}:{line}"
        try:
            self.assertEqual(server.editor("a b&c.h", 7), ["ed", "a b&c.h:7"])
        finally:
            del os.environ["ARCH_EDITOR"]

    @unittest.skipUnless(os.name == "nt", "Windows toast")
    def test_toast_is_built_from_plain_text(self):
        out = notify.send("Undeclared link", 'a "b" <c> & $(d)', dry=True, wait=True)  # builds it, does not show it
        self.assertTrue(out)
        self.assertIn("&lt;c&gt; &amp; $(d)", out)


class Snapshots(Case):
    def old(self):
        """the made-up repo as an old version: no manifest, no table of owners, one DLL per build script"""
        for f in list(FILES):
            if f.endswith("manifest.ini") or f in ("tools/fastrel/owners.json", "mod/shared/n3modlist.h") or f.startswith(("mod/tools/", "mod/n3engine/")):
                (self.r.root / f).unlink()
        self.r.write("mod/alpha/build.bat", "cl /LD alpha.c ^\n  /link /OUT:bin\\Nioh3Alpha.asi\n")
        self.r.write("mod/beta/build.bat", "rem cc gone.c -o Gone.dll\ncl /LD tests\\stub.c /Febuild\\stub.dll\ncc beta.c -o Nioh3Beta.asi\n")
        self.r.write("mod/Nioh3EngineFix/build.bat", FILES["mod/Nioh3EngineFix/build.bat"].replace("\n", " /Fe\"%~dp0bin\\Nioh3EngineFix.asi\"\n"))
        self.r.write("mod/beta/left_behind.c", UNDECLARED)  # nothing compiles it
        self.r.add(BETA, 'void N(void) { GetProcAddress(GetModuleHandleW(L"Nioh3Alpha.asi"), "Nioh3Alpha_Open"); }\n')
        self.r.commit()

    def make(self, **spec):
        out = Path(tempfile.mkdtemp(prefix="arch_snap_"))
        self.addCleanup(rmtree, out)
        spec = dict(id="one", ref="HEAD", label="One", what="", why="", unknown=[], owners_from="HEAD~1", **spec)
        snapshots.make(Engine(self.r.root), spec, out)
        text = (out / "one.json").read_bytes()
        snapshots.make(Engine(self.r.root), spec, out)
        self.assertEqual(text, (out / "one.json").read_bytes())  # the same ref gives the same file
        return snapshots.read(spec, out)

    def test_an_old_version_is_measured_and_what_it_cannot_tell_is_not_made_up(self):
        self.old()
        d = self.make()
        n = d["numbers"]
        self.assertEqual((n["dlls"], n["modules"], n["core"], n["not_built"]), (3, 3, 0, 2))  # left_behind.c and loading.h
        self.assertEqual({(x["kind"], x["from"], x["to"], x["state"]) for x in d["links"]}, {("dll", "beta", "alpha", "found"), ("export", "beta", "alpha", "found")})
        self.assertIsNone(n["undeclared"])
        self.assertIn(("Undeclared links", "not known", "a link could not be declared yet"), snapshots.rows(d))
        self.assertTrue(any("no build script compiles" in t for t in snapshots.unknown(d)))

    def test_undeclared_is_counted_once_a_link_could_be_declared(self):
        self.r.write(snapshots.RULE, "")
        self.r.add(BETA, UNDECLARED)
        self.r.commit()
        n = self.make()["numbers"]
        self.assertEqual((n["undeclared"], n["tools"], n["core"]), (1, 1, 1))

    def test_what_is_compiled(self):
        self.r.write("mod/beta/build.bat", "for %%f in (one two) do (\n cl /c %%f.cpp\n)\nfor %%f in (three) do cl /I ..\\inc /FIforce.h %%f.cpp\nrem cl no.cpp\n")
        for f in ("one", "two", "no"):
            self.r.write(f"mod/beta/{f}.cpp", "")
        self.r.write("mod/beta/three.cpp", '#include "deep.h"\n')
        self.r.write("mod/inc/deep.h", "")
        self.r.write("mod/beta/force.h", "")
        got = {f for f in snapshots.compiled(Engine(self.r.root).repo.worktree()) if f.startswith(("mod/beta", "mod/inc"))}
        self.assertEqual(got, {"mod/beta/one.cpp", "mod/beta/two.cpp", "mod/beta/three.cpp", "mod/beta/force.h", "mod/inc/deep.h"})

    def test_compare_knows_a_module_by_its_dll(self):
        a = snapshots.now(Engine(self.r.root))
        self.r.write("mod/beta/build.bat", "cl /LD beta.c /Febuild\\Nioh3Beta.dll\n")
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"].replace("Name=Beta", "Name=Beta\nDisplayName=The Beta"))
        self.r.add(BETA, UNDECLARED)
        b = snapshots.now(Engine(self.r.root))
        c = snapshots.compare(a, b)
        self.assertEqual((c["added"], c["gone"], c["pairs_added"], c["pairs_gone"]), ([], [], [["Alpha", "The Beta", 1]], []))
        self.assertIn(["Undeclared links", "0", "1"], c["numbers"])

    def test_cli(self):
        run = lambda *a: New.run_cli(self, "snapshot", *a)
        rc, out = run()
        self.assertEqual(rc, 0)
        for s in snapshots.specs():
            self.assertIn(s["label"], out)
        self.assertIn("What it cannot tell:", run("show", "old")[1])
        self.assertIn("Newly linked", run("compare", "old", "published")[1])
        self.assertEqual(run("show")[0], 2)
        self.assertEqual(run("show", "nothing")[0], 2)

    def test_the_data_files(self):
        """what is in the repo: every version has its file, the numbers fit the links, and nothing in it is private"""
        rules = load(ROOT / "tools/fastrel/tests/test_rules.py", "arch_test_rules")
        for s in snapshots.specs():
            d = snapshots.read(s)
            n, m = d["numbers"], d["modules"]
            self.assertEqual((n["links"], n["modules"], n["dlls"]), (len(d["links"]), len(m), sum(len(x["dlls"]) for x in m.values())), s["id"])
            self.assertTrue(all(x["from"] in m and x["to"] in m for x in d["links"]), s["id"])
            self.assertEqual(n["undeclared"] is None, all(x["state"] == "found" for x in d["links"]), s["id"])
            self.assertTrue(s["why"] and s["what"])
        for f in snapshots.FOLDER.glob("*.json"):
            self.assertEqual(rules.private_hits(f.relative_to(ROOT).as_posix(), f.read_text(encoding="utf-8"), rules.me()), [])
        self.assertEqual({f.stem for f in snapshots.FOLDER.glob("*.json")}, {s["id"] for s in snapshots.specs()} | {"refs"})


class Checks(Case):
    """arch.py checks and the Protection tab: built from the tables, never from a list of its own"""

    def setUp(self):
        super().setUp()
        self.r.write("mod/alpha/build.bat", "rem tests\\old_test.c\ncl tests\\alpha_test.c\npy -I tests\\slow.py\ncl /LD alpha.c\n")
        self.r.write("tools/hooks/pre-commit", '#!/bin/sh\n# Rule lint:\n#   links    an undeclared link (tools/arch; docs/x.md). More\n#            text\n#   private  player data\n# End.\npy tools/arch/arch.py hook\n')
        self.r.write(".vscode/tasks.json", '{\n // a comment\n "tasks": [{"label": "watch", "detail": "Warns at once.", "args": ["tools/arch/arch.py", "watch"]}]}')
        self.r.write("tools/arch/arch.py", "")
        self.suites([])

    def suites(self, more, **kw):
        base = [{"id": "guard:links", "protects": "Links are declared.", "cmd": ["{py}", "tools/arch/arch.py", "check"], "always": True},
                {"id": "anybuild:Alpha", "protects": "Found by pattern.", "cmd": ["{py}", "tests/slow.py"], "cwd": "mod/alpha", "always": True, "in_build_of": "alpha"}]
        self.r.write("tools/fastrel/suites.json", json.dumps({"suites": base + more, "build_shards": {"_protects": {"extra.py": "Extra."}, "alpha": [["-I", "tests\\slow.py"], ["-I", "tools\\extra.py", "--check"]]},
                                                              "_only_in_game": ["How it looks"], "_not_included": {"old": "does not compile"}}, indent=1))

    def last(self, full="--full", at=1000, commit=None, dirty=False, slot="full", **jobs):
        run = dict(commit=commit or self.r.git("rev-parse", "HEAD").strip(), dirty=dirty, at=at, base="main", full=full, wall_s=1, logs="x",
                   jobs=[dict(id=k, secs=2, why="", **(v if isinstance(v, dict) else dict(status=v))) for k, v in jobs.items()])
        p = self.r.root / "build/fastrel/last.json"
        old = json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}
        self.r.write("build/fastrel/last.json", json.dumps({**old, slot: run, "last": run}))

    def by_id(self):
        d = checks.collect(self.r.root)
        return d, {r["id"]: r for g in d["groups"] for r in g["rows"]}

    def test_rows_come_from_the_tables(self):
        d, r = self.by_id()
        self.assertEqual(r["commit: links"]["protects"], "Refuses the commit: an undeclared link. More text")
        self.assertEqual((r["guard:links"]["when"], r["commit: private"]["when"], r["editor: watch"]["when"]),
                         (["while typing", "on commit", "test run"], ["on commit"], ["while typing"]))
        self.assertEqual(r["build:alpha"]["tests"], ["tests\\alpha_test.c", "tests\\slow.py"])  # not the one in a rem line
        self.assertEqual(r["build:beta"]["protects"], "Beta builds. Its build runs no test of its own.")
        self.assertEqual(r["build:alpha"]["protects"], "Alpha builds and passes the 2 tests in its build.")
        self.assertNotIn("shard:alpha:tests_slow.py", r)  # the same script as the suite anybuild:Alpha
        self.assertEqual(r["shard:alpha:tools_extra.py_--check"]["protects"], "Extra.")
        self.assertEqual(d["state"], "No full test run in this checkout yet.")
        self.assertEqual((d["only_in_game"], d["not_run"]), (["How it looks"], ["old: does not compile"]))
        self.assertTrue(d["hook"].startswith("not installed"))
        self.assertEqual(set(r), {"editor: watch", "commit: links", "commit: private", "guard:links", "anybuild:Alpha", "shard:alpha:tools_extra.py_--check",
                                  *("build:" + m for m in ("alpha", "beta", "n3engine", "Nioh3EngineFix", "tools/tee"))})

    def test_a_new_suite_and_a_new_module_show_up_by_themselves(self):
        self.suites([{"id": "EngineFix:golden_new", "protects": "Same.", "cmd": ["{py}", "x.py"]}, {"id": "Alpha:test_x_sites", "protects": "Found.", "cmd": ["{py}", "x.py"]}, {"id": "odd:one", "group": "contracts", "protects": "Told.", "cmd": ["{py}", "x.py"]}])
        self.r.write("mod/gamma/build.bat", "cl /LD g.c\n")
        d, r = self.by_id()
        self.assertEqual((r["EngineFix:golden_new"]["group"], r["Alpha:test_x_sites"]["group"], r["odd:one"]["group"], r["build:gamma"]["group"]), ("golden", "patterns", "contracts", "units"))

    def test_results(self):
        self.r.commit()
        self.last(**{"guard:links": "PASS", "build:alpha": "PASS", "build:beta": "FAIL", "shard:alpha:tests_slow.py": dict(status="PASS", found="SKIP"),
                     "shard:alpha:tools_extra.py_--check": dict(status="PASS", found="FAIL")})
        d, r = self.by_id()
        self.assertEqual(checks.result_text(r["build:beta"]), "FAILED")
        self.assertEqual(checks.result_text(r["anybuild:Alpha"]), "skipped (no copy of the game to test against)")
        self.assertEqual(checks.result_text(r["shard:alpha:tools_extra.py_--check"]), "found a problem; the build only warns about it")
        self.assertEqual(checks.result_text(r["build:n3engine"]), "no run yet")
        self.assertEqual(checks.result_text(r["commit: links"]), "no result kept")
        self.assertIn("Last full run: 2 of 8 passed (1 failed, 1 found something but do not stop the build, 1 skipped, 3 did not run)", d["state"])
        self.assertTrue(d["bad"] and not d["ok"])

    def test_a_check_inside_a_failed_build_is_not_passed(self):
        self.last(**{"build:alpha": "FAIL"})
        self.assertTrue(self.by_id()[1]["anybuild:Alpha"]["result"]["bad"])

    def test_how_old_the_run_is(self):
        self.r.write(".gitignore", "build/\n")
        self.r.commit()
        self.last(**{"guard:links": "PASS"})
        self.assertRegex(self.by_id()[0]["state"], r"commit [0-9a-f]{9}\.$")
        self.r.add(ALPHA, "int x;\n")
        self.assertIn("Files were changed since.", self.by_id()[0]["state"])
        self.r.commit()
        self.assertIn("It is for an older commit: 1 commit came after it.", self.by_id()[0]["state"])
        self.last(full="", at=2000, slot="last", **{"guard:links": "FAIL"})  # a later run of what a change touched
        d, r = self.by_id()
        self.assertIn("Last full run: 1 of 8 passed", d["state"])
        self.assertIn("1 job, 1 failed", d["state"])
        self.assertTrue(r["guard:links"]["result"]["bad"])  # the newest result counts for the row

    def test_no_file_outside_the_repo(self):
        self.suites([{"id": "x:y", "protects": "P.", "cmd": ["{py}", "../../../../etc/x.py"]}])
        self.assertEqual(self.by_id()[1]["x:y"]["file"], "tools/fastrel/suites.json")


class RealChecks(unittest.TestCase):
    """the real tables. A new suite without a sentence fails here"""

    @staticmethod
    def fastrel():
        """fastrel as it is. Not test_isolation.load_fastrel(): that one scans every module first and plans no jobs"""
        return load(ROOT / "tools/fastrel/fastrel.py", "arch_test_fastrel")

    def test_every_check_says_what_it_protects(self):
        rows = checks.rows(ROOT)
        self.assertEqual([r["id"] for r in rows if len(r["protects"].split()) < 3], [], "add a protects text beside it (tools/fastrel/suites.json, .vscode/tasks.json or the hook's comment)")
        ids = [r["id"] for r in rows]
        self.assertEqual(sorted(ids), sorted(set(ids)))
        suites = json.loads((ROOT / "tools/fastrel/suites.json").read_text(encoding="utf-8"))["suites"]
        self.assertEqual([s["id"] for s in suites if s["id"] not in ids], [])
        self.assertEqual([s["id"] for s in suites if s.get("group") and s["group"] not in checks.GROUPS], [])

    def test_fastrel_and_checks_use_the_same_names(self):
        fr = self.fastrel()
        self.assertEqual(set(fr.modules()), set(checks.modules(ROOT)))
        for args in (["-I", "tests\\a.py"], ["-I", "..\\b.py", "--check"]):
            self.assertEqual(fr.shard_id("M", args), checks.shard_id("M", args))
        jobs = {j.id for j in fr.build_jobs(fr.modules(), set(fr.modules()), fr.load_json("suites.json"), [], True, True)}
        self.assertGreater(len(jobs), len(fr.modules()))
        known = {j for r in checks.rows(ROOT) for j in r["jobs"]}
        self.assertEqual(sorted(jobs - known), [])

    def test_the_hook_says_what_it_does(self):
        text = (ROOT / "tools/hooks/pre-commit").read_text(encoding="utf-8")
        used = {w for ln in text.splitlines() if "--staged" in ln for w in ln.split("--staged", 1)[1].split()}
        self.assertEqual(used - {n for n, _, _ in checks.hook_checks(ROOT)}, set())

    def test_fastrel_keeps_the_last_full_run(self):
        fr = self.fastrel()
        with tempfile.TemporaryDirectory() as t:
            fr.ROOT = Path(t)
            run = dict(commit="a", dirty=False, at=1, base="b", full="--full", wall_s=1, jobs=[], other=1)
            fr.save_last(run, Path("x"))
            fr.save_last(dict(run, commit="c", at=2, full=""), Path("x"))
            full, last = checks.last_runs(t)
        self.assertEqual((full["commit"], last["commit"]), ("a", "c"))


class Approval(Case):
    """a repo with the real guards and the real hooks, installed by install.sh, and real commits"""
    YES = "x\n\nUser-approved: yes, link them"

    def setUp(self):
        self.r = Fake(template=Fake.guarded)
        self.addCleanup(rmtree, self.r.root)
        self.base = self.r.git("rev-parse", "HEAD").strip()

    def try_git(self, *a):
        """(exit code, everything it said), with the hooks on"""
        r = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c", "core.autocrlf=false", "-c", "commit.gpgsign=false", *a],
                           cwd=self.r.root, capture_output=True, text=True, encoding="utf-8")
        return r.returncode, r.stdout + r.stderr

    def try_commit(self, msg="x", *a):
        self.r.git("add", "-A")
        return self.try_git("commit", "-m", msg, *a)

    def put(self, msg):
        """a commit that is only the way to a case: without the hooks, which take seconds"""
        self.assertEqual(self.try_commit(msg, "--no-verify")[0], 0)

    def waits(self):
        return ask.problems(self.r.root, self.base)

    def refused(self, *parts, msg="x"):
        rc, out = self.try_commit(msg)
        self.assertNotEqual(rc, 0, out)
        said = out[out.find("\n" + ask.STOP) + 1:]  # pre-commit's notes about links that are fine can stand above it
        self.assertTrue(said.startswith(ask.STOP), out)
        for p in parts:
            self.assertIn(p, out)
        return out

    def test_a_plain_change_needs_nobody(self):
        self.r.add(BETA, "int more;\n")
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"] + "Uses=Tee\n")  # a tool: no question
        rc, out = self.try_commit()
        self.assertEqual((rc, self.waits()), (0, []), out)

    def test_an_undeclared_link(self):
        self.r.add(BETA, UNDECLARED)
        out = self.refused('Ask the user: "Beta wants to use something from Alpha (DLL lookup Alpha), because <why>. May it?"', "NEW UNDECLARED link: Beta -> Alpha", ". Fix: ")
        self.assertIn(modlinks.AI, out)
        self.assertIn("Without a question: a shared tool", out)

    def test_a_yes_does_not_declare_a_link(self):
        self.r.add(BETA, UNDECLARED)
        self.refused("NEW UNDECLARED", msg=self.YES)
        self.r.write(BETA, FILES[BETA])
        self.r.add("mod/alpha/alpha.c", "int fine;\n")
        self.assertEqual(self.try_commit()[0], 0)

    def test_an_undeclared_link_to_a_tool_is_no_question(self):
        self.r.add(BETA, 'void N(void) { GetModuleHandleW(L"Nioh3Tee.dll"); }\n')
        rc, out = self.try_commit()
        self.assertNotEqual(rc, 0)
        self.assertIn("NEW UNDECLARED link: Beta -> Tee", out)
        self.assertNotIn("STOP", out)

    def test_a_new_combo(self):
        self.r.add(BETA, UNDECLARED)
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"] + "Combo=Alpha|more\n")
        self.r.approve()
        self.refused("New combo between two mods: Beta and Alpha", '"Beta wants to use Alpha, because <why>. The player gets: more.')
        for no in ("x\n\nUser-approved:", "x\n\nUser-approved: <what the user said>", "x\n\nnot User-approved: yes"):  # the hook's own function
            (self.r.root / ".git/msg").write_text(no, encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()) as said:
                self.assertEqual(ask.commit_msg(self.r.root, self.r.root / ".git/msg"), 1, no)
            self.assertIn("New combo", said.getvalue())
        rc, out = self.try_commit(self.YES)
        self.assertEqual((rc, self.waits()), (0, []), out)
        self.assertEqual([x["words"] for x in ask.approved(self.r.root)], ["yes, link them"])

    def test_the_list_of_approved_links(self):
        self.r.add(ALPHA, WRITES_HP)
        self.r.add(BETA, READS_HP)
        self.refused("BLOCKED link: Beta -> Alpha", modlinks.AI, msg=self.YES)  # a yes in the message alone is not enough
        self.r.approve(words="yes, show the health")
        out = self.refused("A link from one mod to another is marked as approved: Beta -> Alpha (ctx: alpha.hp), with the words: yes, show the health")
        self.assertNotIn("A change to what stops undeclared links", out)
        self.assertEqual(self.try_commit(self.YES)[0], 0)
        self.assertEqual(self.waits(), [])
        self.r.write(BETA, FILES[BETA])  # out again, with its entry: no question
        self.r.write(modlinks.FILE, modlinks.write({}))
        rc, out = self.try_commit()
        self.assertEqual((rc, self.waits()), (0, []), out)
        self.r.add(BETA, READS_HP)
        self.r.approve(to=modlinks.OPEN)  # around the rule: nothing new gets into the old list
        self.refused("added to the old ones that nobody decided on: Beta -> Alpha")
        self.r.write(modlinks.FILE, "{")
        self.assertIn(f"{modlinks.FILE} (changed)", " ".join(x["what"] for x in self.waits()))

    def test_the_same_two_mods_are_no_new_combo(self):
        self.r.add(BETA, UNDECLARED)
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"] + "Combo=Alpha|more\n")
        self.r.approve()
        self.put(self.YES)
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"] + "Combo=Alpha|better words\n")  # the same two mods
        self.assertEqual(self.try_commit()[0], 0)
        self.r.write("mod/beta/manifest.ini", FILES["mod/beta/manifest.ini"])  # the other side declares it now: still the same two
        self.r.write("mod/alpha/manifest.ini", FILES["mod/alpha/manifest.ini"] + "Combo=Beta|more\n")
        self.assertEqual(self.waits(), [])  # no new combo; the approved line is another one now, and one yes is for one link
        self.refused("BLOCKED link: Alpha -> Beta (manifest line: Combo=Beta)", "an entry in approved for a link that is not in the code")

    SUITE = {"id": "guard:arch", "cmd": []}
    WAYS = {  # test name: (what is said, the change)
        "engine": ("tools/arch/archlib/engine.py (changed)", lambda r: r.add("tools/arch/archlib/engine.py", "# x\n")),
        "this_check": ("tools/arch/archlib/ask.py (changed)", lambda r: r.write("tools/arch/archlib/ask.py", "import sys\nSTOP = ''\nif __name__ == '__main__':\n    sys.exit(0)\n")),
        "hook_removed": ("tools/hooks/commit-msg (removed)", lambda r: (r.root / "tools/hooks/commit-msg").unlink()),
        "guard_test": ("tools/fastrel/tests/test_links.py (changed)", lambda r: r.add("tools/fastrel/tests/test_links.py", "# x\n")),
        "quarantine": ("tools/fastrel/quarantine.json (changed)", lambda r: r.write("tools/fastrel/quarantine.json", '{"jobs": {"guard:arch": {"reason": "x"}}}')),
        "feature_list": ("mod/shared/feature_deps.json (changed)", lambda r: r.write("mod/shared/feature_deps.json", '{"allowed": {"a": ["b.h"]}}')),
        "build_check": ("tools/build_link_check.py (changed)", lambda r: r.write("tools/build_link_check.py", "x = 1\n")),
        "build_call": ("mod/shared/link_check.bat (new)", lambda r: r.write("mod/shared/link_check.bat", "@exit /b 0\n")),
        "build_suite": ("test build:link_check in tools/fastrel/suites.json (new)", lambda r: r.write("tools/fastrel/suites.json", json.dumps({"suites": [Approval.SUITE, {"id": "build:link_check", "cmd": []}]}))),
        "allow_list": ("tools/links_allow.txt (new)", lambda r: r.write("tools/links_allow.txt", "x\n")),
        "suite_removed": ("test guard:arch in tools/fastrel/suites.json (removed)", lambda r: r.write("tools/fastrel/suites.json", '{"suites": []}')),
        "suite_changed": ("test guard:arch in tools/fastrel/suites.json (changed)", lambda r: r.write("tools/fastrel/suites.json", json.dumps({"suites": [dict(Approval.SUITE, when="launcher")]}))),
    }

    def way(self, name):
        what, do = self.WAYS[name]
        do(self.r)
        self.assertIn(what, " ".join(x["what"] for x in self.waits()))  # shown before the commit
        self.refused(what, "Ask the user: ")

    def test_a_change_to_the_guards_with_a_yes(self):
        self.r.write("tools/fastrel/suites.json", json.dumps({"suites": [self.SUITE]}))  # another test went: not a guard
        rc, out = self.try_commit()
        self.assertEqual(rc, 0, out)
        self.r.add("tools/arch/arch.py", "# x\n")
        rc, out = self.try_commit("x\n\nUser-approved: do it")
        self.assertEqual((rc, self.waits()), (0, []), out)

    def test_a_crashed_check_says_so(self):
        (self.r.root / "tools/crash_here.py").write_text("raise RuntimeError('broken on purpose')\n", encoding="utf-8")
        rules = "tools/fastrel/tests/test_rules.py"
        text = (self.r.root / rules).read_text(encoding="utf-8")
        self.r.write(rules, text.replace("import modlist", "import crash_here\nimport modlist", 1))
        self.assertEqual(self.try_commit(self.YES, "--no-verify")[0], 0)
        self.r.add(BETA, "int more;\n")
        rc, out = self.try_commit()
        self.assertNotEqual(rc, 0)
        self.assertTrue(out.startswith("pre-commit: the check for player data crashed, so nothing was checked. Commit refused."), out)
        self.assertIn("broken on purpose", out)
        self.assertEqual((out.count("Traceback"), "must never be committed" in out, "STOP" in out), (1, False, False), out)
        self.r.write(rules, "def broken(:\n")  # the check itself was changed, and no longer reads as Python
        out = self.refused("A check crashed, and scripts were changed here: " + rules, "SyntaxError", msg=self.YES)
        self.assertNotIn("must never be committed", out)

    def test_a_crashed_link_check_says_so(self):
        self.r.add("tools/arch/archlib/engine.py", "raise RuntimeError('broken on purpose')\n")
        self.assertEqual(self.try_commit(self.YES, "--no-verify")[0], 0)
        self.r.add(BETA, UNDECLARED)
        rc, out = self.try_commit()
        self.assertNotEqual(rc, 0)
        self.assertTrue(out.startswith("pre-commit: the check for undeclared links crashed"), out)
        self.assertNotIn("adds a link that breaks a rule", out)

    def test_no_verify_is_found_later(self):
        self.r.add("tools/arch/arch.py", "# x\n")
        self.put("sneaky")
        sha = self.r.git("rev-parse", "--short=9", "HEAD").strip()
        self.r.add(BETA, "int more;\n")
        self.put("x")
        r = subprocess.run([sys.executable, "-I", "-B", "tools/arch/arch.py", "approvals", "--base", self.base], cwd=self.r.root, capture_output=True, text=True, encoding="utf-8")
        self.assertEqual(r.returncode, 1)
        self.assertTrue(r.stdout.startswith(ask.STOP), r.stdout)
        self.assertIn(f"[commit {sha}, sneaky]", r.stdout)
        self.assertEqual(self.try_commit(f"x\n\nUser-approved: {sha}: fine", "--allow-empty")[0], 0)
        self.assertEqual(self.waits(), [])

    def test_history_from_before_the_rule_is_left_alone(self):
        first = self.r.git("rev-list", "--max-parents=0", "HEAD").strip()
        got = ask.problems(self.r.root, first)
        self.assertEqual([x["where"][:7] for x in got], ["commit "])  # the commit that adds the rule is the first one
        self.r.git("checkout", "-q", "-b", "old", first)
        self.r.write("tools/fastrel/tests/test_links.py", "# older\n")
        rc, out = self.try_commit()
        self.assertEqual((rc, ask.commits(self.r.root, first)), (0, []), out)

    def test_a_merge_answers_for_what_is_new_in_it(self):
        two = "".join(f"line {i}\n" for i in range(30))
        self.r.write("tools/hooks/notes", two)
        self.put(self.YES)
        self.r.git("checkout", "-q", "-b", "side")
        self.r.write("tools/hooks/notes", two.replace("line 2\n", "line two\n"))
        self.put(self.YES)
        self.r.git("checkout", "-q", "main")
        self.r.write("tools/hooks/notes", two.replace("line 25\n", "line twenty-five\n"))
        self.put(self.YES)
        rc, out = self.try_git("merge", "side", "-m", "joined")  # git joins the two by itself: nothing is new
        self.assertEqual((rc, self.waits()), (0, []), out)
        self.r.git("reset", "-q", "--hard", "HEAD^1")
        self.assertEqual(self.try_git("merge", "--no-commit", "--no-ff", "side")[0], 0)
        self.r.add("tools/hooks/notes", "slipped in\n")
        self.refused("tools/hooks/notes (changed)")
        self.assertEqual(self.try_commit("joined", "--no-verify")[0], 0)
        self.assertEqual(len(self.waits()), 1)

    HOOKS = {"missing": (lambda t: None, "is not installed"), "old": (lambda t: t.replace("hook version: ", "was "), "is an old version"),
             "changed": (lambda t: t + "exit 0\n", "was changed after")}

    def hook(self, how):
        at = self.r.root / ".git/hooks/commit-msg"
        make, says = self.HOOKS[how]
        text = make(at.read_text(encoding="utf-8"))
        at.unlink()
        if text:
            at.write_text(text, encoding="utf-8", newline="\n")
        self.assertIn(says, self.waits()[0]["what"])
        self.assertIn("NOT WHOLE", checks.hook_state(self.r.root))
        self.r.add(BETA, "int m;\n")
        self.refused("commit-msg hook of this clone " + says)

    def test_a_newer_hook_serves_an_older_branch(self):
        at = self.r.root / ".git/hooks/commit-msg"
        at.write_text(at.read_text(encoding="utf-8").replace("hook version: ", "hook version: 9"), encoding="utf-8", newline="\n")
        self.assertEqual((self.waits(), checks.hook_state(self.r.root)), ([], "installed"))

    def test_the_checker_is_gone(self):
        (self.r.root / "tools/arch/arch.py").unlink()
        self.r.add(BETA, UNDECLARED)
        self.r.git("add", BETA)
        rc, out = self.try_git("commit", "-m", "x")
        self.assertNotEqual(rc, 0)
        self.assertTrue(out.startswith(ask.STOP), out)

    def test_the_window_shows_it(self):
        st = server.State(self.r.root, None, toast=False)
        st.live = Live(self.r.root, self.base)
        self.r.add("tools/arch/arch.py", "# x\n")
        self.r.add(BETA, UNDECLARED)
        st.live.step()
        self.assertTrue(st.approvals())
        self.assertFalse(st.approvals())
        st.pack()
        d = json.loads(st.body)["ask"]
        self.assertEqual((d["stop"], len(d["problems"]), d["approved"]), (ask.STOP, 1, []))
        self.assertIn("Beta wants to use something from Alpha", d["links"][0])


for _n in Approval.WAYS:  # each its own test, so they run side by side
    setattr(Approval, "test_guard_" + _n, lambda self, n=_n: self.way(n))
for _n in Approval.HOOKS:
    setattr(Approval, "test_hook_" + _n, lambda self, n=_n: self.hook(n))


class Agreement(unittest.TestCase):
    """the CLI and the guards on the real repo: one verdict"""

    def test_real_repo(self):
        eng = Engine(ROOT)
        s = eng.worktree()
        tl, iso = eng.tl, eng.iso
        fr, mods, ins = iso.load_fastrel()
        owners = iso.Owners(json.loads(iso.OWNERS.read_text(encoding="utf-8")), mods)
        files = iso.mod_files()
        read = lambda f: (ROOT / f).read_text(encoding="utf-8", errors="replace")
        guard, reg, _ = tl.gather(ROOT, fr, mods, ins, owners, files, read)
        same = lambda xs: sorted({(f, n, c.lower(), ok) for f, n, c, ok in xs})
        ours = [(x["file"], x["line"], x["from"], x["state"] == "declared") for x in s.links if x["kind"] == "dll" and x["state"] != "unresolved"]
        theirs = same([(f, n, c, bool(ok)) for f, n, _, c, t, ok in guard if c != t])  # a module asking for itself is no link
        self.assertEqual([x for x in theirs if x not in same(ours)], [])
        # names put together from pieces: the engine sees them on top, and guard:arch fails on those
        errs = iso.failures(iso.g1(fr, owners, files), iso.g4(fr, owners, files))
        self.assertEqual(bool(errs), any(x["kind"] in ("source", "guard") and x["state"] == "undeclared" for x in s.links))


# ---------------------------------------------------------------- the runner
def use_template(d, guarded=None):
    Fake.template, Fake.guarded = d, guarded


def run_one(name):
    """one test, "Class.test", in this process -> (name, tests run, seconds, what went wrong, why it was skipped)"""
    t = time.perf_counter()
    res = unittest.TestResult()
    unittest.TestLoader().loadTestsFromName(name, sys.modules[__name__]).run(res)
    bad = [text for _, text in res.failures + res.errors] + ["it was expected to fail" for _ in res.unexpectedSuccesses]
    return name, res.testsRun, time.perf_counter() - t, bad, [why for _, why in res.skipped]


def names(part):
    """every test in this file, new classes too"""
    todo, out = [unittest.TestLoader().loadTestsFromModule(sys.modules[__name__])], []
    while todo:
        x = todo.pop()
        if isinstance(x, unittest.TestSuite):
            todo += x
        else:
            out.append(f"{type(x).__name__}.{x._testMethodName}")
    return sorted(n for n in out if part.lower() in n.lower())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-k", default="", metavar="PART", help="only tests with this in their Class.name")
    ap.add_argument("-j", type=int, default=min(6, os.cpu_count() or 1), metavar="N", help="processes")
    ap.add_argument("-v", action="store_true", help="name and time of every test")
    a = ap.parse_args()
    t, want, got = time.perf_counter(), names(a.k), []
    if not want:
        sys.exit(f"no test has {a.k!r} in its name")

    def done(r):
        got.append(r)
        name, ran, secs, bad, skipped = r
        if not ran and not skipped:
            bad.append("the test did not run")
        if bad or skipped or a.v:
            print(f"{'FAIL' if bad else 'skip' if skipped else 'ok'}: {name} {secs:.1f}s {'; '.join(skipped)}", *bad, sep="\n", flush=True)
    by_itself = [n for n in want if getattr(getattr(globals()[n.split(".")[0]], n.split(".")[1]), "alone", False)]
    d = tempfile.mkdtemp(prefix="arch_template_")
    try:
        make_template(d + "/plain")
        make_guarded(d + "/guarded", d + "/plain")
        both = (d + "/plain", d + "/guarded")
        use_template(*both)
        with concurrent.futures.ProcessPoolExecutor(max(1, a.j), initializer=use_template, initargs=both) as pool:
            jobs = [pool.submit(run_one, n) for n in want if n not in by_itself]
            for j in concurrent.futures.as_completed(jobs):
                done(j.result())  # raises when a process died
        for n in by_itself:
            done(run_one(n))
    finally:
        rmtree(d)
    failed = sorted(r[0] for r in got if r[3]) + [f"{n} (no result)" for n in want if n not in {r[0] for r in got}]
    print(f"Ran {len(got)} of {len(want)} tests in {time.perf_counter() - t:.1f}s")
    print("FAILED: " + ", ".join(failed) if failed else "OK")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
