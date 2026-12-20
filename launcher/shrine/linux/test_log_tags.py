"""2.0.28 log tags: Mod Forge's "Last launch" reads logs written as "[HH:MM:SS.mmm] [mod][level][area] TAG: msg"
(mod/common/n3logtag.h; Nioh3Engine.log moved to the same shape) exactly like the old untagged ones.

Runs the ForgeReportTests last-launch test on a tagged copy of its fixture. Run: python -m unittest test_log_tags
"""
import os
import unittest

import test_shrine
from test_shrine import write


class TaggedLastLaunchTests(test_shrine.ForgeReportTests):
    def _launch_fixture(self):
        import time as _t
        ef = os.path.join(self.game, "Performance", "EngineFix")
        os.makedirs(ef)
        write(self.g("Nioh3Engine.log"), b"[10:00:00.000] [loader][info][update] Loader: Nioh3Engine loader, Core API v3\n"
              b"[10:00:00.100] [loader][info][update] Loader: done: 5 of 9 modules loaded (0 from manifests)\n")
        t0 = _t.time() - 2
        st = self.rep.begin_launch(self.settings, self.game, "Steam", False, ["Mods/Weather", "Performance/EngineFix"], t0)
        with open(self.g("Nioh3Engine.log"), "a", encoding="utf-8") as fh:
            fh.write("[11:00:00.000] [loader][info][update] Loader: Nioh3Engine loader, Core API v3\n"
                     "[11:00:00.010] [loader][info][update] Loader: plugins: 1 of 2 loaded\n"
                     "[11:00:00.011] [loader][warn][update] Loader: plugins\\Bad.dll: nioh3_plugin_initialize false, unloaded (game 3.0.2.0)\n"
                     "[11:00:00.020] [loader][info][update] Loader: EngineFix loaded (0)\n"
                     "[11:00:00.030] [loader][info][update] Loader: ColorFilters loaded + init (7)\n"
                     "[11:00:00.040] [loader][err][update] Loader: Weather load failed, error 126\n"
                     "[11:00:00.050] [loader][info][update] Loader: DpsMeter off ([Mods] DpsMeter=0)\n"
                     "[11:00:00.060] [loader][info][update] Loader: done: 20 of 21 modules loaded (0 from manifests)\n")
        write(os.path.join(ef, "Nioh3EngineFix.log"),
              b"[11:00:00.001] [enginefix][info][core] Nioh3EngineFix 2.0.16 (built Dec 18 2026) - native port\n"
              b"[11:00:00.002] [enginefix][warn][fps] CBU: SynFlushCbvTables differ - not installed\n"
              b"[11:00:00.003] [enginefix][info][fps] PCM: installed\n")
        write(os.path.join(ef, "Nioh3EngineFix.skipped.txt"), b"pid=1234\nskipped, pattern not found: EngineFix P1E7 (unknown game build) ([Patches] P1E7)\n")
        write(self.g("Nioh3EngineFix-crash-20261218-120000.txt"), b"crash")
        write(self.g("Nioh3EngineFix-crash-20200101-000000.txt"), b"old")
        os.utime(self.g("Nioh3EngineFix-crash-20200101-000000.txt"), (t0 - 10800, t0 - 10800))
        return st, t0

    def test_tagged_head_line_shown_without_tags(self):
        st, t0 = self._launch_fixture()
        self.rep.evaluate(self.game, st, t0 + 5)
        self.rep.tick(self.settings, self.game, st, t0 + 30)
        det = "\n".join(st["details"])
        self.assertIn(": Nioh3EngineFix 2.0.16 (built Dec 18 2026)", det)
        self.assertNotIn("[enginefix][info][core] Nioh3EngineFix", det)


def load_tests(loader, tests, pattern):  # only the tagged copies, not every inherited ForgeReportTests test again
    suite = unittest.TestSuite()
    for name in ("test_last_launch_reads_loader_mod_logs_skips_and_crashes", "test_tagged_head_line_shown_without_tags"):
        suite.addTest(TaggedLastLaunchTests(name))
    return suite


if __name__ == "__main__":
    unittest.main()
