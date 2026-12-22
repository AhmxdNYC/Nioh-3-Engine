"""Mod Forge's look comes from launcher/shrine/theme.json. python3 -I launcher/shrine/tests/test_theme.py

The guard covers every .cs file in launcher/shrine and Window.xaml. It does not cover Linux (shrine_web.py, shrine_tk.py), pictures, the
opacity numbers in Window.xaml, and "Transparent", which means no color. There is no list of exceptions.
"""
import importlib.util
import re
import unittest
from pathlib import Path

SHRINE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gen_theme", SHRINE / "gen_theme.py")
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)

STRING_OR_COMMENT = re.compile(r'@"(?:[^"]|"")*"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'|//[^\n]*|/\*.*?\*/', re.S)
CS_CODE = [r"\bBrushes\.(?!Transparent\b)\w+", r"\bColors\.(?!Transparent\b)\w+", r"\bFrom(?:A?Rgb|ScRgb)\s*\(", r"\bSystemColors\.\w+",
           r"\b\w*(?:[Bb]gr|[Rr]gb|[Cc]olou?r)\w*\s*=\s*(?:0x[0-9A-Fa-f]+|\d+)"]
NAMED = r"(?!Transparent\b)[A-Za-z]+"
XAML = [r"#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{3,4})\b", r"\bsc#",
        r'\b(?:Background|Foreground|BorderBrush|Fill|Stroke|Color|\w+Brush)="' + NAMED + '"',
        r'Property="(?:[\w.]*\.)?(?:Background|Foreground|BorderBrush|Fill|Stroke|Color|\w+Brush)"\s+Value="' + NAMED + '"']


def literal_colors(text: str, xaml: bool) -> list:
    if xaml:
        text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
        return [m[0] for p in XAML for m in re.finditer(p, text)]
    found = []

    def strip(m):
        s = m[0]
        if s[0] in '"@':
            if re.fullmatch(r'@?"(?:#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{3,4})|sc#.*)"', s):
                found.append(s)
            return '""'
        return " "
    code = STRING_OR_COMMENT.sub(strip, text)
    return found + [m[0] for p in CS_CODE for m in re.finditer(p, code)]


class Theme(unittest.TestCase):
    def test_generated_file_is_up_to_date(self):
        self.assertEqual(gen.main(["--check"]), 0)

    def test_every_name_the_code_uses_exists(self):
        every = gen.values(gen.load())
        names = {gen.pascal(n) for n in every} | {gen.pascal(n) + "Bgr" for n in every} | {"Fill"}
        for p in gen.windows_files():
            text = p.read_text(encoding="utf-8")
            used = set(re.findall(r"@(\w+)@", text)) - set(every) if p.suffix == ".xaml" else set(re.findall(r"\bTheme\.(\w+)", text)) - names
            self.assertFalse(used, p.name)
        self.assertNotIn("@", re.sub(r"@\w+@", "", (SHRINE / "Window.xaml").read_text(encoding="utf-8")))

    def test_theme_is_in_the_windows_build(self):
        self.assertIn(" Theme.cs ", (SHRINE / "build.ps1").read_text(encoding="utf-8"))

    def test_no_literal_colors(self):
        for p in gen.windows_files():
            self.assertEqual(literal_colors(p.read_text(encoding="utf-8"), p.suffix == ".xaml"), [], p.name + ": use a name from theme.json")

    def test_the_guard_sees_colors(self):
        for bad in ('x = Brush("#F4F5F8");', 'Brush("#80f4f5f8")', "Brushes.White", "Colors.Gold", "Color.FromRgb(1, 2, 3)", "int textBgr = 0x00F8F5F4;"):
            self.assertTrue(literal_colors(bad, False), bad)
        for good in ('Check(x, "#287 y");', "// was #F4F5F8", "Brush(Theme.Text)", "Brushes.Transparent", 'c == "#32770"'):
            self.assertEqual(literal_colors(good, False), [], good)
        for bad in ('Color="#fff"', 'Background="Gold"', '<Setter Property="Foreground" Value="White"/>'):
            self.assertTrue(literal_colors(bad, True), bad)
        for good in ('Background="@panel@"', 'Background="Transparent"', 'Background="{StaticResource X}"'):
            self.assertEqual(literal_colors(good, True), [], good)


if __name__ == "__main__":
    unittest.main()
