"""Launch with, for the Linux Mod Forge: how the Launch Nioh 3 button starts the game.

- "steam"  (default): steam://rungameid/3681010, the same as before.
- "custom": a command the player gives (Lutris, Heroic, a script, flatpak run ...). It is kept and run as an
  argv list with no shell in between, from an optional working folder.

Starting Nioh3.exe directly is not offered here: on Linux it only runs inside Proton, which Steam (or the
player's own launcher) sets up, so a custom command covers that case.

Nothing in this module runs on its own; launch() is only called from the Launch button and --launch-game.
"""
from __future__ import annotations

import json
import os
import shlex
import shutil
import subprocess
from dataclasses import dataclass, field
from typing import Callable, List, Optional, Tuple

import shrine_lib as lib

METHODS = ("steam", "custom")
LABELS = {"steam": "Steam (default)", "custom": "Custom command"}
MAX_FIELD = 2048
MAX_ARGS = 64
NOTE = "Mods load from the game folder however you start the game, so Mod Forge doesn't need to be open."
_SELF_NAMES = {"shrine.sh", "shrine_tk.py", "shrine_web.py", "nioh3modforge", "nioh3-mod-forge"}


@dataclass
class LaunchConfig:
    method: str = "steam"
    argv: List[str] = field(default_factory=list)
    cwd: str = ""


def _is_path(prog: str) -> bool:
    """A program given with a folder part is checked as a file; a bare name is looked up on PATH."""
    return "/" in prog or (os.sep != "/" and os.sep in prog) or prog.startswith("~")


def config_path(settings_file: str) -> str:
    """Saved next to game-folder.txt in Mod Forge's own config folder."""
    return os.path.join(os.path.dirname(os.path.abspath(settings_file)), "launch-with.json")


def _clip(text) -> str:
    return text[:MAX_FIELD] if isinstance(text, str) else ""


def parse(data) -> LaunchConfig:
    """Unknown or broken values fall back to Steam."""
    cfg = LaunchConfig()
    if not isinstance(data, dict):
        return cfg
    method = data.get("method")
    if isinstance(method, str) and method.strip().lower() in METHODS:
        cfg.method = method.strip().lower()
    argv = data.get("argv")
    if isinstance(argv, list) and all(isinstance(a, str) for a in argv):
        cfg.argv = [_clip(a) for a in argv[:MAX_ARGS]]
    cfg.cwd = _clip(data.get("cwd"))
    return cfg


def load(settings_file: str) -> LaunchConfig:
    path = config_path(settings_file)
    try:
        if not os.path.isfile(path) or os.path.islink(path):
            return LaunchConfig()
        with open(path, "r", encoding="utf-8") as f:
            return parse(json.load(f))
    except (OSError, ValueError):
        return LaunchConfig()


def save(settings_file: str, cfg: LaunchConfig) -> None:
    path = config_path(settings_file)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump({"method": cfg.method, "argv": list(cfg.argv), "cwd": cfg.cwd}, f)
    os.replace(tmp, path)


def split_command(program: str, args: str) -> List[str]:
    """Program + an arguments line -> argv. shlex only splits words and quotes; nothing is run through a shell."""
    program = (program or "").strip()
    if len(program) >= 2 and program[0] == program[-1] and program[0] in "\"'":
        program = program[1:-1].strip()
    try:
        rest = shlex.split(args or "")
    except ValueError as exc:
        raise lib.ShrineError("The arguments have an unmatched quote (" + str(exc) + ").")
    return ([program] if program else []) + rest


def validate(cfg: LaunchConfig) -> Optional[str]:
    """None when Launch can go ahead, else a message for the player."""
    if cfg.method == "steam":
        return None
    if not cfg.argv or not cfg.argv[0].strip():
        return "Pick the program to launch with first (Launch with > Custom command)."
    if len(cfg.argv) > MAX_ARGS:
        return "Too many arguments."
    for a in cfg.argv:
        if len(a) > MAX_FIELD or "\x00" in a or "\n" in a or "\r" in a:
            return "The command can't contain line breaks or control characters."
    prog = cfg.argv[0]
    if os.path.basename(prog).lower() in _SELF_NAMES:
        return "That is Mod Forge itself. Pick the launcher that starts Nioh 3 instead."
    if _is_path(prog):
        full = os.path.expanduser(prog)
        if not os.path.isabs(full):
            return "Use the full path of the program, for example /usr/bin/lutris."
        if os.path.isdir(full):
            return "That path is a folder. Pick the program file inside it."
        if not os.path.isfile(full):
            return "The program to launch with was not found: " + full
        if not os.access(full, os.X_OK):
            return "That file is not executable: " + full + " (run chmod +x on it, or put bash in front of it)."
    elif not shutil.which(prog):
        return "The program to launch with was not found on PATH: " + prog
    if cfg.cwd:
        wd = os.path.expanduser(cfg.cwd)
        if not os.path.isabs(wd):
            return "Use the full path for the working folder."
        if not os.path.isdir(wd):
            return "The working folder was not found: " + wd
    return None


def plan(cfg: LaunchConfig) -> Tuple[List[str], Optional[str]]:
    """(argv, cwd) that Launch would run. Raises ShrineError with the reason when it can't."""
    err = validate(cfg)
    if err:
        raise lib.ShrineError(err)
    argv = list(cfg.argv)
    if _is_path(argv[0]):
        argv[0] = os.path.expanduser(argv[0])
    cwd = os.path.expanduser(cfg.cwd) if cfg.cwd else None
    if cwd is None and _is_path(argv[0]):
        cwd = os.path.dirname(argv[0])
    return argv, cwd


def launch(cfg: LaunchConfig, steam_launch: Callable[[], None], *,
           is_running: Optional[Callable[[], bool]] = None,
           popen: Optional[Callable] = None) -> str:
    """Start the game the chosen way. Returns the status line; raises ShrineError when nothing was started."""
    if cfg.method != "custom":
        steam_launch()
        return "Launch requested through Steam."
    argv, cwd = plan(cfg)
    # Steam focuses a running copy itself; another launcher would start a second one.
    if is_running is not None and is_running():
        raise lib.ShrineError("Nioh 3 is already running.")
    if popen is None:
        popen = subprocess.Popen
    try:
        popen(argv, cwd=cwd, shell=False, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
              stderr=subprocess.DEVNULL, start_new_session=True)
    except OSError as exc:
        raise lib.ShrineError("Could not start " + os.path.basename(argv[0]) + ": " + str(exc))
    return "Launch requested with " + os.path.basename(argv[0]) + "."


def describe(cfg: LaunchConfig) -> str:
    if cfg.method != "custom":
        return "Launch Nioh 3 asks Steam to start the game (steam://rungameid/3681010)."
    err = validate(cfg)
    if err:
        return err
    return "Launch Nioh 3 runs: " + " ".join(shlex.quote(a) for a in cfg.argv)


def from_fields(method: str, program: str, args: str, cwd: str) -> LaunchConfig:
    """Build a config from the UI fields (program box + arguments line + working folder)."""
    m = (method or "").strip().lower()
    cfg = LaunchConfig(method=m if m in METHODS else "steam")
    cfg.argv = [_clip(a) for a in split_command(_clip(program), _clip(args))][:MAX_ARGS + 1]
    cfg.cwd = _clip((cwd or "").strip())
    return cfg


def to_fields(cfg: LaunchConfig) -> dict:
    """What the UI shows: the saved values plus the current status line and the note."""
    return {
        "method": cfg.method,
        "program": cfg.argv[0] if cfg.argv else "",
        "args": " ".join(shlex.quote(a) for a in cfg.argv[1:]),
        "cwd": cfg.cwd,
        "ok": validate(cfg) is None,
        "status": describe(cfg),
        "note": NOTE,
    }
