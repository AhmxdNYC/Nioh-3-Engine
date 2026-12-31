"""tools/triage view of the one area table: launcher/shrine/linux/area_rules.py (shipped inside Mod Forge Linux too).
`from area_rules import AREAS, TAG_RULES, ...` works from tools/triage; nothing is copied, so the tables cannot drift."""
import os as _os
import sys as _sys

_LINUX = _os.path.normpath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "..", "..", "launcher", "shrine", "linux"))
if _LINUX not in _sys.path:
    _sys.path.insert(0, _LINUX)
_here = _sys.modules.pop("area_rules", None)
try:
    import importlib.util as _ilu
    _spec = _ilu.spec_from_file_location("_n3_area_rules", _os.path.join(_LINUX, "area_rules.py"))
    _mod = _ilu.module_from_spec(_spec)
    _spec.loader.exec_module(_mod)
finally:
    if _here is not None:
        _sys.modules["area_rules"] = _here
globals().update({k: v for k, v in vars(_mod).items() if not k.startswith("__")})
