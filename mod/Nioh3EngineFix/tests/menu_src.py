"""menu_src.py - where the in-game menu's sources are, for every test and guard that compiles or reads them (menu_src.ini says it).

    menu_src.CL            the /I flags of a cl line; the harnesses then #include "menu.cpp", "menu/<part>.h", "save_diff_calc.h"
                           and "all_rows_gen.h" (below), written when CL is first asked for
    menu_src.GNU           the same for zig cc, as a list
    menu_src.DIR / "x.h"   a file beside menu.cpp
    menu_src.unit()        menu.cpp with its menu/ parts inlined (tools/unit_source.py)
    menu_src.all_text()    menu.cpp and every menu/*.h, one after the other
"""
import importlib.util
import os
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
GNU = [f"-I{d}" for d in INCLUDES]  # zig cc


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def all_rows():
    """Folder of all_rows_gen.h: every row of the pages the menu has places for (mod/settings/catalog.json), whoever owns it, as allrows::kRows.
    Tests compare what a mod shows with it (tests/menu_places.h); it is made here, so no test includes another mod's files."""
    gen = _load("generate_catalog", REPO / "mod/settings/generate_catalog.py")
    out = HERE.parent / "build" / "menutest-catalog" / "all_rows_gen.h"
    data = gen.CATALOG["Nioh3EngineFix"]
    own = {(r["section"], r["key"]) for r in gen.engine_fix_rows()}
    owners = ["EngineFix" if (r["section"], r["key"]) in own else r.get("owner", "") for r in data["settings"]]
    text = gen.render_owner("every owner", data["settings"], (REPO / "mod/settings/model.h").as_posix(), "allrows")
    extra = [
        "namespace allrows {",
        "const char* const kOwners[] = {" + ", ".join(gen.quoted(o) for o in owners) + "};",
        "const char* const kGroups[] = {" + ", ".join(gen.quoted(s) for s in data["groups"]) + "};",
        "constexpr int kGroupN = (int)(sizeof(kGroups) / sizeof(kGroups[0]));",
        "}  // namespace allrows",
        "",
    ]
    text = text + "\n".join(extra)
    if not out.is_file() or out.read_text(encoding="utf-8") != text:
        out.parent.mkdir(parents=True, exist_ok=True)
        tmp = out.with_suffix(f".{os.getpid()}")  # tests run side by side
        tmp.write_text(text, encoding="utf-8", newline="\n")
        os.replace(tmp, out)
    return out.parent


def __getattr__(name):
    if name != "CL":
        raise AttributeError(name)
    globals()["CL"] = " ".join(f'/I"{d}"' for d in (*INCLUDES, all_rows()))
    return globals()["CL"]


def unit():
    return _load("unit_source", HERE.parent / "tools" / "unit_source.py").read(DIR / "menu.cpp")


def all_text():
    return "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in [DIR / "menu.cpp", *sorted((DIR / "menu").glob("*.h"))])


if __name__ == "__main__":  # build.bat: its own cl lines have the same folder
    all_rows()
