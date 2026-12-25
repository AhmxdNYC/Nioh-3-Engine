"""No two shortcuts that ship share a key.

Reads what ships: every manifest's [Hotkey] blocks with their mod's ini, and the mod menu's own two keys. A shortcut behind a switch counts
although the switch is off: an ini from before that switch shows and uses it (the Hotkeys page: absent = on), and a player may turn it on.
"""
import re, sys
from pathlib import Path

MOD = Path(__file__).resolve().parents[1]
OFF = {"", "0", "none", "off", "false", "disabled", "unbound"}
VK = {0x24: "HOME", 0x23: "END", 0x21: "PAGEUP", 0x22: "PAGEDOWN", 0x2D: "INSERT", 0x2E: "DELETE", 0x13: "PAUSE", 0x91: "SCROLLLOCK"}


def key(raw, shift=False):
    """one text per key and its Ctrl / Shift / Alt; None = no key. A number is a key code, as in shared/key_names.h"""
    if raw.strip().lower() in OFF:
        return None
    parts = [p.strip().upper().replace(" ", "") for p in raw.split("+")]
    mods = {"CTRL" if p == "CONTROL" else p for p in parts if p in ("CTRL", "CONTROL", "SHIFT", "ALT")} | ({"SHIFT"} if shift else set())
    name = next(p for p in parts if p not in ("CTRL", "CONTROL", "SHIFT", "ALT"))
    if re.fullmatch(r"0X[0-9A-F]+|\d+", name):
        vk = int(name, 0) if name.startswith("0X") else int(name)
        name = f"F{vk - 0x6F}" if 0x70 <= vk <= 0x87 else chr(vk) if 0x30 <= vk <= 0x5A else VK.get(vk, f"VK{vk}")
    return "+".join(sorted(mods) + [name])


def blocks(path):
    """[(section, {key: value})] in file order; a section may come more than once (manifests)"""
    out = []
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if line.startswith("[") and "]" in line:
            out.append((line[1:line.index("]")].lower(), {}))
        elif out and line and line[0] not in ";#" and "=" in line:
            k, v = line.split("=", 1)
            out[-1][1].setdefault(k.strip().lower(), v.strip())
    return out


def ini(path):
    out = {}
    for section, values in blocks(path) if path.exists() else []:
        for k, v in values.items():
            out.setdefault((section, k), v)
    return out


def shipped():
    """[(where, key)] of every shortcut that ships"""
    menu, out = ini(MOD / "tools/menu/Nioh3Menu.ini"), []
    for k in ("Key", "OverlayKey"):
        out.append((f"Menu Menu.{k}", key(menu["menu", k.lower()])))
    for path in sorted(MOD.glob("**/manifest.ini")):
        if {"build", "bin", "tests"} & set(path.relative_to(MOD).parts):
            continue
        all_blocks = blocks(path)
        mod = next((v for s, v in all_blocks if s == "mod"), {})
        name = mod.get("name", path.parent.name)
        own = ini(path.parent / mod.get("ini", f"Nioh3{name}.ini"))
        for section, b in all_blocks:
            if section != "hotkey" or b.get("kind", "key").lower() != "key":
                continue
            shift = tuple(b.get("shift", "").lower().split(".", 1))
            on = len(shift) == 2 and own.get(shift, "1") != "0"
            where = f"{name} {b['section']}.{b['key']}"
            texts = {b.get("default", ""), own.get((b["section"].lower(), b["key"].lower()), b.get("default", ""))}
            out += [(where, k) for k in sorted({key(t, on) for t in texts} - {None})]  # the ini that ships, and an ini without the line
    return [(w, k) for w, k in out if k]


def clashes(found):
    return {frozenset({a, b}): k for i, (a, k) in enumerate(found) for b, j in found[i + 1:] if k == j and a != b}


def main():
    # the check itself: a name and a code are the same key, Shift makes another one, no key is never shared
    assert key("F9") == key("120") == key("0x78") == "F9" and key("Shift+Q") == key("81", True) != key("q") and key("None") is None
    assert clashes([("a", "F11"), ("b", "F11"), ("c", "F9")]) == {frozenset({"a", "b"}): "F11"} and not clashes([("a", "F1"), ("a", "F1")])
    found = shipped()
    names = {w for w, _ in found}
    assert {"Menu Menu.Key", "Menu Menu.OverlayKey", "Training Debug.FreezeKey"} <= names, sorted(names)
    now = clashes(found)
    bad = [f"{k}: {' and '.join(sorted(p))}" for p, k in now.items()]
    if bad:
        sys.exit("FAIL shipped shortcuts:\n  " + "\n  ".join(bad))
    print(f"PASS: {len(names)} shipped shortcuts, no two on one key")


if __name__ == "__main__":
    main()
