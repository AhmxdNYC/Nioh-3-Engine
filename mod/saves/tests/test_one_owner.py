r"""test_one_owner.py - the save code and its settings belong to the Saves mod alone.
    py -I tests/test_one_owner.py        (offline, reads the repo only)

- Engine Fix has no save code, no [SaveFiles] settings and no Save files page, and its build makes no save files: two copies working on
  one save library would lock each other out.
- The mod is not on hold: manifest.ini is there and the installer's list has its files.
- The ini has exactly the keys the code reads, with the defaults it uses.
- The title gate is the same text as Engine Fix's (its overlay prompt reads the same game memory): a fix must reach both."""
import configparser
import importlib.util
import pathlib
import re
import sys

OURS = pathlib.Path(__file__).resolve().parent.parent
MOD = OURS.parent
REPO = MOD.parent
EF = MOD / "Nioh3EngineFix"
bad = []


def text(p):
    return p.read_text(encoding="utf-8-sig", errors="strict").replace("\r\n", "\n")


def ini(p):
    c = configparser.ConfigParser(interpolation=None, strict=True)
    c.optionxform = str
    c.read_string(text(p))
    return {(s, k): v for s in c.sections() for k, v in c[s].items()}


WORDS = re.compile(r"savefiles::|savelib::|savefiles\.(?:cpp|h|obj)|save(?:lib|crypt|tree)\.|save_helpers|kSaveFilesRow|\"SaveFiles\"", re.I)
engine = [p for p in (EF / "src").rglob("*") if p.suffix in (".cpp", ".h", ".c")] + [EF / "build.bat", EF / "rvas.json"]
if len(engine) < 50:
    bad.append("only %d Engine Fix files looked at: the folder has moved" % len(engine))
bad += ["%s: Engine Fix has save code again (%s)" % (p.relative_to(REPO), m.group(0)) for p in engine for m in [WORDS.search(p.read_text(encoding="utf-8", errors="replace"))] if m]
bad += ["%s: Engine Fix has save settings again: [%s] %s" % (EF.name, s, k) for s, k in ini(EF / "Nioh3EngineFix.ini") if s == "SaveFiles"]
bad += ["%s: save code outside mod/saves" % p.relative_to(REPO) for p in (MOD / "loading").glob("save*")]
if text(OURS / "titlegate_core.h") != text(MOD / "tools" / "menu" / "titlegate_core.h").replace('"../../shared/', '"../shared/'):  # one folder deeper
    bad.append("titlegate_core.h differs from mod/tools/menu/titlegate_core.h")

if not (OURS / "manifest.ini").exists() or (OURS / "manifest.hold.ini").exists():
    sys.exit("FAIL the mod is on hold (manifest.hold.ini), but Engine Fix has no Saves page any more")
spec = importlib.util.spec_from_file_location("install_mod", REPO / "release" / "install_mod.py")
layout = importlib.util.module_from_spec(spec)
spec.loader.exec_module(layout)
for name in ("Nioh3Saves.dll", "manifest.ini", "Nioh3Saves.ini", "save_helpers/SaveSlots-after-exit.pyz", "save_helpers/SaveSlots-live-title.pyz"):
    if "Mods/Saves/" + name not in layout.FILES:
        bad.append("the installer does not know Mods/Saves/%s" % name)

m = ini(OURS / "manifest.ini")
for key, want in (("Name", "Saves"), ("Dll", "Nioh3Saves.dll"), ("Ini", "Nioh3Saves.ini"), ("LiveToggle", "1")):
    if m.get(("Mod", key)) != want:
        bad.append("manifest: %s is %r, not %r" % (key, m.get(("Mod", key)), want))
if "Requires" in {k for _, k in m}:
    bad.append("manifest: the mod works without any other mod, so no Requires")

code = text(OURS / "savefiles.cpp")
read = {k: d for k, d in re.findall(r'GetPrivateProfileIntW\(L"SaveFiles",L"(\w+)",(\d+)', code)}
read.update({k: "" for k in re.findall(r'\bValue\(L"(\w+)",L""', code)})
if len(read) < 10 or {("SaveFiles", k): v for k, v in read.items()} != ini(OURS / "Nioh3Saves.ini"):
    bad.append("Nioh3Saves.ini is not what savefiles.cpp reads: %s" % sorted(read.items()))
if "Nioh3EngineFix" in "".join(text(p) for p in OURS.glob("*.cpp")):
    bad.append("a source names an Engine Fix file")

for b in bad:
    print("FAIL", b)
print("test_one_owner: " + ("FAILED" if bad else "PASS"))
sys.exit(1 if bad else 0)
