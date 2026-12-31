"""What a changed manifest can break outside its own mod, checked without building Mod Forge. fastrel runs it for the mod that changed; the
complete run checks every mod.
  py -I release/check_one_mod.py [folder below mod/ ...]        no folder: every mod we ship

  * the release takes it: names, order, partners, packs and shipped files by the rules of release/gen_modules.py, and no generated list is out of date;
  * the loader's order, the Combo= and the Requires= lines fit together (the tests of mod/n3engine that read every manifest);
  * Mod Forge shows it: all our mods are put in a made-up game folder and read by Mod Forge's own code. Every [Row] is there once and on the
    page of its mod (one with ForCombo= on the page of Mod Combos), and a colour is a choice with its three sliders.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "release"), str(ROOT / "launcher" / "shrine" / "linux")]
import gen_modules  # noqa: E402

TESTS = ["release/gen_modules.py"], ["mod/n3engine/tests/test_mod_order.py"], ["mod/n3engine/tests/test_mod_combos.py"], ["mod/n3engine/tests/test_mod_requires.py"]


def rows_of(path):
    """[{key in lower case: value}] of the [Row] blocks"""
    rows, now = [], None
    for line in map(str.strip, path.read_text(encoding="utf-8-sig").splitlines()):
        if line.startswith("[") and "]" in line:
            now = {} if line[1:line.index("]")].strip().lower() == "row" else None
            if now is not None:
                rows.append(now)
        elif now is not None and line and line[0] not in ";#" and "=" in line:
            k, v = line.split("=", 1)
            now[k.strip().lower()] = v.strip()
    return rows


def game_folder(top, mods):
    """an install with all our mods, as before the first start of the game but with the settings files we ship"""
    (top / "Nioh3.exe").write_bytes(b"MZ")
    (top / "Nioh3Engine.asi").write_bytes(b"MZ")
    for m in mods:
        home = top / m.folder
        home.mkdir(parents=True)
        (home / m.dll).write_bytes(b"MZ")
        for name, source in m.data.items():
            if name == "manifest.ini" or name == m.keys.get("ini"):
                (home / name).write_bytes(source.read_bytes())


def shown(top, mods, folders):
    """what is wrong with how Mod Forge shows the mods of these folders"""
    import shrine_settings
    pages = shrine_settings.SettingsStore(str(top)).categories
    combos = next((c for c in pages if c.id.lower() == "manifest:modcombos"), None)
    where = {}
    for c in pages:
        for i in c.items:
            where.setdefault((os.path.basename(i.ini_path).lower(), i.section.lower(), i.key.lower()), []).append(c.name)
    bad = []
    for m in mods:
        if m.src.relative_to(ROOT / "mod").as_posix() not in folders:
            continue
        rows = rows_of(m.src / "manifest.ini")
        page = next((c for c in pages if c.id == "Manifest:" + m.name), None)
        for r in rows if not m.hidden else ():
            if r.get("type", "").lower() == "page":
                continue  # in-game menu page declaration, not a Mod Forge ini setting
            what = f"{m.name}: [Row] {r.get('label') or r.get('key') or '?'}"
            place = combos if r.get("forcombo") else page
            here = [n for n, i in enumerate(place.items if place else ()) if (i.source, i.section, i.key) == (m.name, r.get("section"), r.get("key"))]
            on = where.get(((m.keys.get("ini") or m.name + ".ini").lower(), r.get("section", "").lower(), r.get("key", "").lower()), [])
            if len(here) != 1:
                bad.append(f"{what} is on its page {len(here)} times (Type, Label, Section and Key are needed, a list needs Items)")
                continue
            if len(on) != 1:
                bad.append(f"{what} is on more than one page: {', '.join(on)}")
            if r.get("type", "").lower() == "color":
                parts = place.items[here[0]].color_parts
                if len(parts or ()) != 3 or (not r.get("forcombo") and [id(p) for p in parts] != [id(p) for p in place.items[here[0] + 1:here[0] + 4]]):
                    bad.append(f"{what} has no three sliders behind it")
    return bad


def main(argv):
    try:
        mods = gen_modules.modules()
        gen_modules.forge_text("cs"), gen_modules.forge_text("py")
    except (ValueError, KeyError, OSError) as e:
        print(f"FAIL {e}")
        return 1
    known = [m.src.relative_to(ROOT / "mod").as_posix() for m in mods]
    folders = argv or known
    bad = [f"mod/{f}: no mod that ships" for f in folders if f not in known]
    for t in TESTS:
        r = subprocess.run([sys.executable, "-I", *t], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if r.returncode:
            bad.append(f"{t[0]}: {(r.stdout + r.stderr).strip()[-1500:]}")
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        game_folder(Path(t), mods)
        bad += shown(Path(t), mods, folders)
    for b in bad:
        print("FAIL " + b)
    print(f"check_one_mod: {len(folders)} mod(s), " + (f"{len(bad)} failure(s)" if bad else "OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
