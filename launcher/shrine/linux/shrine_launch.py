"""Launch with, for the Linux Mod Forge: how the Launch Nioh 3 button starts the game.

- "steam"  (default): steam://rungameid/3681010, the same as before.
- "custom": a command the player gives (Faugus, Lutris, Heroic, a script, flatpak run ...). It is kept and run
  as an argv list with no shell in between, from an optional working folder.

Steam-style words in a custom command (the rule, applied when the command runs, so commands saved by 2.0.15
work unchanged):
- "%command%" (any case) is Steam launch-option syntax. It is dropped and the player is told so. Words after it
  are kept as plain arguments, as Steam passes them to the game.
- Every other word before "%command%" (or anywhere, when there is none) that looks like NAME=value, with NAME
  matching [A-Za-z_][A-Za-z0-9_]*, is set as an environment variable for the launched program on top of Mod
  Forge's own environment, and is removed from the arguments. This covers "VAR=x launcher ...",
  "launcher ... VAR=x %command%" and a NAME=value typed into the Program box. Options such as --opt=x or
  URLs such as heroic://launch?x=y never match. The first word left over is the program.
- WINEDLLOVERRIDES always gets dinput8=n,b so the mod loader loads through Wine/Proton launchers (Faugus, Lutris,
  Heroic and Bottles pass their environment on to wine). A value the player set (in the command, else the
  environment Mod Forge runs in) is kept and dinput8=n,b is added to it, unless it already names dinput8, in
  which case it is left exactly as the player wrote it.

Starting Nioh3.exe directly is not offered here: on Linux it only runs inside Proton, which Steam (or the
player's own launcher) sets up, so a custom command covers that case.

Nothing in this module runs on its own; launch() is only called from the Launch button and --launch-game.
"""
from __future__ import annotations

import json
import os
import re
import shlex
import shutil
import subprocess
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional, Tuple

import shrine_lib as lib

METHODS = ("steam", "custom")
LABELS = {"steam": "Steam (default)", "custom": "Custom command"}
MAX_FIELD = 2048
MAX_ARGS = 64
NOTE = "Mods load from the game folder however you start the game, so Mod Forge doesn't need to be open."
STEAM_TOKEN = "%command%"
STEAM_TOKEN_NOTE = "%command% is only for Steam launch options; removed."
DLL_VAR = "WINEDLLOVERRIDES"
DLL_OVERRIDE = "dinput8=n,b"
_ENV_WORD = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)=(.*)$", re.S)
_SELF_NAMES = {"shrine.sh", "shrine_tk.py", "shrine_web.py", "nioh3modforge", "nioh3-mod-forge"}


@dataclass
class LaunchConfig:
    method: str = "steam"
    argv: List[str] = field(default_factory=list)
    cwd: str = ""
    args: List[str] = field(default_factory=list)  # arguments without a program: the first of argv is always the program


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
    args = data.get("args")
    if not cfg.argv and isinstance(args, list) and all(isinstance(a, str) for a in args):
        cfg.args = [_clip(a) for a in args[:MAX_ARGS]]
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
        data = {"method": cfg.method, "argv": list(cfg.argv), "cwd": cfg.cwd}
        if cfg.args and not cfg.argv:
            data["args"] = list(cfg.args)
        json.dump(data, f)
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


@dataclass
class Command:
    """A custom command split per the module rule: what runs, the NAME=value words, and notes for the player."""
    argv: List[str]
    env: Dict[str, str]
    notes: List[str]


def split_env(words: List[str]) -> Command:
    """Pull NAME=value words and %command% out of the saved words (program first). See the module docstring."""
    argv: List[str] = []
    env: Dict[str, str] = {}
    notes: List[str] = []
    after_steam = False
    for w in words:
        if w.strip().lower() == STEAM_TOKEN:
            after_steam = True
            if STEAM_TOKEN_NOTE not in notes:
                notes.append(STEAM_TOKEN_NOTE)
            continue
        m = None if after_steam else _ENV_WORD.match(w)
        if m:
            env[m.group(1)] = m.group(2)
            continue
        argv.append(w)
    return Command(argv, env, notes)


def merge_dll_override(value: Optional[str]) -> str:
    """value with dinput8=n,b added; a value that already names dinput8 (any mode) is returned unchanged."""
    value = value or ""
    for entry in value.split(";"):
        names = entry.split("=", 1)[0]
        for name in names.split(","):
            n = name.strip().lower()
            if n.endswith(".dll"):
                n = n[:-4]
            if n == "dinput8":
                return value
    value = value.strip().rstrip(";")
    return value + ";" + DLL_OVERRIDE if value else DLL_OVERRIDE


def env_changes(cfg: LaunchConfig, base: Optional[Dict[str, str]] = None) -> Dict[str, str]:
    """The variables a custom command sets on top of base (Mod Forge's environment): the player's NAME=value
    words plus WINEDLLOVERRIDES with dinput8=n,b merged in. Empty for Steam."""
    if cfg.method != "custom":
        return {}
    base = os.environ if base is None else base
    changes = dict(split_env(cfg.argv).env)
    have = changes.get(DLL_VAR, base.get(DLL_VAR))
    merged = merge_dll_override(have)
    if DLL_VAR in changes or merged != have:
        changes[DLL_VAR] = merged
    return changes


def validate(cfg: LaunchConfig) -> Optional[str]:
    """None when Launch can go ahead, else a message for the player."""
    if cfg.method == "steam":
        return None
    if len(cfg.argv) > MAX_ARGS:
        return "Too many arguments."
    for a in cfg.argv:
        if len(a) > MAX_FIELD or "\x00" in a or "\n" in a or "\r" in a:
            return "The command can't contain line breaks or control characters."
    words = split_env(cfg.argv).argv
    if not words or not words[0].strip():
        return "Pick the program to launch with first (Launch with > Custom command)."
    prog = words[0]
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
    """(argv, cwd) that Launch would run, with NAME=value words and %command% taken out (env_changes() has the
    variables). Raises ShrineError with the reason when it can't."""
    err = validate(cfg)
    if err:
        raise lib.ShrineError(err)
    argv = split_env(cfg.argv).argv
    if _is_path(argv[0]):
        argv[0] = os.path.expanduser(argv[0])
    cwd = os.path.expanduser(cfg.cwd) if cfg.cwd else None
    if cwd is None and _is_path(argv[0]):
        cwd = os.path.dirname(argv[0])
    return argv, cwd


class GameRunningError(lib.ShrineError):
    """Nioh 3 (these PIDs) is running; the UI offers End Nioh 3 for exactly these PIDs (#292)."""

    def __init__(self, pids: List[int]):
        self.pids = list(pids)
        where = ""
        if self.pids:
            where = " (" + ("PID " if len(self.pids) == 1 else "PIDs ") + ", ".join(str(p) for p in self.pids) + ")"
        super().__init__("Nioh 3 is already running" + where + ".")


def launch(cfg: LaunchConfig, steam_launch: Callable[[], None], *,
           is_running: Optional[Callable[[], bool]] = None,
           popen: Optional[Callable] = None,
           game_pids: Optional[Callable[[], List[int]]] = None) -> str:
    """Start the game the chosen way. Returns the status line; raises ShrineError when nothing was started."""
    if cfg.method != "custom":
        steam_launch()
        return "Launch requested through Steam."
    argv, cwd = plan(cfg)
    # Steam focuses a running copy itself; another launcher would start a second one.
    if is_running is not None and is_running():
        pids = list(game_pids()) if game_pids is not None else []
        raise GameRunningError(pids)
    env = dict(os.environ)
    env.update(env_changes(cfg, env))
    if popen is None:
        popen = subprocess.Popen
    try:
        popen(argv, cwd=cwd, env=env, shell=False, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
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
    cmd = split_env(cfg.argv)
    env = " ".join(k + "=" + shlex.quote(v) for k, v in env_changes(cfg).items()) or "(unchanged)"
    line = "env: " + env + " / runs: " + " ".join(shlex.quote(a) for a in cmd.argv)
    return "\n".join([line] + cmd.notes)


_HINT_GENERIC = ("Any launcher that starts Nioh 3 through Wine or Proton works. Words like NAME=value are set as "
                 "environment variables, %command% isn't needed, and WINEDLLOVERRIDES gets dinput8=n,b for the mods.")
_HINTS = (
    ("faugus", "Faugus: program faugus-launcher, arguments --game <id> (the id is the game's title in lower case "
               "with dashes, for example nioh-3; it is the gameid in ~/.local/share/faugus-launcher/games.json). Faugus passes this environment on to the game. If the mods still "
               "don't load (for example the game's runner in Faugus is Steam), also add WINEDLLOVERRIDES=dinput8=n,b "
               "to Launch Arguments in the game's settings in Faugus."),
    ("lutris", "Lutris: program lutris, arguments lutris:rungame/<slug>. If Lutris is already open it may start the "
               "game with its own environment, so also add dinput8 = n,b under the game's Configure > Runner options "
               "> DLL overrides."),
    ("heroic", "Heroic: program heroic, arguments --no-gui --no-sandbox \"heroic://launch/...\". If Heroic is already "
               "open it may start the game with its own environment, so also add WINEDLLOVERRIDES=dinput8=n,b to the "
               "game's environment variables in Heroic."),
)


def hint(cfg: LaunchConfig) -> str:
    """A tip for the launcher named in the command (Faugus, Lutris, Heroic), else a generic one."""
    words = " ".join(os.path.basename(w) for w in split_env(cfg.argv).argv[:3]).lower()
    for key, text in _HINTS:
        if key in words:
            return text
    return _HINT_GENERIC


def from_fields(method: str, program: str, args: str, cwd: str) -> LaunchConfig:
    """Build a config from the UI fields (program box + arguments line + working folder)."""
    m = (method or "").strip().lower()
    cfg = LaunchConfig(method=m if m in METHODS else "steam")
    words = [_clip(a) for a in split_command(_clip(program), _clip(args))][:MAX_ARGS + 1]
    if split_command(_clip(program), ""):
        cfg.argv = words
    else:
        cfg.args = words
    cfg.cwd = _clip((cwd or "").strip())
    return cfg


def to_fields(cfg: LaunchConfig) -> dict:
    """What the UI shows: the saved values plus the current status line and the note."""
    return {
        "method": cfg.method,
        "program": cfg.argv[0] if cfg.argv else "",
        "args": " ".join(shlex.quote(a) for a in (cfg.argv[1:] or cfg.args)),
        "cwd": cfg.cwd,
        "ok": validate(cfg) is None,
        "status": describe(cfg),
        "hint": hint(cfg),
        "note": NOTE,
    }
