"""Mod Forge's own saved choices. Same file name and keys as ForgeAudio.cs ForgePrefs, next to game-folder.txt."""
from __future__ import annotations

import json
import os
import uuid

FILE = "forge-prefs.json"


def path_for(settings_file: str) -> str:
    return os.path.join(os.path.dirname(os.path.abspath(settings_file)), FILE)


def _read(settings_file: str) -> dict:
    path = path_for(settings_file)
    try:
        if os.path.islink(path):
            return {}
        with open(path, "r", encoding="utf-8-sig") as fh:
            data = json.load(fh)
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def auto_fix_loader(settings_file: str) -> bool:
    value = _read(settings_file).get("autoFixLoader")
    return value if isinstance(value, bool) else True


def set_auto_fix_loader(settings_file: str, on: bool) -> None:
    _set(settings_file, "autoFixLoader", bool(on))


def report_tip_shown(settings_file: str) -> bool:
    return _read(settings_file).get("reportTipShown") is True


def set_report_tip_shown(settings_file: str) -> None:
    _set(settings_file, "reportTipShown", True)


def _set(settings_file: str, key: str, value) -> None:
    """Keeps every other key. A choice that cannot be saved still counts until Mod Forge closes."""
    path = path_for(settings_file)
    tmp = f"{path}.{uuid.uuid4().hex}.tmp"
    data = dict(_read(settings_file))
    data[key] = value
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(tmp, "w", encoding="utf-8") as fh:
            json.dump(data, fh)
        os.replace(tmp, path)
    except OSError:
        if os.path.exists(tmp):
            os.unlink(tmp)
