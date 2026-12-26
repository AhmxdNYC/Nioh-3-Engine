using System.Collections.Generic;
using System.Linq;

namespace Forge.Demo;

/// <summary>A made-up update of the mods and of Mod Forge, as the list of releases the core reads.</summary>
public static class DemoUpdate {
    public const string Installed = "0.9.0", Latest = "1.0.0", LatestForge = "90.0.0";
    public static readonly IReadOnlyList<string> Notes = ["Smoother camera in small rooms", "Boss Replay keeps your last choice", "Outfits load faster"];

    /// <summary>The mods come without a file to download. The core shows a new Mod Forge only with one, from a trusted address: there is no such file.</summary>
    public static string Releases { get; } = "[" + Release("v" + Latest) + "," + Release("forge-v" + LatestForge, "Nioh3ModForge.exe") + "]";

    static string Release(string tag, string? file = null) => "{\"tag_name\":\"" + tag + "\",\"html_url\":\"https://releases.invalid/" + tag + "\",\"body\":\"" + string.Join("\\n", Notes.Select(n => "- " + n))
        + "\",\"assets\":[" + (file == null ? "" : "{\"name\":\"" + file + "\",\"browser_download_url\":\"https://github.com/AhmxdNYC/made-up/" + file + "\"}") + "]}";
}
