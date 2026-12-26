# Scans a game folder. With --apply, carries out the known Skill Mod + ReShade fix and backs up first.
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import modcoexist

HELD = "Left the files alone. The loader settings could not be rewritten safely."


def report(state, actions, notices):
    proxies = state["proxies"]
    if "dxgi.dll" in proxies and "d3d12.dll" in proxies:
        left = proxies["dxgi.dll"]["kind"]
        right = proxies["d3d12.dll"]["kind"]
        why = "dxgi.dll is %s and d3d12.dll is %s" % (
            modcoexist.KIND_NAMES.get(left, left), modcoexist.KIND_NAMES.get(right, right))
        sys.stdout.write("PAIR\tdxgi.dll\td3d12.dll\t%s\n" % why.replace("\t", " "))
    loaders = [name for name, info in proxies.items() if info["kind"] == "ual"]
    if len(loaders) >= 2:
        loaders = sorted(loaders)
        why = "Two ASI loaders: %s. Every .asi can load twice." % ", ".join(loaders)
        sys.stdout.write("PAIR\t%s\t%s\t%s\n" % (loaders[0], loaders[1], why))
    for note in notices:
        sys.stdout.write("NOTE\t%s\n" % note.replace("\t", " ").replace("\n", " "))
    for action in actions:
        why = action.get("why", "")
        src = action.get("src", "")
        dst = action.get("dst", action.get("file", ""))
        if src and dst:
            sys.stdout.write("NOTE\t%s and %s. %s\n" % (src, dst, why.replace("\t", " ")))


def done_line(entry):
    if entry["op"] == "rename":
        return "Moved %s to %s." % (entry["src"], entry["dst"])
    if entry["op"] == "ini":
        return "Set DontLoadFromDllMain=0 in %s." % entry["file"]
    if entry["op"] == "copy":
        return "Kept %s as %s." % (entry["src"], entry["dst"])
    return ""


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    do_apply = "--apply" in argv
    argv = [arg for arg in argv if arg != "--apply"]
    if len(argv) != 1:
        sys.stderr.write("usage: clash.py [--apply] FOLDER\n")
        return 2
    root = argv[0]
    state = modcoexist.scan(root)
    actions, notices = modcoexist.plan(state)
    report(state, actions, notices)
    if not do_apply:
        return 0
    if not actions:
        if state.get("ini_errors"):
            sys.stdout.write("HELD\t%s\n" % HELD)
        return 0
    home = Path(root) / "Nioh3Engine"  # the tidy layout keeps our files there (release/engine_layout.py)
    tidy = not (Path(root) / "Common" / "Core.dll").is_file() and any((home / p).is_file() for p in ("Common/Core.dll", "Nioh3Engine.ini"))
    backup = (home if tidy else Path(root)) / "shrine-coexist-backup"
    try:
        journal = modcoexist.apply(root, actions, backup)
    except RuntimeError:
        sys.stdout.write("HELD\t%s\n" % HELD)
        return 0
    for entry in journal["done"]:
        line = done_line(entry)
        if line:
            sys.stdout.write("DONE\t%s\n" % line.replace("\t", " "))
    return 0


if __name__ == "__main__":
    sys.exit(main())
