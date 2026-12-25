using System;
using System.Text.Json;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using Avalonia.Media.Immutable;
using Avalonia.Platform;

namespace Forge.App.Theme;

/// <summary>
/// The only place that reads launcher/shrine/theme.json. Every name in it becomes a resource with the same name:
/// a color is a brush ("accent") and a plain color ("accentColor", for gradients), a font size is a number,
/// a radius is a corner radius ("radiusCard") and a number ("radiusCardValue"), a spacing is a thickness.
/// </summary>
public static class ThemeLoader {
    static readonly Uri File = new("avares://ForgeApp/Assets/theme.json");

    public static void AddTo(IResourceDictionary resources) {
        using var stream = AssetLoader.Open(File);
        using var theme = JsonDocument.Parse(stream);
        var root = theme.RootElement;
        foreach (var family in root.GetProperty("colors").EnumerateObject())
            foreach (var entry in family.Value.EnumerateObject()) {
                var color = Color.Parse(entry.Value.GetString()!);
                resources.Add(entry.Name, new ImmutableSolidColorBrush(color));
                resources.Add(entry.Name + "Color", color);
            }
        foreach (var entry in root.GetProperty("fontSizes").EnumerateObject()) resources.Add(entry.Name, entry.Value.GetDouble());
        foreach (var entry in root.GetProperty("radii").EnumerateObject()) {
            resources.Add(entry.Name, new CornerRadius(entry.Value.GetDouble()));
            resources.Add(entry.Name + "Value", entry.Value.GetDouble());
        }
        foreach (var entry in root.GetProperty("spacing").EnumerateObject()) resources.Add(entry.Name, Thickness.Parse(entry.Value.GetString()!));
    }

    /// <summary>A colour the player picked for a mod (0xRRGGBB), not one of this app's own.</summary>
    public static IBrush Picked(int rgb) => new ImmutableSolidColorBrush(Color.FromUInt32(0xFF000000u | (uint)rgb));
}
