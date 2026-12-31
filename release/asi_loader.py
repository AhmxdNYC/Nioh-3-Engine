#!/usr/bin/env python3
"""The dinput8.dll every release ships: one pinned official Ultimate ASI Loader build, never "the one from the last zip".

  py -I release/asi_loader.py            prints the checked file (fetched once from the official release, then kept in the cache)
  N3_ASI_LOADER=<path>                   use this local copy instead; it must have the pinned hash

To change the version: read what changed upstream, run mod/n3engine/tests/overlay (Windows and Proton) with the new DLL, then set the
three values below. The outfit overlay needs 10.0.0 or later (OutfitOverlay.LoaderMajor, mod/n3engine/src/overlay.h).
"""
import hashlib
import io
import os
import sys
import urllib.request
import zipfile
from pathlib import Path

VERSION = "10.1.4"
ZIP_URL = "https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.1.4/Ultimate-ASI-Loader-NoPDB_x64.zip"
DLL_SHA256 = "badc560e509eb3dc416b9c0aa9d17541ab297fb38d2fdfae52d9699d8c8aed1b"
LICENSE = Path(__file__).resolve().parent / "LICENSE-UltimateASILoader.txt"
MEMBERS = ("dinput8.dll", LICENSE.name)


def cache() -> Path:
    base = os.environ.get("LOCALAPPDATA") or os.environ.get("XDG_CACHE_HOME") or str(Path.home() / ".cache")
    return Path(base) / "nioh3-release-cache" / f"dinput8-{VERSION}.dll"


def checked(data: bytes, where) -> bytes:
    got = hashlib.sha256(data).hexdigest()
    if got != DLL_SHA256:
        raise SystemExit(f"REFUSED: {where} is not Ultimate ASI Loader {VERSION}: sha256 {got[:12]}, pinned {DLL_SHA256[:12]}")
    return data


def loader() -> bytes:
    named = os.environ.get("N3_ASI_LOADER")
    if named:
        return checked(Path(named).read_bytes(), named)
    kept = cache()
    if kept.is_file():
        return checked(kept.read_bytes(), kept)
    with urllib.request.urlopen(ZIP_URL, timeout=60) as r:
        with zipfile.ZipFile(io.BytesIO(r.read(32 << 20))) as z:
            data = checked(z.read("dinput8.dll"), ZIP_URL)
    kept.parent.mkdir(parents=True, exist_ok=True)
    tmp = kept.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_bytes(data)
    os.replace(tmp, kept)
    return data


def member(name: str) -> bytes:
    return loader() if name == "dinput8.dll" else LICENSE.read_bytes()


if __name__ == "__main__":
    loader()
    print(os.environ.get("N3_ASI_LOADER") or cache())
    sys.exit(0)
