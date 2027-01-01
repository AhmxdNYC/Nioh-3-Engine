using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace Forge.Demo;

/// <summary>
/// A game folder that is not one: made-up mods in a temporary folder, so the real core has something to read. One mod of every kind of
/// line the Mods page can draw. Dispose removes it all, with the settings beside it.
/// </summary>
public sealed class MadeUpGame : IDisposable {
    /// <summary>The time stamps in the made-up programs: the game's own, and one from before it.</summary>
    public const uint GameBuilt = 0x6B223E95, LongBefore = 0x60000000;

    /// <summary>One model file of a chest armor in the core's table: with it an outfit replaces something the core can name.</summary>
    const uint KnownArmor = 0x5548953F;

    readonly string home;
    readonly SortedSet<uint> replaced = [];

    /// <param name="tidy">The mods are in Nioh3Engine\, not beside the game.</param>
    /// <param name="under">Where to make it; null: the temporary folder of the system.</param>
    /// <param name="name">What it is called there; null: a name no other has.</param>
    public MadeUpGame(bool tidy = false, string? under = null, string? name = null) {
        home = Directory.CreateDirectory(Path.Combine(under ?? Path.GetTempPath(), name ?? "modforge-demo-" + Guid.NewGuid().ToString("N"))).FullName;
        Folder = Path.Combine(home, "steamapps", "common", "Nioh3");  // as in Steam: the core looks for the saves beside "common"
        Tidy = tidy;
        Fill();
        Saves();
    }

    public bool Tidy { get; }
    public string Folder { get; }
    /// <summary>The file that remembers the game folder. Mod Forge's other small files go beside it.</summary>
    public string Settings => Path.Combine(home, "state", "game-folder.txt");
    /// <summary>The home folder of the player who is not one.</summary>
    public string Home => Directory.CreateDirectory(Path.Combine(home, "player")).FullName;
    /// <summary>The folder with everything made up in it.</summary>
    public string Everything => home;
    /// <summary>The game's save folder, the slots of the save manager in the game, and the backups of Mod Forge.</summary>
    public string SaveRoot => Path.Combine(Player, "KoeiTecmo", "NIOH3", "Savedata");
    public string SaveLibrary => Path.Combine(Player, "Nioh3SaveManager", "library");
    public string Snapshots => Path.Combine(home, "player", ".local", "share", "nioh3-shrine", "snapshots");
    string Player => Path.Combine(home, "steamapps", "compatdata", "3681010", "pfx", "drive_c", "users", "steamuser", "AppData", "Local");
    /// <summary>For files that are not in the game yet.</summary>
    public string Outside => Directory.CreateDirectory(Path.Combine(home, "downloads")).FullName;

    /// <summary>A file of the mods, wherever this layout has it.</summary>
    public string At(string name) => Path.Combine(Tidy ? Path.Combine(Folder, "Nioh3Engine") : Folder, name);

    /// <summary>The first error the core wrote into its activity log; null: none.</summary>
    public string? FirstError() {
        string log = At("shrine-activity.log");
        return !File.Exists(log) ? null : File.ReadLines(log).FirstOrDefault(l => l.Contains("ERROR]"));
    }

    public void Dispose() {
        try { Directory.Delete(home, true); } catch (IOException) { } catch (UnauthorizedAccessException) { }
    }

    /// <summary>A mod outside the game folder, to be installed.</summary>
    public string Download(string name, uint built = GameBuilt) {
        string path = Path.Combine(Outside, name);
        File.WriteAllBytes(path, Program(built, 90_000));
        return path;
    }

    /// <summary>What the loader of the mods writes when the game has started: one mod did not load.</summary>
    public void Started() => File.AppendAllLines(At("Nioh3Engine.log"), [
        "[00:00:01] Loader: Nioh3Engine loader, Core API 3", "[00:00:01] Loader: BossReplay loaded + init", "[00:00:01] Loader: FreeCamera loaded + init",
        "[00:00:02] Loader: WeatherPicker load failed, error 126", "[00:00:02] Loader: CrashNotes off (Nioh3Engine.ini)", "[00:00:02] Loader: done: 2 of 3 modules loaded"
    ]);

    /// <summary>The game was never started: no saves, and no slots of the save manager.</summary>
    public void ForgetSaves() => Directory.Delete(Path.Combine(home, "steamapps", "compatdata"), true);

    void Saves() {
        const string Account = "10000000000000001";
        foreach (var (slot, file, kb) in new[] { ("SAVEDATA00", "SAVEDATA.BIN", 840), ("SAVEDATA00", "BACKUP.BIN", 840), ("SAVEDATA01", "SAVEDATA.BIN", 610), ("SYSTEMSAVEDATA00", "SAVEDATA.BIN", 24), ("RECENT_BACKUP_03", "SAVEDATA.BIN", 838) })
            Put(Path.Combine(SaveRoot, Account, slot, file), Save("live " + slot, kb));
        Text(Path.Combine(SaveLibrary, "sandbox.json"), "{\"format\": \"NIOH3_COPY_SANDBOX_V1\"}");
        foreach (string folder in new[] { "current", "transactions" }) Directory.CreateDirectory(Path.Combine(SaveLibrary, folder));
        Text(Path.Combine(SaveLibrary, "active.txt"), "Main story");
        foreach (var (name, kb) in new[] { ("Main story", 840), ("Ninja build", 700) }) {
            string file = "Savedata/" + Account + "/SAVEDATA00/SAVEDATA.BIN";
            byte[] data = Save(name, kb);
            Put(Path.Combine(SaveLibrary, "slots", name, "data", file.Replace('/', Path.DirectorySeparatorChar)), data);
            Text(Path.Combine(SaveLibrary, "slots", name, "manifest.json"), "{\"tree\":{\"files\":{\"" + file + "\":{\"size\":" + data.Length + ",\"sha256\":\"" + Convert.ToHexStringLower(SHA256.HashData(data)) + "\"}}}}");
        }
    }

    static byte[] Save(string what, int kb) {
        var data = new byte[kb * 1024];
        Encoding.UTF8.GetBytes("made up: " + what).CopyTo(data, 0);
        return data;
    }

    void Fill() {
        Put(Path.Combine(Folder, "Nioh3.exe"), Program(GameBuilt, 4096));
        Put(Path.Combine(Folder, "Nioh3Engine.asi"), Program(GameBuilt, 2048));
        Text(At("Nioh3Engine.ini"), "[Mods]", "[Paths]");
        Text(At(Path.Combine("Common", "Core.dll")), "core");
        Text(At("shrine-mod-version.txt"), DemoUpdate.Installed);

        const string Smooth = "Smooth Frames Pack", Extras = "Extras Pack";
        Module("FramePacingDemo", "Frame Pacing", Smooth, null, "Even time between frames, up to 120 FPS.", true, 412, rows: [
            new("toggle", "Even frames", "EvenFrames", "1") { Help = "Every frame stays on the screen for the same time." },
            new("slider", "Highest frame rate", "MaxFps", "60", "120") { Help = "Lower it when the PC gets loud.", More = ["Min=30", "Max=240", "Step=5"] },
            new("list", "Waiting style", "Waiting", "1") { Help = "How the time until the next frame is spent.", More = ["Items=Save power,Balanced,Shortest wait"] },
            new("slider", "Sharpness", "Sharp", "0.50", "0.75") { Section = "Picture", More = ["Min=0", "Max=1", "Step=0.05"] },
            new("toggle", "Frame generation", "FrameGen", "0") { Section = "Picture", Help = "Makes up a frame between two real ones." },
            new("slider", "Frames to add", "AddFrames", "1") { Section = "Picture", More = ["Min=1", "Max=4"] },
            new("toggle", "Write a log", "Log", "0") { Section = "Log" }
        ], more: "IniPollMs=500");
        Module("FasterLoading", "Faster Loading", Smooth);
        Module("ShaderWarmup", "Shader Warmup", Smooth);
        Module("MemoryGuard", "Memory Guard", Smooth);
        Module("CrashNotes", "Crash Notes", Smooth, on: false);

        Module("BossReplay", "Boss Replay", Extras, "QoL & Visuals", "Fight a boss again from the shrine, with its own rules and a result card.", true, 1300, 10, ["F6", "F7"], null,
            "Combo=ComboRank|a final rank on the result card", "Combo=SlowMotion|a slow last hit");
        Module("WeatherPicker", "Weather Picker", Extras, "QoL & Visuals", on: false);
        Module("DamageNumbers", "Damage Numbers", Extras, "HUD & Meters", kb: 230, settings: 5, keys: ["F8"]);
        Module("ComboRank", "Combo Rank", Extras, "HUD & Meters", rows: [.. from weapon in new[] { "Sword", "Spear", "Axe", "Bow" } from i in Enumerable.Range(1, 8)
            select new Row("slider", weapon + " hits for rank " + i, weapon + "Rank" + i, (i * 10).ToString()) { Section = weapon, More = ["Min=1", "Max=99"] }]);
        Module("FrameMeterDemo", "Frame Meter", Extras, "HUD & Meters", on: false);
        Module("PracticeDummy", "Practice Dummy", Extras, "Combat & Gameplay");
        Module("FreeCamera", "Free Camera", Extras, "Combat & Gameplay", settings: 3, keys: ["F8"]);
        Module("SlowMotion", "Slow Motion", Extras, "Combat & Gameplay", on: false, more: "Requires=PracticeDummy");

        Outfit("crimson-kimono", "Crimson Kimono", true, 24_100, [KnownArmor, 102, 103, 104, 105],
            "{\"name\":\"Sash\",\"directory\":\"sash\",\"optional\":true,\"options\":[\"Gold\",\"Black\"],\"choice\":\"Gold\"}",
            "{\"name\":\"Sleeves\",\"directory\":\"sleeves\",\"options\":[\"Long\",\"Short\"],\"choice\":\"Long\"}");
        Outfit("snow-monk-robe", "Snow Monk Robe", true, 18_000, [102, 103, 104, 105, 201]);
        Outfit("night-heron-armor", "Night Heron Armor", false, 31_500, [301, 302],
            "{\"name\":\"Helmet\",\"directory\":\"helmet\",\"optional\":true,\"options\":[\"Horned\",\"Plain\"],\"choice\":\"Plain\"}");

        GameFiles();
        // What shows the outfits in the game: a loader that is new enough, and the Outfits mod.
        Put(Path.Combine(Folder, "dinput8.dll"), [.. "MZ IsUltimateASILoader "u8, 0xBD, 0x04, 0xEF, 0xFE, 0, 0, 1, 0, 1, 0, 10, 0, .. new byte[8]]);
        Put(At(Path.Combine("Mods", "Outfits", "Nioh3Outfits.dll")), Program(GameBuilt, 80_000));

        // Its settings and keys are the ones the core knows: hundreds of them, the largest page has 122.
        string fix = At(Path.Combine("Performance", "EngineFix"));
        Put(Path.Combine(fix, "Nioh3EngineFix.dll"), Program(GameBuilt, 300_000));
        Text(Path.Combine(fix, "Nioh3EngineFix.ini"), "[Patches]", "E1 = 0", "ESM1 = 1");
        Tool();
        Text(Path.Combine(fix, "manifest.ini"), "[Mod]", "Name=EngineFix", "Dll=Nioh3EngineFix.dll", "Ini=Nioh3EngineFix.ini", "IniIn=mod");
        string training = At(Path.Combine("Mods", "Training"));
        Put(Path.Combine(training, "Nioh3Training.dll"), Program(GameBuilt, 120_000));
        Text(Path.Combine(training, "Nioh3Training.ini"), "[Practice]", "PlayerInfiniteKi=0", "BossHotkeys=1", "[Summon]", "SummonDistance=300", "[Debug]", "Hotkeys=1", "BugKey=122");

        // A mod without a manifest: the core finds out by itself what is in its settings file. The last chart is damaged.
        Text(Path.Combine(Folder, "QuickTravel.ini"), "[Map]", "MarkerColor=84DFB0", "MapScale=1.5", "ShowRivers=true", "MapKey=M");
        Put(Path.Combine(Folder, "QuickTravel", "samurai_routes.png"), MadeUpChart.Draw(960, 420, 1));
        Put(Path.Combine(Folder, "QuickTravel", "ninja_routes.png"), MadeUpChart.Draw(960, 420, 2));
        Text(Path.Combine(Folder, "QuickTravel", "old_routes.png"), "not a picture");
        Text(Path.Combine(Folder, "ReShade.ini"), "[INPUT]", "KeyOverlay=36,0,0,0", "KeyEffects=0,0,0,0", "KeyScreenshot=44,0,0,0");
        Put(Path.Combine(Folder, "ReShade64.dll"), Program(GameBuilt, 50_000));

        Put(Path.Combine(Folder, "PhotoFilters.addon64"), Program(GameBuilt, 2_200_000));
        Put(Path.Combine(Folder, "OldCameraTweak.asi"), Program(LongBefore, 96_000));
        Put(Path.Combine(Folder, "QuickTravel.asi"), Program(GameBuilt, 40_000));
        Put(Path.Combine(Folder, "QuickTravel.asi.shrine-off"), Program(GameBuilt, 40_000));
        Put(Path.Combine(Folder, "LootFilter.asi.shrine-off"), Program(GameBuilt, 60_000));
    }

    /// <summary>The in-game menu, and a made-up tool that has no switch of its own, only those for the things in it: it is a group on the Mods
    /// page. Another tool has none and is not shown.</summary>
    void Tool() {
        string menu = At(Path.Combine("Mods", "Tools", "Menu")), overlay = At(Path.Combine("Mods", "Tools", "Overlay")), quiet = At(Path.Combine("Mods", "Tools", "Quiet"));
        Put(Path.Combine(menu, "Nioh3Menu.dll"), Program(GameBuilt, 700_000));
        Text(Path.Combine(menu, "Nioh3Menu.ini"), "[Menu]", "Key = F10", "[Overlay]", "FpsCounter = 1");
        Text(Path.Combine(menu, "manifest.ini"), "[Mod]", "Name=Menu", "Dll=Nioh3Menu.dll", "Tool=1", "DisplayName=Mod Menu", "Ini=Nioh3Menu.ini");
        Put(Path.Combine(overlay, "Overlay.dll"), Program(GameBuilt, 90_000));
        Text(Path.Combine(overlay, "Overlay.ini"), "[Show]", "ControllerDisplay = 0", "InputDisplay = 1", "HideOverlaysInGameMenus = 1", "HideGameHud = 0");
        var manifest = new List<string> { "[Mod]", "Name=Overlay", "Dll=Overlay.dll", "Tool=1", "DisplayName=Menu & Overlay", "Ini=Overlay.ini" };
        foreach (var (key, name, part, about) in new[] {
            ("HideOverlaysInGameMenus", "Hide Overlays in Menus", "QoL & Visuals", "The counters and meters are gone while a menu of the game is open."),
            ("HideGameHud", "Clean Screen", "QoL & Visuals", "Hides the game's own display, for pictures."),
            ("ControllerDisplay", "Controller Overlay", "HUD & Meters", "Shows a controller with the buttons that are pressed."),
            ("InputDisplay", "Input History", "HUD & Meters", "A list of the last buttons and how long they were held.")
        }) manifest.AddRange(["[Feature]", "Id=" + key, "DisplayName=" + name, "Description=" + about, "Category=" + part, "Section=Show", "Key=" + key, "Default=0", "Live=1"]);
        Text(Path.Combine(overlay, "manifest.ini"), [.. manifest]);
        Put(Path.Combine(quiet, "Quiet.dll"), Program(GameBuilt, 20_000));
        Text(Path.Combine(quiet, "manifest.ini"), "[Mod]", "Name=Quiet", "Dll=Quiet.dll", "Tool=1", "DisplayName=Quiet Helper");
    }

    /// <summary>One setting in the manifest of a mod. Now: the value it starts with, when that is not the default.</summary>
    sealed record Row(string Type, string Label, string Key, string Default, string? Now = null) {
        public string Section { get; init; } = "Pacing";
        public string Help { get; init; } = "";
        public string[] More { get; init; } = [];
    }

    /// <summary>Our boss and training mods with the manifests we ship: Boss Practice and Combo Trials are one card on the Mods page. Not in the made-up game from the start.</summary>
    public void BossesAndTraining(Func<string, string> repoFile) {
        foreach (var (key, source) in new[] { ("BossRush", "bossrush"), ("Training", "Nioh3Training"), ("ComboTrials", "combotrials") }) {
            string dir = At(Path.Combine("Mods", key));
            Put(Path.Combine(dir, "Nioh3" + key + ".dll"), Program(GameBuilt, 64 * 1024));
            Text(Path.Combine(dir, "manifest.ini"), File.ReadAllLines(repoFile("mod/" + source + "/manifest.ini")));
        }
    }

    void Module(string key, string name, string pack, string? part = null, string about = "", bool on = true, int kb = 64, int settings = 0, string[]? keys = null, Row[]? rows = null, params string[] more) {
        string dir = At(Path.Combine("Mods", key));
        Put(Path.Combine(dir, key + ".dll"), Program(GameBuilt, kb * 1024));
        var manifest = new List<string> { "[Mod]", "Name=" + key, "Dll=" + key + ".dll", "Ini=" + key + ".ini", "IniIn=mod", "DisplayName=" + name, "Description=" + about, "Pack=" + pack, "DefaultOn=" + (on ? 1 : 0) };
        if (part != null) manifest.Add("SubPack=" + part);
        manifest.AddRange(more);
        var ini = new List<string>();
        foreach (var section in (rows ?? []).GroupBy(row => row.Section)) {
            ini.Add("[" + section.Key + "]");
            foreach (var row in section) {
                manifest.AddRange(["[Row]", "Type=" + row.Type, "Label=" + row.Label, "Section=" + row.Section, "Key=" + row.Key, "Default=" + row.Default, "Help=" + row.Help, .. row.More]);
                ini.Add(row.Key + "=" + (row.Now ?? row.Default));
            }
        }
        ini.Add("[Main]");
        for (int i = 1; i <= settings; i++) {
            manifest.AddRange(["[Row]", "Type=toggle", "Label=" + name + " option " + i, "Section=Main", "Key=Option" + i, "Default=0"]);
            ini.Add("Option" + i + "=0");
        }
        foreach (var (k, i) in (keys ?? []).Select((k, i) => (k, i))) {
            manifest.AddRange(["[Row]", "Type=key", "Label=" + name + (i == 0 ? " on or off" : " again"), "Section=Main", "Key=Hotkey" + i, "Default=" + k]);
            ini.Add("Hotkey" + i + "=" + k);
        }
        Text(Path.Combine(dir, "manifest.ini"), [.. manifest]);
        Text(Path.Combine(dir, key + ".ini"), [.. ini]);
    }

    void Outfit(string slug, string name, bool on, int kb, uint[] files, params string[] options) {
        string dir = At(Path.Combine("shrine-skins", slug));
        Text(Path.Combine(dir, "skin.json"), "{\"displayName\":\"" + name + "\",\"description\":\"\",\"kind\":\"loose\",\"enabled\":" + (on ? "true" : "false") + ",\"bytes\":" + kb * 1024L
            + ",\"assetHashes\":[" + string.Join(",", files) + "],\"features\":[" + string.Join(",", options) + "]}");
        foreach (uint file in files) Text(Path.Combine(dir, "files", "0x" + file.ToString("x8") + ".g1m"), "made up");
        replaced.UnionWith(files);
    }

    // The game's list of its own files, with only those the outfits replace: without it the core cannot switch an outfit.
    void GameFiles() {
        using var list = new MemoryStream();
        using var to = new BinaryWriter(list);
        to.Write("_DRK0000"u8);
        foreach (uint head in new uint[] { 32, 14, (uint)replaced.Count, 0xADD53B4B }) to.Write(head);
        to.Write("data/\0\0\0"u8);
        const int Extra = 16, Place = 13;
        foreach (uint file in replaced) {
            to.Write("IDRK0000"u8);
            foreach (ulong size in new ulong[] { 48 + Extra + Place, Place, 128 }) to.Write(size);
            foreach (uint part in new uint[] { 20, file, 0x563BDEF1, 0x00020000 }) to.Write(part);
            to.Write(new byte[Extra]);
            to.Write([1, 4, 16, 0, 0, 0, 96, 0, 0, 0, 0, 0, 0, 0, 0, 0]);  // where it is, and three bytes to the next multiple of four
        }
        Put(Path.Combine(Folder, "package", "root.rdb"), list.ToArray());
        Put(Path.Combine(Folder, "package", "root.rdx"), [0, 0, 255, 255, 0x44, 0x33, 0x22, 0x11]);
    }

    static void Text(string path, params string[] lines) => Put(path, Encoding.UTF8.GetBytes(string.Join("\r\n", lines) + "\r\n"));

    static void Put(string path, byte[] data) {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllBytes(path, data);
    }

    // Only the head of a Windows program: enough to read when it was built. It cannot run.
    static byte[] Program(uint built, int size) {
        var data = new byte[size];
        (data[0], data[1], data[0x3C]) = ((byte)'M', (byte)'Z', 0x40);
        (data[0x40], data[0x41]) = ((byte)'P', (byte)'E');
        BitConverter.GetBytes(built).CopyTo(data, 0x48);
        return data;
    }
}
