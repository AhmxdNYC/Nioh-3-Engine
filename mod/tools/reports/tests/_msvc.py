"""_msvc.py - where the tool is and how to start its compiler (cl on PATH, tools/msvc/setup_x64.bat or N3_MSVC_SETUP)."""
import os
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent


def msvc_prefix() -> str:
    setup = ROOT.parents[2] / "tools" / "msvc" / "setup_x64.bat"
    if not setup.exists() and os.environ.get("N3_MSVC_SETUP"):
        setup = pathlib.Path(os.environ["N3_MSVC_SETUP"])
    return ('call "%s" >nul && ' % setup) if setup.exists() else ""
