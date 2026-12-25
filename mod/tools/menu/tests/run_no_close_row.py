"""No page of the in-game menu has a "Mod menu" or "Close" row: Back leaves a page, the menu's own key or button closes the menu.
Reads the sources of every mod, no game.   py -I mod/tools/menu/tests/run_no_close_row.py"""
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[3]
ROW = re.compile(r'"[^"]*\b(?:Mod menu|Close)   |"Close menu"')  # the text of such a row: its name, then what A does
CODE = re.compile(r"\b(?:kItClose|kModMenuRow|kCloseTopRow|PK_SEL_HOSTMENU|PK_SEL_CLOSE|UiTakeHostMenu|TopRowsLast)\b")


def faults(files):
    return [f"mod/{name}:{i}: {line.strip()[:120]}" for name, text in files.items() for i, line in enumerate(text.splitlines(), 1)
            if ROW.search(line.split("//")[0]) or CODE.search(line)]


def main():
    files = {}
    for p in MOD.rglob("*"):
        rel = p.relative_to(MOD)
        if p.suffix in (".c", ".cpp", ".h", ".inc") and not {"tests", "build", "third_party"} & set(rel.parts):
            files[rel.as_posix()] = p.read_text(encoding="utf-8", errors="replace")
    bad = faults(files)
    for sample in ('snprintf(r, n, "%s Mod menu   A: open", c);', 'Row("  Close   A: close the mod menu");', '{kClose, "Close menu"},', "case kItClose:"):
        if len(faults({"x.h": sample})) != 1:
            bad.append("the check does not find: " + sample)
    for line in bad:
        print("FAIL", line)
    print(f"run_no_close_row: {'FAILED' if bad else 'PASS'} ({len(files)} files)")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
