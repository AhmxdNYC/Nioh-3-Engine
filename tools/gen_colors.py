"""The one list of colours (k_color in mod/common/color_calc.h) for everything that cannot include it: Mod Forge on Windows and on Linux, and the
choices of the menu's own colour rows in mod/settings/catalog.json. Run it after adding a colour, then build:
  py -I tools/gen_colors.py [--check]"""
import importlib.util, json, re, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CS, PY, CATALOG = ROOT / "launcher/forge-core/Colors.cs", ROOT / "launcher/shrine/linux/color_list.py", ROOT / "mod/settings/catalog.json"
read = lambda p: p.read_bytes().decode("utf-8")
spec = importlib.util.spec_from_file_location("color_list", PY)
sys.dont_write_bytecode = True
shared = importlib.util.module_from_spec(spec); spec.loader.exec_module(shared)

calc, manifest, padviz = read(ROOT / "mod/common/color_calc.h"), read(ROOT / "mod/shared/n3manifest.h"), read(ROOT / "mod/overlay/padviz.h")
colors = [(n, kind, shared.rgb(int(h), int(s), int(v))) for n, h, s, v, kind in re.findall(r'^\s*\{"([^"]+)", (\d+), (\d+), (\d+), (COLOR_\w+)\},', calc, re.M)]
first = re.search(r"COLOR_HUE = (\d+), COLOR_SAT = (\d+), COLOR_BRI = (\d+)", calc).groups()
# Mod Forge shows them only while "My own colour" is picked, so moving one picks nothing
sliders = [(text.replace(" Moving it picks My own colour.", ""), first[i], hi, step) for i, (_, text, hi, step) in enumerate(re.findall(r'\{"(Hue|Saturation|Brightness)", "([^"]+)", (\d+), (\d+)\}', manifest))]
press = re.findall(r'\{"(\w+)", 0x([0-9A-F]{6})\}', padviz)  # the controller display keeps its own shades of these names
assert len(sliders) == 3 and len(press) == 9 and [k for _, k, _ in colors].count("COLOR_OWN") == 1 and shared.OWN in [n for n, _, _ in colors], "one of the three headers looks different now"
shown = lambda kind, rgb, own: rgb if kind == "COLOR_FIXED" else own
q = json.dumps
lines = {
    PY: ["COLORS = ["] + [f"    ({q(n)}, {shown(k, q(c), 'None')})," for n, k, c in colors]
        + ["]", "PRESS = {" + ", ".join(f'"{n}": "#{c}"' for n, c in press) + "}  # the controller display's own shades",
           "SLIDERS = [  # help, at first, up to, step"] + ["    (" + ", ".join(map(q, s)) + ")," for s in sliders] + ["]"],
    CS: ["static readonly string[] Names = { " + ", ".join(q(n) for n, _, _ in colors) + " };",
         "static readonly int[] Shown = { " + ", ".join(shown(k, "0x" + c[1:], "None") for _, k, c in colors) + " };",
         "static readonly Dictionary<string, int> Press = new Dictionary<string, int> {  // the controller display's own shades",
         "    " + ", ".join(f'{{ "{n}", 0x{c} }}' for n, c in press), "};",
         "static readonly string[,] Sliders = {  // help, at first, up to, step"] + ["    { " + ", ".join(map(q, s)) + " }," for s in sliders] + ["};"],
}
new = {}
for path, body in lines.items():
    new[path] = re.sub(r"([ \t]*)(\S+) <colors>\n.*?[ \t]*\S+ </colors>\n",
                       lambda m: "".join(m[1] + l + "\n" for l in [m[2] + " <colors>", *body, m[2] + " </colors>"]), read(path), count=1, flags=re.S)


def choices(m):  # the controller display: its colour stands still, so no RGB
    have = m[2].split("|")
    return m[1] + "|".join(have + [n for n, kind, _ in colors if n not in have and kind != "COLOR_RGB"]) + '"' if shared.OWN in have else m[0]


new[CATALOG] = re.sub(r'("choices": ")([^"]*)"', choices, read(CATALOG))
old = [p.relative_to(ROOT).as_posix() for p, text in new.items() if read(p) != text]
if "--check" in sys.argv:
    print("colours: " + ("run tools/gen_colors.py, these are older than the list: " + ", ".join(old) if old else f"OK, {len(colors)} in the game and in Mod Forge"))
    sys.exit(bool(old))
for p in old:
    (ROOT / p).write_bytes(new[ROOT / p].encode("utf-8"))
subprocess.run([sys.executable, "-I", str(ROOT / "mod/settings/generate_catalog.py")], check=True)
print("written: " + (", ".join(old) or "nothing new"))
