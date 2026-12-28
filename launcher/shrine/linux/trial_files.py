"""A combo trial of the Combo Trials mod: a small text file one player sends to another.

It comes from strangers, so it is read exactly as strictly as the mod reads it (mod/combotrials/ct_trial_calc.h CtParse; same limits, order and
reasons). launcher/forge-core/TrialFiles.cs is the same in C#. test_shrine.py TrialFormatTests compares both with the mod's headers;
launcher/forge-core-tests/trial_cases.txt has the examples both have to agree on.
"""
import os
import re
import stat
import time
import uuid

import mod_catalog

MODULE, SHOWN = mod_catalog.TRIALS.name, mod_catalog.TRIALS.shown
FOLDER = "trials"
FORMAT, MAX_STEPS, MAX_ALSO, MAX_IDS, MAX_BYTES, MAX_LINE = 1, 64, 8, 8, 24 * 1024, 160
TITLE_SIZE, NAME_SIZE, MAX_MS, FILE_NAME_SIZE, MAX_LISTED = 48, 44, 60000, 80, 200
WEAPONS = ("Spear", "Sword", "Switchglaive", "Dual Swords", "Axe", "Odachi", "Caestus", "Hoko and Shield", "Ninja Sword", "Ninja Dual Swords", "Kusarigama", "Tonfa",
           "Hatchets", "Splitstaff", "Talons", "Ninja Hoko and Shield")
BUTTONS = ("light", "heavy", "dodge", "ki-pulse", "stance", "block", "style", "jump")
STICKS = ("forward", "back", "left", "right")
STANCES = ("low", "mid", "high", "ninja")
HEAD_KEYS = ("format", "title", "weapon")
STEP_KEYS = ("weapon", "button", "input", "with", "stick", "name", "wait", "delay", "hold", "stance", "move", "skill", "also")
STEP_MUST = ("input", "name", "wait", "delay", "move")
_RESERVED = re.compile(r"(?i)^(?:con|prn|aux|nul|com[0-9]|lpt[0-9])(?:[. ]|$)")


class TrialError(IOError):
    """What is wrong with a file. Line 0: with the whole of it."""

    def __init__(self, line, why):
        super().__init__(why)
        self.line, self.why = line, why


class Trial:
    title = weapon = None
    steps = 0

    def __init__(self):
        self.pressed = []  # for each step: its button and input as the file has them


# ---- is it one at all?

def read(path):
    """The content of a .txt file that is meant to be a trial, also of a broken one or of a newer format; one byte too much of a file that is
    too big. None: anything else. Read once: what is checked is what is written."""
    try:
        if not path or not path.lower().endswith(".txt") or not stat.S_ISREG(os.lstat(path).st_mode):
            return None
        if getattr(os.lstat(path), "st_file_attributes", 0) & 0x400:  # Windows: a link of any kind
            return None
        with open(path, "rb") as f:
            data = f.read(MAX_BYTES + 1)
    except (OSError, ValueError):
        return None
    return data if looks(data) else None


def looks(data):
    """By what is in it: the mod's own first line, or the three settings at the top, or steps with what a step has."""
    head, step = set(), set()
    now = head
    for line in _lines(data):
        if line.startswith(";") and "Combo trial for Nioh 3" in line:
            return True
        if not line or line[0] in ";#":
            continue
        if line[0] == "[":
            now = step if line == "[step]" else None
            if now is not None:
                step.add("[step]")
            continue
        key, eq, _ = line.partition("=")
        if eq and key and now is not None:
            now.add(key.strip(" \t"))
    return all(k in head for k in HEAD_KEYS) or bool(step) and ("format" in head or ("move" in step and "input" in step))


def _lines(data):
    """For looking only: a file saved as "Unicode" reads like any other here."""
    text = data.decode("latin-1").replace("\0", "").lstrip("\xef\xbb\xbf\xff\xfe")
    return [line.rstrip("\r").strip(" \t") for line in text.split("\n")]


def _format_of(data):
    """The number in "format = 2", 0: none."""
    for line in _lines(data):
        if line.startswith("["):
            break
        m = re.match(r"format[ \t]*=[ \t]*([0-9]{1,4})\Z", line)
        if m:
            return int(m.group(1))
    return 0


# ---- the whole of it

def check(data):
    """parse, with a reason a player can use."""
    fmt = _format_of(data)
    if fmt > FORMAT:
        raise IOError(f"This trial was made with a newer version of {SHOWN} (format {fmt}). Update your mods, then add it again.")
    try:
        return parse(data)
    except TrialError as bad:
        raise IOError("This combo trial has a mistake and was not added. " + (f"Line {bad.line}: {bad.why}" if bad.line else bad.why[0].upper() + bad.why[1:]) + ".") from None


def parse(data):
    if len(data) > MAX_BYTES:
        raise TrialError(0, "the file is too big for a trial")
    trial = Trial()
    text = data.decode("latin-1")
    if text.startswith("\xef\xbb\xbf"):
        text = text[3:]
    head = seen = set()
    lines = text.split("\n")
    if not lines[-1]:
        lines.pop()
    for at, line in enumerate(lines, 1):
        if line.endswith("\r"):
            line = line[:-1]
        if len(line) > MAX_LINE:
            raise TrialError(at, "the line is too long")
        if "\0" in line:
            raise TrialError(at, "not a text file")
        line = line.replace("\t", " ").strip(" ")
        if not line or line[0] in ";#":
            continue
        if not _plain(line):
            raise TrialError(at, "only plain letters, digits and signs are allowed")
        if line == "[step]":
            _step_done(trial, seen, at)
            if trial.steps >= MAX_STEPS:
                raise TrialError(at, "too many steps")
            trial.steps += 1
            trial.pressed.append({})
            seen = set()
            continue
        key, eq, value = line.partition("=")
        key, value = key.rstrip(" "), value.lstrip(" ")
        if not eq:
            raise TrialError(at, "not a line of a trial")
        if key not in (STEP_KEYS if trial.steps else HEAD_KEYS):
            raise TrialError(at, "not a setting of a trial here")
        if key in seen:
            raise TrialError(at, "said twice")
        if not value:
            raise TrialError(at, "nothing after the =")
        seen.add(key)
        wrong = _wrong(trial, key, value)
        if wrong:
            raise TrialError(at, wrong)
        if key in ("button", "input"):
            trial.pressed[-1][key] = value
    _step_done(trial, seen, len(lines))
    if len(head) != len(HEAD_KEYS):
        raise TrialError(0, "a trial needs format, title and weapon at the top")
    if not trial.steps:
        raise TrialError(0, "there is no step in it")
    if trial.pressed[0]["input"] == "none":
        raise TrialError(0, "step 1 has no button. Record it again")
    for at, press in enumerate(trial.pressed, 1):
        if _odd(press.get("button"), press["input"]):
            raise TrialError(0, f"step {at} has the wrong button. Record it again")
    return trial


def _odd(button, ids):
    """A trial nobody could pass (CtOdd in ct_trial_calc.h): called light, but it is heavy or the Ki Pulse; or the other way round."""
    if button not in ("light", "heavy") or ids == "none":
        return False
    own, other = (1, 0) if button == "heavy" else (0, 1)
    ids = [int(x) for x in ids.split(" ")]
    return own not in ids and (other in ids or 23 in ids)


def _step_done(trial, seen, line):
    if trial.steps and not all(k in seen for k in STEP_MUST):
        raise TrialError(line, "a step needs name, input, wait, delay and move")


def _plain(text):
    return all(" " <= c <= "~" for c in text)


def _wrong(trial, key, v):
    """What is wrong with a value, or None."""
    if key == "format":
        return None if _number(v, 9999) == FORMAT else "made for another version of the mod (format)"
    if key == "title":
        trial.title = v
        return "the title is too long" if len(v) >= TITLE_SIZE else None
    if key == "weapon":
        if not trial.steps:
            trial.weapon = v
        return None if v in WEAPONS else "no such weapon"
    if key == "button":
        return None if v in BUTTONS else "no such button"
    if key == "input":
        return None if v == "none" or _ids(v) else "input is no list of up to 8 numbers from 0 to 255"
    if key == "with":
        return None if _ids(v) else "with is no list of up to 8 numbers from 0 to 255"
    if key == "stick":
        return None if v in STICKS else "stick is forward, back, left or right"
    if key == "name":
        return None if len(v) < NAME_SIZE else "the move's name is too long"
    if key in ("wait", "delay", "hold"):
        return None if _number(v, MAX_MS) >= 0 else key + " is no time from 0 to 60000"
    if key == "stance":
        return None if v in STANCES else "no such stance"
    if key == "move":
        return None if _id(v) else "move is no id like 0x61CC"
    if key == "skill":
        return None if _id(v) else "skill is no id like 0x4A8E"
    for i, one in enumerate(v.split(" ")):
        if i >= MAX_ALSO:
            return "too many ids in also"
        if not _id(one):
            return "also is no list of ids"
    return None


def _number(v, most):
    return int(v) if re.match(r"[0-9]{1,6}\Z", v) and int(v) <= most else -1


def _ids(v):
    ids = [_number(x, 255) if len(x) <= 3 else -1 for x in v.split(" ")]
    return len(ids) <= MAX_IDS and -1 not in ids and len(set(ids)) == len(ids)


def _id(v):
    return bool(re.match(r"0x[0-9A-Fa-f]{1,4}\Z", v)) and 0 < int(v, 16) < 0xFFFF


# ---- its name and its place

def stem_for(trial, file):
    """The name of the file it came as, when that is one the mod takes (ct_files.h CtFileOk) with room for a number; else its title, else its weapon."""
    stem = file[:-4] if file.lower().endswith(".txt") else file
    return next((s for s in (stem, trial.title) if stem_ok(s)), trial.weapon + " trial")


def stem_ok(stem):
    return bool(stem) and len(stem) + len(" (999).txt") < FILE_NAME_SIZE and stem[0] not in " ." and _plain(stem) \
        and not any(c in '\\/:*?"<>|' for c in stem) and ".." not in stem + ".txt" and not _RESERVED.match(stem)


def add(folder, path, data, trial):
    """Writes a checked trial into the mod's folder, never over a file that is there. Returns its name there."""
    if os.path.islink(folder):
        raise IOError("The trials folder is a link. Nothing was written there.")
    if os.path.realpath(os.path.dirname(os.path.abspath(path))) == os.path.realpath(folder):
        raise IOError("It is in the trials folder already.")
    there = {n.lower() for n in os.listdir(folder)}  # the game sees no difference between a and A, on Linux too
    if sum(n.endswith(".txt") for n in there) >= MAX_LISTED:
        raise IOError(f"The trials folder already has {MAX_LISTED} files, and the game lists no more. Take some out first.")
    stem = stem_for(trial, os.path.basename(path))
    tmp = os.path.join(folder, ".shrine-" + uuid.uuid4().hex + ".tmp")
    try:
        with open(tmp, "xb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        for i in range(1, 1000):
            name = stem + (f" ({i})" if i > 1 else "") + ".txt"
            if name.lower() not in there and _place(tmp, os.path.join(folder, name)):
                return name
        raise IOError("There are too many trials with that name.")
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def _place(tmp, target):
    """False: there is a file with that name now."""
    for again in range(21):
        try:
            if os.name == "nt":
                os.rename(tmp, target)  # fails when target is there
            else:
                try:
                    os.link(tmp, target)
                except FileExistsError:
                    raise
                except OSError:  # a disk without hard links
                    if os.path.lexists(target):
                        return False
                    os.rename(tmp, target)
            return True
        except FileExistsError:
            return False
        except OSError:  # a virus scanner often holds a new file for a moment
            if again >= 20:
                raise
            time.sleep(0.025)
