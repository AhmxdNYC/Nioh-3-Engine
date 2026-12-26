using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Text.Json;
using System.Text.RegularExpressions;
using Avalonia.Media;
using Xunit;

namespace Forge.App.Tests;

/// <summary>What the screens may not contain. There is no list of exceptions: a color goes into theme.json, logic goes into the core.</summary>
public class GuardTests {
    static readonly string App = Path.GetFullPath(Path.Combine(Here(), "..", "app"));
    static string Here([CallerFilePath] string file = "") => Path.GetDirectoryName(file)!;

    static readonly string Names = string.Join("|", typeof(Colors).GetProperties(BindingFlags.Public | BindingFlags.Static).Select(p => p.Name));
    static readonly Regex Color = new(
        @"#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{3,4})\b"
        + @"|\b(?:Colors|Brushes)\s*\.|\bColor\s*\.\s*(?:From|Parse|TryParse)|\bnew\s+(?:Color|HslColor|HsvColor|SolidColorBrush|ImmutableSolidColorBrush)\b|\b(?:rgb|rgba|hsl|hsla|hsv|hsva)\("
        + "|=\\s*\"\\s*(?:" + Names + ")\\s*\"|>\\s*(?:" + Names + ")\\s*<", RegexOptions.IgnoreCase);
    static readonly Regex Logic = new(
        @"\b(?:System\s*\.\s*(?:IO|Net|Diagnostics|Runtime\s*\.\s*InteropServices|Reflection)|Microsoft\s*\.\s*Win32)\b"
        + @"|\b(?:File|Directory|Path|FileInfo|DirectoryInfo|Process|ProcessStartInfo|Registry|HttpClient|Socket|Environment)\s*\.\s*[A-Z]"
        + @"|\b(?:DllImport|LibraryImport|StreamReader|StreamWriter|FileStream|HttpClient|ProcessStartInfo)\b|\.ini\b");

    static IEnumerable<(string Name, string Text)> Sources() {
        var files = new[] { "*.cs", "*.axaml" }.SelectMany(kind => Directory.EnumerateFiles(App, kind, SearchOption.AllDirectories))
            .Select(f => (Full: f, Name: Path.GetRelativePath(App, f).Replace('\\', '/')))
            .Where(f => !f.Name.StartsWith("bin/") && !f.Name.StartsWith("obj/")).ToList();
        Assert.True(files.Count > 15, "the guard found the app's files");
        return files.Select(f => (f.Name, File.ReadAllText(f.Full)));
    }

    static List<string> Hits(Regex rule, IEnumerable<(string Name, string Text)> sources) =>
        [.. sources.SelectMany(s => s.Text.Split('\n').SelectMany((line, i) => rule.Matches(line).Select(m => s.Name + ":" + (i + 1) + " " + m.Value)))];

    [Fact]
    public void No_color_is_written_outside_the_theme_loader() =>
        Assert.Empty(Hits(Color, Sources().Where(s => s.Name != "Theme/ThemeLoader.cs")));

    [Fact]
    public void The_theme_loader_has_no_color_of_its_own() =>
        Assert.DoesNotContain("#", Sources().Single(s => s.Name == "Theme/ThemeLoader.cs").Text);

    [Fact]
    public void The_app_holds_no_logic() => Assert.Empty(Hits(Logic, Sources()));

    [Fact]
    public void Font_sizes_and_corners_come_from_the_theme() =>
        Assert.Empty(Hits(new Regex("(?:FontSize|CornerRadius|RadiusX|RadiusY)=\"[0-9]|Property=\"(?:FontSize|CornerRadius)\" Value=\"[0-9]"), Sources()));

    [Fact]
    public void Only_the_start_of_the_app_knows_the_demo() =>
        Assert.Equal(["Program.cs"], Sources().Where(s => s.Text.Contains("Forge.Demo")).Select(s => s.Name));

    [Fact]
    public void Every_name_a_screen_asks_for_exists() {
        using var theme = JsonDocument.Parse(File.ReadAllText(Path.Combine(App, "../../shrine/theme.json")));
        var root = theme.RootElement;
        var known = root.GetProperty("colors").EnumerateObject().SelectMany(f => f.Value.EnumerateObject()).SelectMany(e => new[] { e.Name, e.Name + "Color" })
            .Concat(root.GetProperty("fontSizes").EnumerateObject().Select(e => e.Name))
            .Concat(root.GetProperty("radii").EnumerateObject().SelectMany(e => new[] { e.Name, e.Name + "Value" }))
            .Concat(root.GetProperty("spacing").EnumerateObject().Select(e => e.Name))
            .Concat(Sources().SelectMany(s => Regex.Matches(s.Text, "x:Key=\"(\\w+)\"").Select(m => m.Groups[1].Value))).ToHashSet();
        Assert.Empty(Sources().SelectMany(s => Regex.Matches(s.Text, @"(?:Static|Dynamic)Resource (\w+)\}").Select(m => m.Groups[1].Value).Where(n => !known.Contains(n)).Select(n => s.Name + ": " + n)));
    }

    [Theory]
    [InlineData("Background=\"#123456\"")]
    [InlineData("Fill=\"Red\"")]
    [InlineData("Background=\"Transparent\"")]
    [InlineData("var b = Brushes.White;")]
    [InlineData("Color.Parse(x)")]
    public void The_color_guard_sees(string line) => Assert.Matches(Color, line);

    [Theory]
    [InlineData("using System.IO;")]
    [InlineData("System.Diagnostics.Process.Start(x)")]
    [InlineData("using System.Net.Http;")]
    [InlineData("File.ReadAllText(x)")]
    [InlineData("\"settings.ini\"")]
    public void The_logic_guard_sees(string line) => Assert.Matches(Logic, line);
}
