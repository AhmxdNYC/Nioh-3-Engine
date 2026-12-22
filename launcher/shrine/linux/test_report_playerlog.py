"""The report bundle always carries Nioh3PlayerLog.txt (+ .txt.old), only its newest part, tagged [playerlog] in the index.

Run: python test_report_playerlog.py   (from launcher/shrine/linux)
"""
import io
import json
import os
import shutil
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shrine_report as rep  # noqa: E402


def write(p, data):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as fh:
        fh.write(data)


def pl_lines(n, start=0):
    return "".join("12:%02d:%02d.000  +%-7d PAD  down A  | 61 fps 16.4 ms\n" % ((i // 60) % 60, i % 60, i * 1000)
                   for i in range(start, start + n))


class PlayerLogBundle(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="shrine-playerlog-")
        self.game = os.path.join(self.tmp, "game")
        write(os.path.join(self.game, "Nioh3.exe"), b"MZ")
        self.settings = os.path.join(self.tmp, "cfg", "game-folder.txt")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def bundle(self):
        b = rep.build_bundle(self.game, self.settings, "report text", 1)
        z = zipfile.ZipFile(io.BytesIO(b["zip"]))
        return b, z, json.loads(z.read("REPORT_INDEX.json"))

    def test_small_player_log_whole_and_tagged(self):
        write(os.path.join(self.game, "Nioh3PlayerLog.txt"), (pl_lines(5) + "12:00:09.000  +9000    CLK  wall 1000 ms  failed 3\n").encode())
        write(os.path.join(self.game, "Nioh3PlayerLog.txt.old"), pl_lines(3).encode())
        b, z, idx = self.bundle()
        names = z.namelist()
        self.assertIn("logs/Nioh3PlayerLog.txt", names)
        self.assertIn("logs/Nioh3PlayerLog.txt.old", names)
        self.assertEqual(z.read("logs/Nioh3PlayerLog.txt").decode().count("PAD  down A"), 5)
        files = {f["path"]: f for f in idx["files"]}
        self.assertEqual(files["logs/Nioh3PlayerLog.txt"]["mod"], "playerlog")
        self.assertEqual(files["logs/Nioh3PlayerLog.txt.old"]["mod"], "playerlog")
        self.assertEqual(files["logs/Nioh3PlayerLog.txt"]["errors"] + files["logs/Nioh3PlayerLog.txt"]["warnings"], 0)
        self.assertIn("Nioh3PlayerLog.txt (+ .old)", z.read("manifest.txt").decode())
        self.assertEqual(b["logs"], 2)

    def test_big_player_log_keeps_newest_part(self):
        big = pl_lines(80000)  # ~4 MB
        write(os.path.join(self.game, "Nioh3PlayerLog.txt"), (big + "12:59:59.000  +1       LOG  the newest line\n").encode())
        write(os.path.join(self.game, "Nioh3PlayerLog.txt.old"), big.encode())
        b, z, idx = self.bundle()
        t = z.read("logs/Nioh3PlayerLog.txt").decode()
        self.assertTrue(t.startswith("...("))
        self.assertTrue(t.rstrip().endswith("LOG  the newest line"))
        self.assertLessEqual(len(t.encode()), rep.PLAYER_LOG_TAIL[0] + 400)
        self.assertRegex(t.split("\n")[1], r"^\d\d:\d\d:\d\d\.000  \+")  # starts on a whole line
        old = z.read("logs/Nioh3PlayerLog.txt.old").decode()
        self.assertLessEqual(len(old.encode()), rep.PLAYER_LOG_TAIL[0] // 2 + 400)
        rows = {l.split("\t")[0]: l.split("\t") for l in z.read("logs.tsv").decode().splitlines()[1:]}
        r = rows["logs/Nioh3PlayerLog.txt"]
        self.assertEqual(int(r[3]) + int(r[4]), int(r[1]))
        self.assertGreater(int(r[4]), 0)
        self.assertIn("logs/Nioh3PlayerLog.txt", idx["trimmed"]["files"])
        self.assertEqual({f["mod"] for f in idx["files"] if "PlayerLog" in f["path"]}, {"playerlog"})
        self.assertIn("(whole)", b["preview"])  # the other logs were not cut for it
        self.assertLessEqual(len(b["zip"]), rep.MAX_ZIP)


if __name__ == "__main__":
    unittest.main()
