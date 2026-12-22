"""A whole install in a temp folder for the report tests: our mods, tools and performance modules, somebody else's mods, their logs,
skip notes and settings, with private text in every one of them. No game file is used."""
import os
import time
from pathlib import Path

PC = {"USERNAME": "Jane Doe", "COMPUTERNAME": "JANES-PC", "USERPROFILE": r"C:\Users\Jane Doe"}
# the scrub fixtures of reportsend_test.cpp / crashupload_test.cpp, and a mail address
PRIVATE = (r"loaded C:\Users\Jane Doe\AppData\x.txt and c:/users/Jane Doe/y", r"path D:\Users\Someone Else\x.txt",
           "from /home/deck/.steam", "user jane doe on janes-pc", "steam 76561198012345678", "mail jane.doe+x@mail.example.com", "by User on RED.")
LEAKS = ("jane", "someone else", "deck", "76561198012345678", "example.com")
SECRET = "THIRD_PARTY_TEXT"

# (folder, dll, version, tool): ours. PlayerLog and Combat are tools.
OURS = (("Performance/EngineFix", "Nioh3EngineFix", "", False), ("Performance/Streaming", "Nioh3Streaming", "2.1", False),
        ("Mods/Weather", "Nioh3Weather", "1.0", False), ("Mods/BossRush", "Nioh3BossRush", "1.5.6", False),
        ("Mods/Tools/Combat", "Nioh3Combat", "", True), ("Mods/Tools/PlayerLog", "Nioh3PlayerLog", "1.1", True))
# FancyHud is in Mods with a manifest, HudTool calls itself a tool, OtherMod is a loose .asi
THEIRS = (("Mods/FancyHud", "Nioh3FancyHud.dll", "3.2"), ("Mods/Tools/HudTool", "HudTool.dll", "7.7"), (".", "OtherMod.asi", None))

# what Core's table says is ours (fake_modules.h); Jumpscare is installed, not loaded
PC["N3_TEST_OURS"] = ";".join([f"{d}/{b}.dll".replace("/", "\\") for d, b, _, _ in OURS] + [r"Mods\Jumpscare\Nioh3Jumpscare.dll",
    # made-up mods, so that no name is known to the code: Kite's manifest names its log, Lantern writes into Core's
    r"Common\Core.dll|Nioh3Engine.log", r"Mods\Kite\Nioh3Kite.dll|Mods\Kite\kite-notes.txt", r"Mods\Tools\Lantern\Nioh3Lantern.dll|Nioh3Engine.log"])

# an account and a PC named like our own placeholders
PC_ODD = {**PC, "USERNAME": "User", "COMPUTERNAME": "red", "USERPROFILE": r"C:\Users\User"}


def private_lines(tag):
    return "".join(f"[12:00:0{i}.000] {tag} {p}\n" for i, p in enumerate(PRIVATE))


def build(game: Path, stub: Path):
    """-> the DLLs to load (paths below game)"""
    dlls = []

    def module(folder, file, manifest):
        d = game / folder
        d.mkdir(parents=True, exist_ok=True)
        (d / file).write_bytes(stub.read_bytes())
        if manifest is not None:
            (d / "manifest.ini").write_text(manifest)
        dlls.append(os.path.normpath(f"{folder}/{file}"))
        return d
    for folder, base, version, tool in OURS:
        name = base[5:]
        d = module(folder, base + ".dll", None if name == "EngineFix" else f"[Mod]\nName={name}\nDll={base}.dll\n" +
                   (f"Version={version}\n" if version else "") + ("Tool=1\n" if tool else ""))
        # the Player Log tool writes to the game folder, like in the game
        (game if name == "PlayerLog" else d).joinpath(base + ".log").write_text(private_lines("LOG_" + name))
        d.joinpath(base + ".skipped.txt").write_text(f"pid=@PID@\nskipped, pattern not found: {name} SKIP_{name} {' '.join(PRIVATE)}\n")
    for folder, file, version in THEIRS:
        base = file.rsplit(".", 1)[0]
        d = module(folder, file, None if version is None else f"[Mod]\nName={base}\nDll={file}\nVersion={version}\n" + ("Tool=1\n" if "Tools" in folder else ""))
        (d / (base + ".log")).write_text(f"[12:00:09.000] {SECRET} log\n" + private_lines(SECRET))
        (d / (base + ".ini")).write_text(f"[Mod]\nKey={SECRET}\n")
        (d / (base + ".skipped.txt")).write_text(f"pid=@PID@\nskipped, pattern not found: {SECRET} (x)\n")
    (game / "Nioh3PlayerLog.txt").write_text(private_lines("PLAYERLOG"))
    # ours, installed, not loaded: named, its old log is not read
    d = game / "Mods/Jumpscare"
    d.mkdir(parents=True)
    (d / "Nioh3Jumpscare.dll").write_bytes(stub.read_bytes())
    (d / "Nioh3Jumpscare.log").write_text("[12:00:09.000] OLD_LOG\n")
    d = module("Mods/Kite", "Nioh3Kite.dll", "[Mod]\nName=Kite\nDll=Nioh3Kite.dll\nVersion=0.1\n")
    (d / "kite-notes.txt").write_text("[12:00:01.000] KITE_NOW\n")
    (d / "Nioh3Kite.log").write_text("[12:00:01.000] KITE_WRONG_FILE\n")
    (d / "kite-notes-prev.txt").write_text(private_lines("KITE_OLD") + "[11:59:59.000] KITE_BEFORE_THE_HANG\n")
    module("Mods/Tools/Lantern", "Nioh3Lantern.dll", "[Mod]\nName=Lantern\nDll=Nioh3Lantern.dll\nVersion=0.2\nTool=1\n")
    (game / "Nioh3Engine.log").write_text("[12:00:01.000] [mod][info][core] Lantern: LANTERN_ONE\n[12:00:02.000] [mod][info][core] LanternX: NOT_LANTERN\n" +
                                          "[12:00:02.000] [mod][info][core] Core: says Lantern: NOT_LANTERN\n" * 30 + "[12:00:03.000] Lantern: LANTERN_TWO\n" +
                                          "[12:00:04.000] [mod][info][core] Core: CORE_LINE\n" * 9)
    (game / "dinput8.dll").write_bytes(b"x")
    # a report takes the logs written last: a second apart, in this order (all are written within one tick of the file clock here)
    logs = [(game if base == "Nioh3PlayerLog" else game / folder) / (base + ".log") for folder, base, _, _ in OURS] + [game / "Mods/Kite/kite-notes.txt"]
    now = time.time()
    for i, p in enumerate(logs):
        os.utime(p, (now, now - len(logs) + i))
    return dlls


def check_odd(text):
    assert "by <user> on <pc>." in text and "by User on RED." not in text
    assert "<<" not in text and ">>" not in text, "a placeholder was scrubbed again"


def check_private(text):
    low = text.lower()
    for leak in LEAKS:
        assert leak not in low, f"private text got out: {leak} in ...{low[max(0, low.find(leak) - 80):low.find(leak) + 60]}..."
    assert SECRET not in text, "text of somebody else's mod got out"
    assert "OLD_LOG" not in text
