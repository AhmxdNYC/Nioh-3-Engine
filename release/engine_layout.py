"""Where our files live in a Nioh 3 folder. One rule set, three twins: mod/common/engine_paths_calc.h (the DLLs), this file
(Setup, updater, Linux Mod Forge) and launcher/forge-core/EngineLayout.cs; all are checked against
release/tests/engine_layout_vectors.tsv. Standard library only, reads files, writes nothing.

  classic  <game>/Common/Core.dll is a file: everything lies in the game folder (installs up to 2.0.27, an unpacked zip)
  tidy     else <game>/Nioh3Engine/Common/Core.dll or <game>/Nioh3Engine/Nioh3Engine.ini is a file: the game folder holds only
           dinput8.dll + Nioh3Engine.asi (the ASI loader needs both there) and the Nioh3Engine folder
  classic  otherwise (nothing installed yet; Setup picks tidy for a new install itself)

In tidy, [Paths] ModsFolder in Nioh3Engine/Nioh3Engine.ini may name another folder for Mods.
"""
import os
from pathlib import Path
import re

FOLDER = "Nioh3Engine"
ENGINE_INI = "Nioh3Engine.ini"
MODS_MAX = 180  # characters, as engine_paths_calc.h
IN_GAME = ("dinput8.dll", "nioh3engine.asi")


def is_tidy(classic_core, tidy_core, tidy_ini):
    return not classic_core and bool(tidy_core or tidy_ini)


def decode_mods_folder(raw):
    """[Paths] ModsFolder as written -> the folder ("D:\\X\\Mods", no trailing backslash) or None when not usable."""
    text = (raw or "").strip(' \t"')
    out, i = "", 0
    while i < len(text):
        m = re.match(r"(?:%[0-9A-Fa-f]{2})+", text[i:])
        if m:
            try:
                out += bytes.fromhex(m.group().replace("%", "")).decode("utf-8")
            except UnicodeDecodeError:
                return None
            i += m.end()
        else:
            out += text[i]
            i += 1
    if any(ord(c) < 0x20 for c in out):
        return None
    out = out.replace("/", "\\")
    unc = out.startswith("\\\\")  # the \\server start keeps both; other doubled ones collapse
    out = ("\\" if unc else "") + re.sub(r"\\+", lambda _: "\\", out)
    out = out.rstrip("\\")
    if not 4 <= len(out.encode("utf-16-le")) // 2 <= MODS_MAX:
        return None
    if not (re.match(r"[A-Za-z]:\\", out) or re.match(r"\\\\[^\\]", out)):
        return None
    return None if ".." in out.split("\\") else out


def encode_mods_folder(folder):
    """A folder as the ini value: ASCII stays, everything else (and %) becomes %XX of its UTF-8 bytes."""
    return "".join(c if 0x20 <= ord(c) < 0x7F and c != "%" else "".join(f"%{b:02X}" for b in c.encode("utf-8")) for c in str(folder))


def to_windows(path):
    """An absolute folder as the game sees it: on Linux Wine's Z: drive is /."""
    text = str(path)
    return "Z:" + text.replace("/", "\\") if os.name != "nt" else text


def from_windows(text):
    """The folder of a decoded ModsFolder value on this system; None = another Wine drive we cannot look up from here."""
    if os.name == "nt":
        return Path(text)
    return Path("/" + text[3:].replace("\\", "/")) if text[:2].lower() == "z:" else None


def read_ini_value(path, section, key):
    try:
        data = Path(path).read_bytes()
    except OSError:
        return ""
    if data[:2] in (b"\xff\xfe", b"\xfe\xff"):
        text = data.decode("utf-16", "replace")
    else:
        text = data.decode("utf-8-sig", "replace")
    here = False
    for line in text.splitlines():
        t = line.strip()
        if t.startswith("["):
            here = t[1:].split("]", 1)[0].strip().lower() == section.lower()
        elif here and "=" in t and not t.startswith(";"):
            k, v = t.split("=", 1)
            if k.strip().lower() == key.lower():
                return v.strip()
    return ""


class Layout:
    """kind "classic" / "tidy"; game, engine (our own root) and mods (the Mods folder) as absolute paths."""

    def __init__(self, game, kind="classic", mods=None):
        if kind not in ("classic", "tidy"):
            raise ValueError(f"Unknown layout: {kind}")
        self.game = Path(game)
        self.kind = kind
        self.tidy = kind == "tidy"
        self.engine = self.game / FOLDER if self.tidy else self.game
        self.mods = Path(mods) if mods and self.tidy else self.engine / "Mods"
        self.missing_mods = None  # detect(): the folder ModsFolder names when it is not there (the DLLs then use engine/Mods)

    @property
    def moved_mods(self):
        return self.mods != self.engine / "Mods"

    def missing_text(self):
        return (f"The Mods folder {self.missing_mods} is not there. Connect that drive, or delete the ModsFolder line in "
                f"{self.engine / ENGINE_INI} to use {self.engine / 'Mods'} again. Nothing was changed.")

    def base(self, rel):
        """(root folder, path below it) of a package path such as "Mods/X/X.dll"."""
        rel = rel.replace("\\", "/")
        if rel.lower().startswith("mods/"):
            return self.mods, rel[5:]
        return (self.game if rel.lower() in IN_GAME else self.engine), rel

    def target(self, rel):
        root, below = self.base(rel)
        return root / below

    def __eq__(self, other):
        return isinstance(other, Layout) and (self.game, self.kind, self.mods) == (other.game, other.kind, other.mods)

    def __repr__(self):
        return f"Layout({self.kind}, engine={self.engine}, mods={self.mods})"


def detect(game):
    """The layout of the install in this game folder (classic when there is none)."""
    game = Path(game)
    if not is_tidy((game / "Common" / "Core.dll").is_file(), (game / FOLDER / "Common" / "Core.dll").is_file(),
                   (game / FOLDER / ENGINE_INI).is_file()):
        return Layout(game)
    named = decode_mods_folder(read_ini_value(game / FOLDER / ENGINE_INI, "Paths", "ModsFolder"))
    mods = from_windows(named) if named else None
    lay = Layout(game, "tidy", mods if mods is not None and mods.is_dir() else None)
    if named and not lay.moved_mods and mods != lay.mods:
        lay.missing_mods = named
    return lay


def find_game(start):
    """The game folder for a program that lies in `start`: start itself, or its parent when start is <game>/Nioh3Engine."""
    start = Path(start)
    if (start / "Nioh3.exe").is_file():
        return start
    if start.name.lower() == FOLDER.lower() and (start.parent / "Nioh3.exe").is_file():
        return start.parent
    return None


def engine_ini_text(text, mods=None):
    """Nioh3Engine.ini content (text = the shipped one or "") with our [Paths] section. mods: a Mods folder elsewhere."""
    lines = ["; Written by Setup. This file marks the Nioh3Engine folder as the mod's home; keep it here.", "[Paths]"]
    if mods is not None:
        lines += ["; The Mods folder. Letters outside plain English are written as %XX codes.",
                  "ModsFolder = " + encode_mods_folder(to_windows(mods))]
    return (text.rstrip() + "\r\n\r\n" if text.strip() else "") + "\r\n".join(lines) + "\r\n"
