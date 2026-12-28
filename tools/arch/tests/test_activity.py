"""Tests for live programming/editing/building/testing activity tracking (archlib/activity.py + server /activity)."""
import json
import sys
import tempfile
import time
import unittest
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from archlib import activity, server  # noqa: E402


MODULES = {
    "CombatFlow": {"folder": "mod/combatflow", "title": "Combat Flow", "role": "mod"},
    "Roguelike": {"folder": "mod/roguelike", "title": "Roguelike", "role": "mod"},
    "Menu": {"folder": "mod/tools/menu", "title": "Menu", "role": "tool"},
    "EngineFix": {"folder": "mod/Nioh3EngineFix", "title": "Engine Fix", "role": "mod"},
}


class ActivityUnitTests(unittest.TestCase):
    def test_map_path_to_module_longest_prefix(self):
        self.assertEqual(activity.map_path_to_module("mod/combatflow/gs_calc.h", MODULES), "CombatFlow")
        self.assertEqual(activity.map_path_to_module("mod\\tools\\menu\\menu\\items.h", MODULES), "Menu")
        self.assertEqual(activity.map_path_to_module("launcher/forge-core/Clash.cs", MODULES), "ModForge")
        self.assertEqual(activity.map_path_to_module("tools/arch/archlib/server.py", MODULES), "ArchApp")
        self.assertEqual(activity.map_path_to_module("README.md", MODULES), "Repo")

    def test_parse_worktree_and_porcelain_status(self):
        wt_txt = (
            "worktree C:/Users/Dev/nioh3-engine\nHEAD aabbccdd1122\nbranch refs/heads/main\n\n"
            "worktree D:/nioh3-wt-tmp/combat-flow\nHEAD 112233445566\nbranch refs/heads/feat/combat-flow\n\n"
            "worktree D:/nioh3-wt-tmp/detached\nHEAD 998877665544\ndetached\n"
        )
        wts = activity.parse_worktree_list(wt_txt)
        self.assertEqual(len(wts), 3)
        self.assertEqual(wts[0]["branch"], "main")
        self.assertEqual(wts[1]["name"], "combat-flow")
        self.assertEqual(wts[1]["branch"], "feat/combat-flow")
        self.assertEqual(wts[2]["branch"], "(detached)")

        st_txt = " M mod/combatflow/gs_calc.h\n?? mod/roguelike/new.h\nR  old.h -> mod/tools/menu/new.h\n"
        st = activity.parse_porcelain_status(st_txt)
        self.assertEqual(st, [("M", "mod/combatflow/gs_calc.h"), ("??", "mod/roguelike/new.h"), ("R", "mod/tools/menu/new.h")])

    def test_classify_process_build_test_git_and_ignore(self):
        wts = [
            {"name": "combat-flow", "branch": "feat/combat-flow", "path": "D:/nioh3-wt-tmp/combat-flow", "modules": ["CombatFlow"]},
            {"name": "roguelike", "branch": "work/roguelike-builds", "path": "D:/roguelike-builds/code", "modules": ["Roguelike"]},
        ]
        # Build via ziglang
        b = activity.classify_process(101, "python.exe", 'py -m ziglang cc "D:\\nioh3-wt-tmp\\combat-flow\\mod\\combatflow\\combatflow.c"', wts, MODULES, 4.2)
        self.assertIsNotNone(b)
        self.assertEqual(b["phase"], "building")
        self.assertEqual(b["module"], "CombatFlow")
        self.assertEqual(b["worktree"], "combat-flow")

        # Test runner
        t = activity.classify_process(102, "rl_meta_test.exe", 'D:\\roguelike-builds\\code\\mod\\roguelike\\build\\rl_meta_test.exe', wts, MODULES, 1.5)
        self.assertIsNotNone(t)
        self.assertEqual(t["phase"], "testing")
        self.assertEqual(t["module"], "Roguelike")

        # Ignored arch app and bridge watch
        self.assertIsNone(activity.classify_process(103, "python.exe", 'py D:/nioh3-wt-tmp/combat-flow/tools/arch/arch.py ui', wts, MODULES))
        self.assertIsNone(activity.classify_process(104, "python.exe", 'py gemini_direct.py --channel nioh3 watch', wts, MODULES))

    def test_swarm_vs_solo_and_hotspot_collision(self):
        now = time.time()
        w1 = {"name": "wt-a", "branch": "feat/a", "path": "D:/wt/a", "head": "aaa", "phase": "editing",
              "modules": ["CombatFlow"], "files": [{"file": "mod/combatflow/a.h", "code": "M", "module": "CombatFlow", "age_s": 5.0}],
              "last_commit": "wip", "last_commit_age_s": 60.0, "latest_age_s": 5.0}
        w2 = {"name": "wt-b", "branch": "feat/b", "path": "D:/wt/b", "head": "bbb", "phase": "editing",
              "modules": ["CombatFlow", "Roguelike"], "files": [{"file": "mod/combatflow/b.h", "code": "M", "module": "CombatFlow", "age_s": 8.0}],
              "last_commit": "wip2", "last_commit_age_s": 90.0, "latest_age_s": 8.0}
        p2 = {"pid": 555, "name": "gs_calc_test.exe", "phase": "testing", "module": "CombatFlow", "modules": ["CombatFlow"],
              "worktree": "wt-b", "branch": "feat/b", "path": "D:/wt/b", "cmd": "gs_calc_test.exe", "age_s": 2.0}

        # Solo
        solo = activity.build_snapshot([w1], [], [], MODULES, now)
        self.assertEqual(solo["mode"], "solo")
        self.assertEqual(solo["counts"]["active_workers"], 1)
        self.assertEqual(solo["counts"]["hotspots"], 0)
        self.assertEqual(solo["by_module"]["CombatFlow"]["phase"], "editing")

        # Swarm + collision on CombatFlow + testing phase precedence
        swarm = activity.build_snapshot([w1, w2], [p2], [], MODULES, now)
        self.assertEqual(swarm["mode"], "swarm")
        self.assertEqual(swarm["counts"]["active_workers"], 2)
        self.assertEqual(swarm["counts"]["hotspots"], 1)
        self.assertTrue(swarm["by_module"]["CombatFlow"]["collision"])
        self.assertEqual(swarm["by_module"]["CombatFlow"]["phase"], "testing")
        self.assertEqual(len(swarm["hotspots"]), 1)
        self.assertEqual(swarm["hotspots"][0]["module"], "CombatFlow")

        # Explicit pulse file read + TTL filtering
        with tempfile.TemporaryDirectory() as td:
            pd = Path(td) / "arch-pulse"
            pd.mkdir()
            (pd / "worker1.json").write_text(json.dumps({"worker": "builder-1", "phase": "building", "module": "Menu", "ts": now - 5}), encoding="utf-8")
            (pd / "stale.json").write_text(json.dumps({"worker": "old", "phase": "editing", "module": "Menu", "ts": now - 999}), encoding="utf-8")
            pulses = activity.read_pulses(td, now)
            self.assertEqual(len(pulses), 1)
            self.assertEqual(pulses[0]["worker"], "builder-1")

    def test_scan_rebuilds_and_auto_summary(self):
        now = time.time()
        with tempfile.TemporaryDirectory() as td:
            bdir = Path(td) / "mod" / "combatflow" / "build"
            bdir.mkdir(parents=True)
            (bdir / "Nioh3CombatFlow.dll").write_bytes(b"MZ" + b"\0" * 4096)
            (bdir / "gs_calc_test.exe").write_bytes(b"MZ")  # *_test.exe ignored
            rbs = activity.scan_rebuilds(td, MODULES, now)
            self.assertEqual(len(rbs), 1)
            self.assertEqual(rbs[0]["name"], "Nioh3CombatFlow.dll")
            self.assertEqual(rbs[0]["module"], "CombatFlow")
            self.assertTrue(rbs[0]["at"])
            w = {"name": "combat-flow", "branch": "feat/combat-flow", "path": td, "head": "abc", "phase": "editing",
                 "modules": ["CombatFlow"], "file_count": 2,
                 "files": [{"file": "mod/combatflow/gs_calc.h", "code": "M", "module": "CombatFlow", "at": "17:01:00", "age_s": 5.0}],
                 "rebuilt": [{k: v for k, v in rbs[0].items() if k != "_mtime"}],
                 "last_commit": "test", "last_commit_age_s": 10.0, "latest_age_s": 5.0}
            snap = activity.build_snapshot([w], [], [], MODULES, now)
            self.assertIn("Nioh3CombatFlow.dll", " ".join(snap["summary"]["lines"]))
            self.assertEqual(snap["summary"]["changed_files"], 2)
            self.assertEqual(snap["summary"]["rebuilt_count"], 1)
            self.assertIn("17:01:00", snap["summary"]["lines"][0])

    def test_deleted_file_is_not_edited_now(self):
        with tempfile.TemporaryDirectory() as td:
            old = time.time() - 7200
            (Path(td) / "mod").mkdir()
            __import__("os").utime(Path(td) / "mod", (old, old))
            real, activity.git = activity.git, lambda root, *a: " D mod/gone.h\n" if a[0] == "status" else ""
            try:
                w = activity.Tracker(td)._inspect_worktree({"name": "x", "branch": "b", "path": td}, MODULES, time.time())
            finally:
                activity.git = real
            self.assertEqual(w["phase"], "dirty")

    SUITES = "#: matrix | Mods together\n#: abi | Shared formats\nc matrix py mod/tests/m.py\nc abi py -I tools/abi_lock.py --check\n"

    def write_run(self, td, run, start, states, pid=1, worktree="try9"):
        d = Path(td) / "arch-pulse" / "tests"
        d.mkdir(parents=True, exist_ok=True)
        rows = [dict(id=i, name=i.title(), script=i, state=s, start=None if s == "waiting" else start, end=start + 5 if s in ("passed", "failed") else None, exit=None) for i, s in states]
        (d / f"{run}.json").write_text(json.dumps(dict(run=run, pid=pid, worktree=worktree, folder="x", start=start, suites=rows)), encoding="utf-8")

    def test_suites_running_waiting_and_done(self):
        now = time.time()
        with tempfile.TemporaryDirectory() as td:
            self.assertEqual(activity.read_suites(td, now), {})
            self.write_run(td, "a", now - 60, [("matrix", "passed"), ("abi", "running"), ("menu", "waiting")])
            t = activity.read_suites(td, now, alive=lambda *a: True)["try9"]
            self.assertEqual((t["live"], t["done"], t["total"], t["failed"]), (True, 1, 3, 0))
            self.assertEqual([r["state"] for r in t["rows"]], ["passed", "running", "waiting"])
            snap = activity.build_snapshot([{"name": "try9", "branch": "try/9", "path": td, "phase": "idle", "modules": [], "files": []}], [], [], MODULES, now, suites={"try9": t})
            self.assertEqual((snap["workers"][0]["phase"], snap["workers"][0]["active"], snap["workers"][0]["tests"]["done"]), ("testing", True, 1))
            # the run was killed: nothing runs or waits for ever
            t = activity.read_suites(td, now, alive=lambda *a: False)["try9"]
            self.assertFalse(t["live"])
            self.assertEqual([r["state"] for r in t["rows"]], ["passed", "stopped", "not run"])
            (Path(td) / "arch-pulse" / "tests" / "half.json").write_text('{"run": ', encoding="utf-8")
            self.assertIn("try9", activity.read_suites(td, now, alive=lambda *a: True))

    def test_a_failed_suite_stays_until_it_runs_again(self):
        now, yes = time.time(), lambda *a: True
        with tempfile.TemporaryDirectory() as td:
            self.write_run(td, "a", now - 9000, [("matrix", "failed"), ("abi", "passed")])
            self.assertEqual([r["id"] for r in activity.read_suites(td, now, yes)["try9"]["rows"]], ["matrix"])  # long done: only what failed
            self.write_run(td, "b", now - 60, [("abi", "running")])
            t = activity.read_suites(td, now, yes)["try9"]
            self.assertEqual((t["failed"], t["done"], t["total"], len(t["rows"])), (1, 0, 1, 2))
            self.write_run(td, "c", now - 30, [("matrix", "waiting")])
            self.assertEqual(activity.read_suites(td, now, yes)["try9"]["failed"], 0)
            self.assertEqual(activity.read_suites(td, now, lambda *a: False)["try9"]["failed"], 1)  # killed before its turn
            self.assertEqual(len(activity.read_suites(td, now, yes)["try9"]["rows"]), 2)  # two runs at once
        with tempfile.TemporaryDirectory() as td:
            self.write_run(td, "a", now - 3 * 86400, [("matrix", "failed")])
            self.assertEqual(activity.read_suites(td, now, yes), {})

    def test_suites_started_side_by_side_are_one_run(self):
        now = time.time()
        with tempfile.TemporaryDirectory() as td:
            self.write_run(td, "old", now - 9000, [("forge", "passed")])
            self.write_run(td, "a", now - 300, [("matrix", "passed")], pid=1)
            self.write_run(td, "b", now - 299, [("abi", "failed")], pid=2)
            self.write_run(td, "c", now - 298, [("menu", "running"), ("arch", "waiting")], pid=3)
            t = activity.read_suites(td, now, alive=lambda pid, start: pid == 3)["try9"]
            self.assertEqual((t["live"], t["done"], t["total"], t["failed"], round(now - t["start"])), (True, 2, 4, 1, 300))
            self.write_run(td, "c", now - 298, [("menu", "passed"), ("arch", "passed")], pid=3)
            t = activity.read_suites(td, now, alive=lambda *a: False)["try9"]
            self.assertEqual((t["live"], t["done"], t["total"], t["failed"]), (False, 4, 4, 1))

    def test_alive_knows_this_process(self):
        me = __import__("os").getpid()
        self.assertTrue(activity.alive(me, time.time()))
        self.assertFalse(activity.alive(0, time.time() - 7200))
        if sys.platform == "win32":
            self.assertFalse(activity.alive(me, time.time() - 90000))  # older than this process: the number was used again
            p = __import__("subprocess").Popen([sys.executable, "-c", ""])
            p.wait()
            self.assertFalse(activity.alive(p.pid, time.time()))

    def test_a_suite_without_a_status_is_seen_in_the_process_list(self):
        now = time.time()
        with tempfile.TemporaryDirectory(dir="C:/" if sys.platform == "win32" and " " in tempfile.gettempdir() else None) as td:
            (Path(td) / "suites.sh").write_text(self.SUITES, encoding="utf-8")
            (Path(td) / "suites.bat").write_text("@echo off\ncd /d C:\\x\\try9\n%*\n", encoding="utf-8")
            bat = str(Path(td) / "suites.bat")
            if sys.platform != "win32":
                self.skipTest("suites.bat is for Windows")
            raw = [{"pid": 5, "ppid": 1, "name": "cmd.exe", "cmd": f"cmd.exe /c {bat} py mod/tests/m.py", "age": 30.0},
                   {"pid": 6, "ppid": 5, "name": "python.exe", "cmd": "python mod/tests/test_m.py C:/x/try9", "age": 29.0}]
            t = activity.suites_from_processes(raw, now, {})["try9"]
            self.assertEqual([(r["name"], r["state"]) for r in t["rows"]], [("Mods together", "running")])
            self.assertIsNone(t["total"])  # what is done is not known, so it is not said
            self.assertEqual(activity.suites_from_processes(raw, now, {"try9": {"live": True, "rows": []}}), {})
            self.assertEqual(activity.find_jobs(raw, [{"name": "try9", "branch": "b", "path": "C:/x/try9", "modules": []}], MODULES), [])

    def test_a_relative_build_belongs_to_who_started_it(self):
        wts = [{"name": "wt", "branch": "b", "path": "D:/wt", "modules": []}]
        raw = [{"pid": 1, "ppid": 0, "name": "bash.exe", "cmd": 'bash -c "cd D:/wt && cmd /c mod/roguelike/build.bat"', "age": 9.0},
               {"pid": 2, "ppid": 1, "name": "cmd.exe", "cmd": "cmd /c mod/roguelike/build.bat", "age": 8.0},
               {"pid": 3, "ppid": 2, "name": "cl.exe", "cmd": "cl.exe /c x.cpp", "age": 1.0},
               {"pid": 4, "ppid": 99, "name": "cl.exe", "cmd": "cl.exe /c other.cpp", "age": 1.0}]
        self.assertEqual([(j["pid"], j["phase"], j["module"], j["worktree"]) for j in activity.find_jobs(raw, wts, MODULES)], [(2, "building", "Roguelike", "wt")])

    def test_an_agent_without_a_checkout_is_no_overlap_with_itself(self):
        now = time.time()
        wt = lambda n: {"name": n, "branch": n, "path": "D:/" + n, "phase": "editing", "modules": ["Menu"], "files": [], "latest_age_s": 3.0}
        pulse = lambda n, at="": {"worker": n, "role": "", "phase": "editing", "module": "Menu", "worktree": at, "branch": "", "detail": "", "age_s": 1.0}
        spots = lambda wts, pulses: activity.build_snapshot(wts, [], pulses, MODULES, now)["counts"]["hotspots"]
        self.assertEqual(spots([wt("a")], [pulse("One")]), 0)
        self.assertEqual(spots([wt("a")], [pulse("One"), pulse("Two")]), 1)
        self.assertEqual(spots([wt("a")], [pulse("One", "a"), pulse("Two")]), 1)
        self.assertEqual(spots([wt("a"), wt("b")], []), 1)

    def test_git_log_of_a_test_is_no_test_and_nothing_is_guessed(self):
        wts = [{"name": "wt", "branch": "b", "path": "D:/wt", "modules": ["Roguelike", "Menu"]}]
        mods = dict(MODULES, CombatColors={"folder": "mod/combatcolors", "title": "Combat Colors", "role": "mod"})
        jobs = lambda *raw: [(j["phase"], j["modules"]) for j in activity.find_jobs(list(raw), wts, mods)]
        app = {"pid": 1, "ppid": 0, "name": "python.exe", "cmd": "python D:/wt/tools/arch/arch.py ui --keep", "age": 99.0}
        log = {"pid": 2, "ppid": 1, "name": "git.exe", "cmd": "git -c core.quotepath=false log -- mod/**/tests/test_x.py mod/shared/a.h D:/wt/mod/tests/test_m.py", "age": 1.0}
        self.assertEqual(jobs(app, log), [])
        self.assertEqual(jobs(dict(log, ppid=0)), [])  # also when somebody else asks
        self.assertEqual(jobs(app, {"pid": 3, "ppid": 1, "name": "git.exe", "cmd": "git -C D:/wt fetch", "age": 1.0}), [])
        self.assertEqual(jobs({"pid": 3, "ppid": 0, "name": "git.exe", "cmd": "git -C D:/wt commit -m x", "age": 1.0}), [("git", [])])
        exe = {"pid": 4, "ppid": 0, "name": "cc_codes_test.exe", "cmd": "build\\cc_codes_test.exe", "exe": "D:\\wt\\mod\\combatcolors\\build\\cc_codes_test.exe", "age": 1.0}
        self.assertEqual(jobs(exe), [("testing", ["CombatColors"])])
        self.assertEqual(jobs({"pid": 5, "ppid": 0, "name": "python.exe", "cmd": "python D:/wt/test_y.py mod/**/x mod/tests/test_y.py", "age": 1.0}), [("testing", [])])

    def test_two_checkouts_with_one_name_and_two_agents_in_one(self):
        now = time.time()
        a = {"name": "try9", "branch": "(detached)", "path": "C:/x/try9", "phase": "editing", "modules": ["Menu"], "files": [{"file": "a", "code": "M", "module": "Menu", "age_s": 3.0}], "file_count": 1, "latest_age_s": 3.0}
        b = {"name": "try9", "branch": "try/9", "path": "D:/x/try9", "phase": "idle", "modules": [], "files": [], "file_count": 0, "latest_age_s": 1e9}
        pulse = lambda n: {"worker": n, "role": "", "phase": "editing", "module": "", "worktree": "try9", "branch": "", "detail": n + ": x", "age_s": 1.0}
        for order in ([a, b], [b, a]):
            w, = activity.build_snapshot(order, [], [pulse("One"), pulse("Two")], MODULES, now)["workers"]
            self.assertEqual((w["branch"], w["phase"], w["file_count"], w["modules"]), ("try/9", "editing", 1, ["Menu"]))
            self.assertEqual([x["worker"] for x in w["agents"]], ["One", "Two"])

    def test_server_activity_endpoint_and_token_guard(self):
        repo = Path(__file__).resolve().parents[3]
        srv, st, url = server.start(repo, open_window=False) if False else server.start(repo, toast=False)
        t = __import__("threading").Thread(target=srv.serve_forever, daemon=True)
        t.start()
        try:
            # Wait briefly for /activity to finish first poll
            base, qs = url.split("?", 1)
            for _ in range(40):
                with urllib.request.urlopen(f"{base}activity?{qs}", timeout=5) as r:
                    data = json.loads(r.read().decode("utf-8"))
                if not data.get("loading"):
                    break
                time.sleep(0.25)
            self.assertIn(data["mode"], ("idle", "solo", "swarm"))
            self.assertIn("counts", data)
            self.assertIn("workers", data)
            self.assertGreaterEqual(data["counts"]["total_worktrees"], 1)
            # Token guard must reject missing token with 403
            with self.assertRaises(urllib.error.HTTPError) as ctx:
                urllib.request.urlopen(f"{base}activity", timeout=5)
            self.assertEqual(ctx.exception.code, 403)
        finally:
            st.stop.set()
            srv.shutdown()
            srv.server_close()

    def test_setup_x64_does_not_steal_worktree_from_target(self):
        wts = [
            {"name": "nioh3-engine", "branch": "deepseek/perf-drafts-93389-ds0", "path": "C:/Users/Dev/nioh3-engine", "modules": []},
            {"name": "try173", "branch": "try/173", "path": "C:/nioh3-wt-c/try173", "modules": ["Roguelike"]},
        ]
        cmd = 'cmd /c "call "C:\\Users\\Dev\\nioh3-engine\\tools\\msvc\\setup_x64.bat" >nul && call "C:\\nioh3-wt-c\\try173\\mod\\roguelike\\build.bat""'
        cl = activity.classify_process(901, "cmd.exe", cmd, wts, MODULES, 5.0)
        self.assertIsNotNone(cl)
        self.assertEqual(cl["worktree"], "try173")
        self.assertEqual(cl["branch"], "try/173")
        self.assertEqual(cl["module"], "Roguelike")

    def test_detect_agent_from_parent_chain(self):
        wts = [{"name": "try173", "branch": "try/173", "path": "C:/nioh3-wt-c/try173", "modules": ["Menu"]}]
        raw = [
            {"pid": 10, "ppid": 1, "name": "language_server_windows_x64.exe", "exe": "C:/Antigravity/language_server_windows_x64.exe", "cmd": "language_server --gemini", "age": 300.0},
            {"pid": 20, "ppid": 10, "name": "powershell.exe", "exe": "C:/Windows/System32/powershell.exe", "cmd": "powershell build", "age": 20.0},
            {"pid": 30, "ppid": 20, "name": "cmd.exe", "exe": "C:/Windows/System32/cmd.exe", "cmd": 'cmd /c "C:\\nioh3-wt-c\\try173\\mod\\tools\\menu\\build.bat"', "age": 10.0},
        ]
        jobs = activity.find_jobs(raw, wts, MODULES)
        self.assertEqual(len(jobs), 1)
        self.assertEqual(jobs[0]["agent"], "Gemini")
        snap = activity.build_snapshot([dict(wts[0], phase="idle", files=[], rebuilt=[], last_commit="x", last_commit_age_s=60.0, latest_age_s=60.0)], jobs, [], MODULES, time.time())
        self.assertEqual(snap["workers"][0]["agent"], "Gemini")

    def test_compute_worker_impact_task_vs_summary(self):
        now = time.time()
        links = [
            {"from": "CombatFlow", "to": "Menu", "kind": "service", "name": "menustate", "state": "declared"},
            {"from": "Roguelike", "to": "Menu", "kind": "service", "name": "menustate", "state": "declared"},
        ]
        # Cross-layer: touches Menu (Tool) and ModForge (Mod Manager); Menu rebuilt, ModForge still needs rebuild
        w = {
            "name": "neon-no-hardcode", "branch": "feat/neon-no-hardcode", "path": "D:/wt/neon", "phase": "editing",
            "agent": "Gemini", "modules": ["Menu", "ModForge"], "file_count": 2,
            "files": [
                {"file": "mod/tools/menu/menu.cpp", "code": "M", "module": "Menu", "at": "19:00:00", "age_s": 120.0},
                {"file": "launcher/forge-core/Settings.cs", "code": "M", "module": "ModForge", "at": "19:01:55", "age_s": 5.0},
            ],
            "rebuilt": [{"name": "Nioh3Menu.dll", "file": "mod/tools/menu/build/Nioh3Menu.dll", "module": "Menu", "at": "19:01:30", "age_s": 30.0, "kb": 1895.0}],
            "last_commit": "Remove hardcoded lists", "last_commit_age_s": 60.0, "latest_age_s": 5.0,
        }
        snap = activity.build_snapshot([w], [], [], MODULES, now, links=links)
        imp = snap["workers"][0]["impact"]
        self.assertEqual(imp["task"]["agent"], "Gemini")
        self.assertIn("Remove hardcoded lists", imp["task"]["title"])
        self.assertEqual(imp["touched"]["count"], 2)
        self.assertIn("Tools", imp["touched"]["layers"])
        self.assertIn("Mod Manager", imp["touched"]["layers"])
        self.assertEqual([r["name"] for r in imp["compiled"]["rebuilt"]], ["Nioh3Menu.dll"])
        self.assertEqual(imp["compiled"]["needs_rebuild"], ["ModForge"])
        self.assertEqual(set(imp["affected"]["downstream"]), {"CombatFlow", "Roguelike"})
        self.assertEqual(imp["affected"]["scope"], "Cross-layer")
        self.assertGreaterEqual(len(snap["summary"]["impacts"]), 1)

    def test_independence_stack_reads_real_repo(self):
        repo = Path(__file__).resolve().parents[3]
        fake_cur = type("C", (), {
            "modules": {
                "A": {"manifest": "mod/a/manifest.ini", "role": "mod"},
                "Menu": {"manifest": "mod/tools/menu/manifest.ini", "role": "tool", "folder": "mod/tools/menu"},
                "Reports": {"manifest": "mod/tools/reports/manifest.ini", "role": "tool", "folder": "mod/tools/reports"},
            },
            "links": [{"from": "ModCombos", "to": "core", "kind": "service", "name": "combos"}],
        })()
        st = server.build_independence_stack(repo, fake_cur)
        app_titles = [x["title"] for x in st["apps"]]
        con_titles = [x["title"] for x in st["contracts"]]
        self.assertIn("Installer / Setup", app_titles)
        self.assertIn("Updater", app_titles)
        self.assertIn("Mod Discovery & Import", app_titles)
        self.assertIn("Loader & Clash Fix", app_titles)
        self.assertIn("Settings, Hotkeys & Presets", app_titles)
        self.assertIn("Report Bundler", app_titles)
        self.assertIn("Mod Forge & Linux Shrine", app_titles)
        self.assertIn("Manifests", con_titles)
        self.assertIn("Settings & Switches", con_titles)
        self.assertIn("Shared ABI", con_titles)
        self.assertIn("Guards & Fastrel", con_titles)
        self.assertEqual(st["combo_hub"], "ModCombos")
        self.assertIn("Menu", st["tool_groups"]["menu"])
        self.assertIn("Reports", st["tool_groups"]["reports"])

    def test_offline_menu_tests_map_to_menu_not_enginefix(self):
        self.assertEqual(activity.map_path_to_module("mod/Nioh3EngineFix/tests/menu_look_test.cpp", MODULES), "Menu")
        self.assertEqual(activity.map_path_to_module("mod/Nioh3EngineFix/tests/run_menu_tabbar_test.py", MODULES), "Menu")
        self.assertEqual(activity.map_path_to_module("mod/Nioh3EngineFix/src/main.cpp", MODULES), "EngineFix")
        self.assertEqual(
            activity.format_proc_label("python.exe", "py -3 mod/Nioh3EngineFix/tests/run_menu_look_test.py", "testing"),
            "Offline menu test (menu_look_test)",
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
