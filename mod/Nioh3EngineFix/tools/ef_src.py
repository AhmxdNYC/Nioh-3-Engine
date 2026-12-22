"""ef_src.py (TASK #186944): EngineFix's source is mod/Nioh3EngineFix/src (core: dllmain, patcher, menu, settings, generated
tables) plus the top-level feature folders mod/perf, fps120, overlay, crash_guards, loading, input.

EfSrc(mod_root) is the src/ path, but `EfSrc(root) / "name"` finds a file that moved to a feature folder, and glob/rglob
cover src/ and every feature folder, so scripts that looked files up as src/<name> keep working unchanged. The in-game menu's
folder (tests/menu_src.ini) is one of them when it is not src/ itself.
"""
import pathlib
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parents[1] / "tests"))
import menu_src  # noqa: E402

FEATURES = ("perf", "fps120", "overlay", "crash_guards", "loading", "input")


def dirs(mod_root):
    mod_root = pathlib.Path(mod_root)
    out = [mod_root / "src"] + [mod_root.parent / d for d in FEATURES]
    menu = mod_root.parents[1] / menu_src.FOLDERS["menu"]
    return out if menu in out else out + [menu]


def find(mod_root, name):
    """Path of src/<name> or <feature>/<name>; src/<name> when nothing matches (callers then fail as before)."""
    for d in dirs(mod_root):
        if (d / name).exists():
            return d / name
    return pathlib.Path(mod_root) / "src" / name


class EfSrc(pathlib.Path):
    def __new__(cls, mod_root):
        self = super().__new__(cls, pathlib.Path(mod_root) / "src")
        return self

    def __init__(self, mod_root):
        super().__init__(pathlib.Path(mod_root) / "src")
        self._mod = pathlib.Path(mod_root)

    def with_segments(self, *a):
        return pathlib.Path(*a)

    def __truediv__(self, key):
        return find(self._mod, key)

    def glob(self, pattern, **kw):
        out = []
        for d in dirs(self._mod):
            out += list(pathlib.Path(d).glob(pattern, **kw))
        return iter(sorted(set(out), key=lambda p: p.name))

    def rglob(self, pattern, **kw):
        out = []
        for d in dirs(self._mod):
            out += list(pathlib.Path(d).rglob(pattern, **kw))
        return iter(sorted(set(out), key=lambda p: p.name))
