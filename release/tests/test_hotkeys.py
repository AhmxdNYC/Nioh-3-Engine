"""No two shortcuts of our mods are the same key, and no key is one that the game or a common program uses.
The [Hotkey] blocks of all manifests, the defaults of the shipped inis and the menu's own keys.
py release/tests/test_hotkeys.py"""
import configparser
from pathlib import Path
import re
import unittest

MOD = Path(__file__).resolve().parents[2] / "mod"
VK = {"insert": 0x2D, "delete": 0x2E, "home": 0x24, "end": 0x23, "pageup": 0x21, "pagedown": 0x22, "escape": 0x1B, "tab": 9, "space": 0x20}
MODS = {"ctrl", "shift", "alt"}
# What the game does with a key as shipped, also while another key is held (guides, checked 2026-12): a shortcut alone or with a modifier may not touch it
GAME = {"W", "A", "S", "D", "E", "F", "R", "C", "T", "G", "M", "Z", "X", "1", "2", "3", "4", "TAB", "SPACE", "ESCAPE"}
# Steam's screenshot, ReShade's menu, the photo key, Game Bar / NVIDIA / AMD / Discord use Win, Alt or Ctrl+Shift combinations
OTHERS = {"F12": "Steam screenshot", "HOME": "ReShade"}
# [ini section] key of an ini that is a shortcut without a [Hotkey] block
MORE = [("tools/menu", "Nioh3Menu.ini", None, "Key"),
        ("tools/menu", "Nioh3Menu.ini", None, "OverlayKey"), ("tools/menu", "Nioh3Menu.ini", None, "KeyTripleTap")]
NEW = {("Nioh3CamKiProbe", "CamZoomKey"): "Y", ("stylemeter", "HotKey"): "L"}


def code(text):
    """(modifiers, virtual key) of "End", "Ctrl+F5", "0x2D", "45"; None = off"""
    *held, key = [p.strip().lower() for p in text.split("+")]
    assert set(held) <= MODS, text
    if key in ("", "0", "none", "off"):
        return None
    if re.fullmatch(r"f\d+", key):
        vk = 0x6F + int(key[1:])
    elif re.fullmatch(r"0x[0-9a-f]+|\d+", key) and (len(key) > 1):
        vk = int(key, 0)
    elif len(key) == 1:
        vk = ord(key.upper())
    else:
        vk = VK[key.replace(" ", "")]
    return frozenset(held), vk


def read(path):
    c = configparser.ConfigParser(strict=False, interpolation=None, comment_prefixes=(";", "#"), allow_no_value=True)
    c.optionxform = str.lower
    c.read_string("[-]\n" + path.read_text(encoding="utf-8-sig"))
    return c


def shortcuts():
    """[(name, key, chord)]: the manifest's default and, where the ini has another one, that too"""
    out = []
    for m in sorted([*MOD.glob("*/manifest.ini"), *MOD.glob("tools/*/manifest.ini")]):
        for block in re.split(r"(?m)^(?=\[)", m.read_text(encoding="utf-8-sig")):
            if not block.startswith("[Hotkey]"):
                continue
            d = {k.strip(): v.strip() for k, v in (x.split("=", 1) for x in block.splitlines() if "=" in x and x[0] not in ";#")}
            if d["Kind"] != "key":
                continue
            values = {d["Default"]}
            for ini in m.parent.glob("Nioh3*.ini"):
                c = read(ini)
                values.add(c.get(d["Section"], d["Key"].lower(), fallback=None) or d["Default"])
            for chord in {code(v) for v in values} - {None}:
                if "Shift" in d:
                    chord = (chord[0] | {"shift"}, chord[1])
                out.append((m.parent.name, d["Key"], chord))
    for folder, ini, section, key in MORE:
        c = read(MOD / folder / ini)
        got = [c.get(s, key.lower()) for s in ([section] if section else c.sections()) if c.has_option(s, key.lower())]
        assert got, (ini, key)
        out += [(folder, key, code(v)) for v in got if code(v)]
    return out


def clash(a, b):
    """a key without a modifier also counts while one is held (input_calc.h), so it meets every combination with that key"""
    return a[1] == b[1] and (a[0] == b[0] or not a[0] or not b[0])


class Hotkeys(unittest.TestCase):
    def test_the_rule(self):
        self.assertTrue(clash(code("End"), code("Ctrl+End")))
        self.assertTrue(clash(code("0x23"), code("35")))
        self.assertFalse(clash(code("Shift+1"), code("Ctrl+1")))
        self.assertEqual(code("49"), code("1"))
        self.assertIsNone(code("0"))

    def test_no_two_are_the_same(self):
        s = shortcuts()
        self.assertGreater(len(s), 20)
        self.assertTrue(set(NEW) <= {(m, k) for m, k, _ in s})
        bad = [(a, b) for i, a in enumerate(s) for b in s[i + 1:] if a[:2] != b[:2] and clash(a[2], b[2])]
        self.assertEqual(bad, [])

    def test_the_heading(self):
        """The Hotkeys page puts a mod's shortcuts under its Tab; without one the player would read the internal name ("CamKi")"""
        bad = []
        for m in sorted([*MOD.glob("*/manifest.ini"), *MOD.glob("tools/*/manifest.ini")]):
            text = m.read_text(encoding="utf-8-sig")
            head = dict(x.split("=", 1) for x in text.split("[Mod]", 1)[1].split("\n[", 1)[0].splitlines() if "=" in x and x[0] not in ";#")
            if "[Hotkey]" in text and head.get("DisplayName", head["Name"]) != head["Name"] and not head.get("Tab", "").strip():
                bad.append(head["Name"])
            self.assertLessEqual(len(head.get("Tab", "")), 24, m)  # n3manifest.h cuts it there
        self.assertEqual(bad, [])

    def test_the_switches(self):
        """Shift+Y and Shift+L: always with Shift, and no key of the game or of a common program"""
        taken = {code(k)[1] for k in [*GAME, *OTHERS]}
        for mod, key, (held, vk) in shortcuts():
            if (mod, key) in NEW:
                self.assertEqual((held, vk), ({"shift"}, ord(NEW[mod, key])), (mod, key))
                self.assertNotIn(vk, taken, (mod, key))


if __name__ == "__main__":
    unittest.main()
