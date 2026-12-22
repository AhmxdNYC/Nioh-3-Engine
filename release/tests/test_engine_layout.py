"""release/engine_layout.py against the vectors shared with the DLLs and Mod Forge. py -3 -I release/tests/test_engine_layout.py"""
import importlib.util
from pathlib import Path
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
_s = importlib.util.spec_from_file_location("engine_layout", HERE.parent / "engine_layout.py")
e = importlib.util.module_from_spec(_s)
_s.loader.exec_module(e)


def vectors():
    for line in (HERE / "engine_layout_vectors.tsv").read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            yield ["" if c == "-" else c for c in line.split("\t")]


class Vectors(unittest.TestCase):
    def test_all(self):
        seen = {}
        for v in vectors():
            seen[v[0]] = seen.get(v[0], 0) + 1
            if v[0] == "detect":
                self.assertEqual("tidy" if e.is_tidy(*(x == "1" for x in v[1:4])) else "classic", v[4], v)
            elif v[0] == "folder":
                self.assertEqual(e.decode_mods_folder(v[1]) or "", v[2], v)
            elif v[0] == "encode":
                self.assertEqual(e.encode_mods_folder(v[1]), v[2], v)
                self.assertEqual(e.decode_mods_folder(v[2]), v[1], v)
            else:
                self.assertEqual(v[0], "target", v)
                lay = e.Layout("G", "classic" if v[1] == "classic" else "tidy", "M" if v[1] == "moved" else None)
                want = v[3].replace("C:\\G", "G").replace("D:\\M", "M").replace("\\", "/")
                self.assertEqual(lay.target(v[2]).as_posix(), want, v)
        self.assertEqual(sorted(seen), ["detect", "encode", "folder", "target"])


class Folders(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.root = Path(t.name).resolve()
        self.game = self.root / "Spiele ö モ" / "Nioh3"
        self.game.mkdir(parents=True)
        (self.game / "Nioh3.exe").write_bytes(b"x")

    def test_detect_and_moved_mods(self):
        self.assertEqual(e.detect(self.game).kind, "classic")
        eng = self.game / "Nioh3Engine"
        eng.mkdir()
        self.assertEqual(e.detect(self.game).kind, "classic")  # only a backup folder in it: not an install
        mods = self.root / "Моды 100%"
        (eng / "Nioh3Engine.ini").write_text(e.engine_ini_text("[Loader]\r\nX=1\r\n", mods), encoding="ascii", newline="")
        self.assertEqual(e.detect(self.game).mods, eng / "Mods")  # not there (yet): the default folder, as the DLLs do
        mods.mkdir()
        lay = e.detect(self.game)
        self.assertEqual((lay.kind, lay.engine, lay.mods), ("tidy", eng, mods))
        self.assertEqual(e.read_ini_value(eng / "Nioh3Engine.ini", "loader", "x"), "1")
        (self.game / "Common").mkdir()
        (self.game / "Common/Core.dll").write_bytes(b"x")
        self.assertEqual(e.detect(self.game).kind, "classic")

    def test_find_game(self):
        eng = self.game / "Nioh3Engine"
        eng.mkdir()
        self.assertEqual(e.find_game(self.game), self.game)
        self.assertEqual(e.find_game(eng), self.game)
        self.assertIsNone(e.find_game(self.root))


if __name__ == "__main__":
    unittest.main()
