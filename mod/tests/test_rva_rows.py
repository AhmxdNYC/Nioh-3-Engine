r"""Every row of every mod's address table (rvas.json) has code that uses it; and the check itself finds the ways a row loses its user.

    py -I mod/tests/test_rva_rows.py        # no game, no build
"""
import pathlib
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import rva_rows  # noqa: E402

FILES = {
    "mod/a/build.bat": 'rem old.cpp\nfor %%f in (one two) do zig c++ "%~dp0%%f.cpp"\nzig c++ tests\\t.cpp\n',
    "mod/a/rvas_gen.h": '#include "../shared/gamerva.h"\n{0x1006, 0},\n',
    "mod/a/one.cpp": '#include "rvas_gen.h"\n#include "part.inc"\nuse(Grva(0x1001)); // 0x1003\n/* 0x1003 */\n',
    "mod/a/part.inc": "for (uint32_t r : {0x1002u}) use(Grva(r));\n",
    "mod/a/two.cpp": '#include "../shared/gamerva.h"\nuse(Grva(0x1007));\n',
    "mod/a/old.cpp": "use(Grva(0x1004));\n",       # not compiled
    "mod/a/tests/t.cpp": "use(Grva(0x1005));\n",
    "mod/a/plain.c": '#include "../common/gamerva.h"\nuse(Grva(0x1008));\n',  # compiled below: looks up in the other table
    "mod/a/more/build.bat": "zig cc ..\\plain.c ..\\one.cpp\n",
    "mod/b/build.bat": "zig c++ b.cpp\n",
    "mod/b/b.cpp": "use(Grva(0x1009));\n",        # another mod
    "mod/shared/gamerva.h": "",
    "mod/common/gamerva.h": "",
}


def self_test():
    with tempfile.TemporaryDirectory() as d:
        root = pathlib.Path(d).resolve()
        for name, body in FILES.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_text(body)
        was, rva_rows.ROOT = rva_rows.ROOT, root
        try:
            left, mods = rva_rows.unused("a", range(0x1001, 0x100A))
        finally:
            rva_rows.ROOT = was
    want = [0x1003, 0x1004, 0x1005, 0x1006, 0x1008, 0x1009]  # comment, not compiled, test, the table itself, other table, other mod
    assert left == want, "self test: %s" % ["%X" % r for r in left]
    assert mods == ["a", "a/more"], mods


self_test()
sys.exit(rva_rows.main())
