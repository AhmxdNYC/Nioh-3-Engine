"""First seen value of a third-party ini key, so Reset has something to go back to.
Same file and keys as ConfigFormats.cs IniDefaultsCache (shrine-defaults.json in the game folder)."""
from __future__ import annotations

import json
import os
from typing import Dict

import forge_layout
import shrine_lib as lib

FILE = "shrine-defaults.json"


def _key(ini_display: str, section: str, key: str) -> str:
    return "|".join(((ini_display or "").replace("\\", "/").lower(), (section or "").strip().lower(), (key or "").strip().lower()))


def load(root: str) -> Dict[str, str]:
    path = forge_layout.at(root, FILE)
    try:
        if lib._is_link(path):
            return {}
        with open(path, "r", encoding="utf-8-sig") as fh:
            raw = json.load(fh)
    except (OSError, ValueError):
        return {}
    return {k.lower(): str(v) for k, v in raw.items() if v is not None} if isinstance(raw, dict) else {}


def lookup(known: Dict[str, str], ini_display: str, section: str, key: str, fallback: str) -> str:
    return known.get(_key(ini_display, section, key), fallback)


def record_if_missing(root: str, ini_display: str, section: str, key: str, value: str) -> None:
    known = load(root)
    k = _key(ini_display, section, key)
    if not key or k in known:
        return
    known[k] = value or ""
    try:
        lib._write_bytes_atomic(root, forge_layout.at(root, FILE), json.dumps(known).encode("utf-8"), FILE + " is a link.")
    except (OSError, lib.ShrineError):
        pass  # Reset is a help, never a reason to refuse a change
