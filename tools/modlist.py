"""The modules of the source tree, read from their folders: every tool that needs "all our mods" asks here instead of keeping a list.
A module is a folder below mod/ or mod/tools/ with a manifest.ini (manifest.hold.ini: it is built, but not shipped yet).
The lists that ship inside other files are made by release/gen_modules.py from the same folders."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "release"))
from gen_modules import mod_keys  # noqa: E402


class Mod:
    def __init__(self, folder, keys, root):
        self.path, self.keys = folder, keys
        self.folder = folder.relative_to(root / "mod").as_posix()  # "weather", "tools/bosses"
        self.name, self.dll = keys.get("name", ""), keys.get("dll", "")
        self.ini = folder / keys["ini"] if keys.get("ini") else None  # its settings file; not every mod ships one


def mods(root=ROOT):
    root = Path(root)
    out = {}
    for name in ("manifest.hold.ini", "manifest.ini"):  # the shipped manifest wins
        for pat in ("*/", "tools/*/"):
            for p in (root / "mod").glob(pat + name):
                out[p.parent] = Mod(p.parent, mod_keys(p), root)
    return [out[k] for k in sorted(out)]


def rva_tables(root=ROOT):
    """The folders below mod/ that have a pattern table of game addresses (rvas.json) of their own."""
    base = Path(root) / "mod"
    return sorted(p.parent.relative_to(base).as_posix() for g in ("*/rvas.json", "tools/*/rvas.json") for p in base.glob(g))
