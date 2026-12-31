#!/usr/bin/env python3
"""Theme.cs from theme.json: the one place for Mod Forge's colors, font sizes, corner radii and spacing.

python3 launcher/shrine/gen_theme.py              write Theme.cs
python3 launcher/shrine/gen_theme.py --check      fail when Theme.cs is not up to date
python3 launcher/shrine/gen_theme.py --prove REF  every color the Windows files use, name put back to value, is the one at git REF
python3 launcher/shrine/gen_theme.py --report REF colors that are nearly the same, with where REF uses them (Markdown)

Windows code says Theme.Name; Window.xaml says @name@ and App.cs fills it in (Theme.Fill).
"""
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
COLOR = re.compile(r"#(?:[0-9A-F]{6}|[0-9A-F]{8})")
IN_XAML = re.compile(r"#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6})\b")


def load() -> dict:
    return json.loads((HERE / "theme.json").read_text(encoding="utf-8"))


def values(theme: dict) -> dict:
    """{name: value} of everything, checked."""
    out = {}
    for group in list(theme["colors"].values()) + [theme["fontSizes"], theme["radii"], theme["spacing"]]:
        for name, value in group.items():
            if not re.fullmatch(r"[a-z][A-Za-z0-9]*", name) or name in out:
                raise SystemExit("theme.json: bad or repeated name " + name)
            out[name] = value
    for group in theme["colors"].values():
        for name, value in group.items():
            if not isinstance(value, str) or not COLOR.fullmatch(value):
                raise SystemExit(f"theme.json: {name} must be #RRGGBB or #AARRGGBB, capital letters")
    return out


def pascal(name: str) -> str:
    return name[0].upper() + name[1:]


def bgr(color: str) -> str:
    return "0x00" + color[5:7] + color[3:5] + color[1:3]


def theme_cs(theme: dict) -> str:
    every = values(theme)
    out = ["// Written by gen_theme.py from theme.json. Do not edit: change theme.json and run python3 launcher/shrine/gen_theme.py",
           "using System;", "using System.Collections.Generic;", "using System.Text.RegularExpressions;", "",
           "namespace Shrine {", "    internal static class Theme {"]
    for title, group in theme["colors"].items():
        out.append("        // " + title)
        out += [f'        public const string {pascal(n)} = "{v}";' for n, v in group.items()]
    out.append("        // The same colors as Windows wants them for the title bar: 0x00BBGGRR")
    out += [f"        public const int {pascal(n)}Bgr = {bgr(v)};" for g in theme["colors"].values() for n, v in g.items() if len(v) == 7]
    for title, key in (("Font sizes", "fontSizes"), ("Corner radii", "radii")):
        out.append("        // " + title)
        out += [f"        public const double {pascal(n)} = {v};" for n, v in theme[key].items()]
    out += ["", "        static readonly Dictionary<string, string> Values = new Dictionary<string, string> {"]
    out += [f'            {{ "{n}", "{v}" }},' for n, v in every.items()]
    out += ["        };", "",
            "        // Window.xaml writes @name@ where a value of the theme goes.",
            "        public static string Fill(string text) {",
            '            return Regex.Replace(text, "@([A-Za-z0-9]+)@", delegate(Match m) {',
            "                string value;",
            "                if (!Values.TryGetValue(m.Groups[1].Value, out value))",
            '                    throw new InvalidOperationException("theme.json has no value named " + m.Groups[1].Value + ".");',
            "                return value;", "            });", "        }", "    }", "}"]
    return "\n".join(out) + "\n"


def resolve(text: str, theme: dict, xaml: bool) -> str:
    """A Windows source file with every theme name turned back into the value it stands for."""
    every = values(theme)
    if xaml:
        return re.sub(r"@([A-Za-z0-9]+)@", lambda m: str(every[m[1]]), text)
    lit = {}
    for n, v in every.items():
        color = isinstance(v, str) and v.startswith("#")
        lit[pascal(n)] = f'"{v}"' if color else str(v)
        if color and len(v) == 7:
            lit[pascal(n) + "Bgr"] = f"{bgr(v)}; // {v}"
    text = re.sub(r'Theme\.(\w+)\.Replace\("#", "#FF"\)', lambda m: lit[m[1]].replace("#", "#FF"), text)
    text = re.sub(r"\bTheme\.(\w+Bgr);", lambda m: lit[m[1]], text)
    return re.sub(r"\bTheme\.(?!Fill\b)(\w+)", lambda m: lit[m[1]], text)


def windows_files() -> list:
    return [p for p in sorted(HERE.glob("*.cs")) if p.name != "Theme.cs"] + [HERE / "Window.xaml"]


def used_colors(text: str, xaml: bool) -> list:
    """Every color in the order it is written: quoted hex, 0x00BBGGRR of the title bar, the named brushes."""
    if xaml:
        return re.findall(IN_XAML.pattern + r'|"Transparent"', text)
    found = re.findall(r'(?<!\\)"(#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}))"|\w*Bgr = (0x\w+)|(Brushes\.\w+)', text)
    return ["#FFFFFF" if b == "Brushes.White" else a or i or b for a, i, b in found]


def at_ref(ref: str, path: Path) -> str:
    return subprocess.run(["git", "-C", str(HERE), "show", f"{ref}:./{path.name}"], capture_output=True, check=True).stdout.decode("utf-8")


def prove(ref: str) -> int:
    theme, total, bad = load(), 0, 0
    for p in windows_files():
        old, now = at_ref(ref, p), p.read_bytes().decode("utf-8")
        new = resolve(now, theme, p.suffix == ".xaml")
        a, b = used_colors(old, p.suffix == ".xaml"), used_colors(new, p.suffix == ".xaml")
        if not a and not b and old == new:
            continue
        names = len(re.findall(r"\bTheme\.\w+|@\w+@", now))
        same = "whole file identical" if old == new else "%d other line(s) differ" % len(set(new.split("\n")) - set(old.split("\n")))
        print(f"{'OK ' if a == b else 'BAD'} {p.name}: {len(a)} colors before, {len(b)} now; {names} names used; {same}")
        total += len(a)
        bad += a != b
    print(f"{'FAIL' if bad else 'PASS'}: {total} color uses compared with {ref}, in order")
    return 1 if bad else 0


def lab(color: str) -> tuple:
    c = [int(color[-6:][i:i + 2], 16) / 255 for i in (0, 2, 4)]
    r, g, b = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    xyz = [(0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, 0.2126 * r + 0.7152 * g + 0.0722 * b,
           (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883]
    x, y, z = [v ** (1 / 3) if v > 0.008856 else 7.787 * v + 16 / 116 for v in xyz]
    return 116 * y - 16, 500 * (x - y), 200 * (y - z)


def report(ref: str) -> None:
    theme = load()
    where = {}
    for p in windows_files():
        for no, line in enumerate(at_ref(ref, p).split("\n"), 1):
            for c in used_colors(line, p.suffix == ".xaml"):
                where.setdefault("#" + c[8:10] + c[6:8] + c[4:6] if c.startswith("0x") else c, []).append(f"{p.name}:{no}")
    for title, group in theme["colors"].items():
        print(f"\n## {title}\n\n| Name | Value | Uses | Nearly the same as | Places (first 4) |\n|---|---|---|---|---|")
        for n, v in group.items():
            near = sorted((round(sum((a - b) ** 2 for a, b in zip(lab(v), lab(w))) ** 0.5, 1), m) for m, w in group.items()
                          if m != n and len(w) == len(v))
            uses = where.get(v, [])
            print(f"| {n} | {v} | {len(uses)} | {', '.join(f'{m} ({d})' for d, m in near if d <= 5) or '-'} | {', '.join(uses[:4])} |")


def main(argv: list) -> int:
    if argv[:1] == ["--prove"] and len(argv) == 2:
        return prove(argv[1])
    if argv[:1] == ["--report"] and len(argv) == 2:
        report(argv[1])
        return 0
    if argv not in ([], ["--check"]):
        print(__doc__)
        return 2
    want, target = theme_cs(load()).encode("utf-8"), HERE / "Theme.cs"
    if argv:
        ok = target.is_file() and target.read_bytes().replace(b"\r\n", b"\n") == want
        print("Theme.cs is up to date" if ok else "Theme.cs is old: run python3 launcher/shrine/gen_theme.py")
        return 0 if ok else 1
    target.write_bytes(want)
    print("wrote " + str(target))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
