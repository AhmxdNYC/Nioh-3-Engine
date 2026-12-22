"""menu_src.py - where the in-game menu's sources are, for every test and guard that compiles or reads them (menu_src.ini says it).

    menu_src.CL            the /I flags of a cl line; the harnesses then #include "menu.cpp", "menu/<part>.h", "save_diff_calc.h"
    menu_src.GNU           the same for zig cc, as a list
    menu_src.DIR / "x.h"   a file beside menu.cpp
    menu_src.unit()        menu.cpp with its menu/ parts inlined (tools/unit_source.py)
    menu_src.all_text()    menu.cpp and every menu/*.h, one after the other
"""
import importlib.util
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
INI = HERE / "menu_src.ini"


def folders(text):
    """{name: folder from the repo root} of menu_src.ini"""
    lines = [l.strip() for l in text.splitlines()]
    out = {k.strip(): v.strip() for k, v in (l.split("=", 1) for l in lines if l and l[0] != ";")}
    out.setdefault("shared", out["menu"] + "/menu")
    return out


FOLDERS = folders(INI.read_text(encoding="utf-8"))
DIR = REPO / FOLDERS["menu"]
SHARED = REPO / FOLDERS["shared"]
INCLUDES = list(dict.fromkeys((DIR, SHARED)))
CL = " ".join(f'/I"{d}"' for d in INCLUDES)
GNU = [f"-I{d}" for d in INCLUDES]  # zig cc


def unit():
    spec = importlib.util.spec_from_file_location("unit_source", HERE.parent / "tools" / "unit_source.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m.read(DIR / "menu.cpp")


def all_text():
    return "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in [DIR / "menu.cpp", *sorted((DIR / "menu").glob("*.h"))])
