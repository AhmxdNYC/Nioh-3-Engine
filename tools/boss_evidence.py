"""boss_evidence.py - did the game's OWN boss come, by the lines of Nioh3Training.log? Used by tools/rematch_catalog.py (apply_confirmed).

A fight that starts, a boss bar and landed hits prove nothing: Training puts a replacement in when the game does not create the boss,
and that one fights and bleeds just the same (R1CBC, 2026-11-22: recorded as working while the player stood outside the script's box).
"""
import re

ENTER = re.compile(r"ENTER (\S+): (.*)")
REPLACED = re.compile(r"no native boss after waiting|fallback accepted|route=fallback|LATE NATIVE")
OWN = re.compile(r"native (?:boss|wave member|script prerequisite) placement (\d+) live")
NEEDS_LOG_FROM = "2026-11-22"  # older entries are written reports of the test, before the replacement could pass unseen


def boss_came(lines, row, placement=None):
    """"native" = the mission's own boss (or its wave), "replacement" = Training's, "unknown" = the lines do not say."""
    came = "unknown"
    for line in lines:
        m = ENTER.search(line)
        if not m or m[1] != row:
            continue
        if REPLACED.search(m[2]):
            return "replacement"
        own = OWN.search(m[2])
        if own and (placement is None or "native boss" not in own[0] or own[1] == str(placement)):
            came = "native"
    return came


def proves(entry):
    """An entry of tools/boss_confirmed.json counts: from NEEDS_LOG_FROM on only with the log lines ("log") that show the game's own boss."""
    if entry["date"] < NEEDS_LOG_FROM:
        return True
    return boss_came(entry.get("log", []), entry["id"], entry["path"].get("placement_id")) == "native"
