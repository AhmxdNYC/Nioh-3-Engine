r"""gen_build_calls.py - every mod's build.bat asks the link check first (mod/shared/link_check.bat, tools/build_link_check.py).

    py -I tools\gen_build_calls.py            exit 1 and the names when a build.bat does not
    py -I tools\gen_build_calls.py --write    puts the line in (tools/gen_mods.py --write runs this, so a new mod gets it there)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def modules(root):
    """as tools/fastrel/fastrel.py modules()"""
    return sorted([*(root / "mod").glob("*/build.bat"), *(root / "mod" / "tools").glob("*/build.bat")])


def line(root, bat):
    up = "..\\" * (len(bat.parent.relative_to(root / "mod").parts))
    return f'call "%~dp0{up}shared\\link_check.bat" "%~dp0." || exit /b 1'


def first(text):
    """the first command: nothing can run, jump or leave before it"""
    for i, ln in enumerate(text.splitlines()):
        s = ln.strip().lower()
        if s and s != "@echo off" and not re.match(r"(rem\b|::)", s):
            return i, ln.strip()
    return len(text.splitlines()), ""


def main(argv, root=ROOT):
    if set(argv) - {"--write"}:
        print(__doc__)
        return 2
    bad = 0
    for b in modules(root):
        raw = b.read_bytes()
        text, want = raw.decode("utf-8", "surrogateescape"), line(root, b)
        at, has = first(text)
        if has == want:
            continue
        name = b.relative_to(root).as_posix()
        if argv:
            lines = [ln for ln in text.splitlines(keepends=True) if ln.strip() != want]
            at = first("".join(lines))[0]
            if lines and not lines[-1].endswith("\n"):
                lines[-1] += "\n"
            lines.insert(at, want + ("\r\n" if "\r\n" in text else "\n"))
            b.write_bytes("".join(lines).encode("utf-8", "surrogateescape"))
            print(f"{name}: now asks the link check first")
        else:
            bad += 1
            print(f"FAIL {name}: does not ask the link check first, so an undeclared link would build. Its first command must be\n    {want}\n"
                  "  py -I tools/gen_mods.py --write puts it there")
    if not argv and not bad:
        print(f"build calls: {len(modules(root))} build.bat files ask the link check first")
    return int(bool(bad))


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
