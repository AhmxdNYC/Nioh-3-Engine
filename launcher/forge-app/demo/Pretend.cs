using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using Shrine;

namespace Forge.Demo;

/// <summary>Cuts the core off from everything real, for the demo and the tests: no program is started, nothing is opened, nothing is sent
/// or fetched, and no entry in the list of programs is written.</summary>
public static class Pretend {
    /// <summary>What the core wanted to open: files, folders, web pages and Steam.</summary>
    public static List<string> Opened { get; } = [];

    /// <summary>Where the core puts what it removes, instead of the trash or the Recycle Bin of this PC.</summary>
    public static string Trash(string home) => Path.Combine(home, ".local", "share", "Trash");

    /// <param name="home">The home folder the core gets. Its own files, the list of programs and the trash are in there.</param>
    /// <param name="launched">The game would have been started now.</param>
    public static void Begin(string home, Action launched) {
        Environment.SetEnvironmentVariable("HOME", home);  // only inside this program
        foreach (string name in new[] { "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME", "APPIMAGE" }) Environment.SetEnvironmentVariable(name, null);
        Environment.SetEnvironmentVariable("XDG_DATA_HOME", Path.Combine(home, ".local", "share"));
        string temp = Directory.CreateDirectory(Path.Combine(home, "tmp")).FullName;  // the core unpacks in there
        foreach (string name in new[] { "TMPDIR", "TMP", "TEMP" }) Environment.SetEnvironmentVariable(name, temp);
        ForgePlatform.Places = new LinuxPlaces(home, _ => null);  // on Windows too: the real folders there cannot be moved away
        Environment.SetEnvironmentVariable("N3_NO_REAL_SEND", "1");  // the core then reaches only this PC, whatever it wants to send or fetch
        ForgePlatform.TrashFolder = Trash(home);
        ForgePlatform.StartHelper = _ => true;  // what is left after an uninstall stays: the made-up game goes anyway
        ForgeAudio.HeadlessSilent = true;
        ForgePlatform.Desktop = new NoDesktop();
        GameLauncher.StartHook = _ => launched();
        LiveBridge.KillOverride = _ => { };  // a real game that runs meanwhile is neither asked to close nor ended
        ForgePlatform.TellHook = (_, _) => false;
        UpdateChecker.FetchReleasesListOverride = () => DemoUpdate.Releases;
        UpdateChecker.FetchJsonOverride = () => "";
    }

    /// <summary>For the check of a build: also no look at the running programs, and nothing is asked of the desktop's message bus, which the
    /// window toolkit would start when there is none.</summary>
    public static void Alone() {
        LiveBridge.GamePidsOverride = () => [];
        const string Bus = "DBUS_SESSION_BUS_ADDRESS", Nowhere = "unix:path=/nonexistent/bus";
        Environment.SetEnvironmentVariable(Bus, Nowhere);
        if (OperatingSystem.IsLinux()) setenv(Bus, Nowhere, 1);  // .NET keeps its own copy, and the libraries of the system do not see it
    }
    [DllImport("libc")] static extern int setenv(string name, string value, int overwrite);

    /// <summary>Before the core opens this game: only made-up saves, and outfits that were built already, as after the first start of Mod Forge.</summary>
    public static void Prepare(MadeUpGame game) {
        Saves(game);
        RdbSkins.RefreshBodyMasksIfStale(game.Folder);
        RdbSkins.TakeRefreshNote();
    }

    /// <summary>The saves are the made-up ones of this game. When the core would look anywhere else, nothing goes on.</summary>
    static void Saves(MadeUpGame game) {
        SaveSnapshotStore.GameFolder = null;
        (SaveSnapshotStore.SaveRootOverride, SaveSnapshotStore.LibraryRootOverride, SaveSnapshotStore.StoreRootOverride) = (null, null, game.Snapshots);
        Check(game, game.Folder);
        Check(game, null);
    }

    /// <summary>Throws when a save, a backup of saves or a slot is not inside this made-up game.</summary>
    public static void Check(MadeUpGame game, string? folder) {
        var before = SaveSnapshotStore.GameFolder;
        SaveSnapshotStore.GameFolder = folder;
        string?[] places = [SaveSnapshotStore.DefaultSaveRoot(), SaveSnapshotStore.InGameLibraryRoot(), SaveSnapshotStore.SnapshotRoot()];
        SaveSnapshotStore.GameFolder = before;
        if (places.OfType<string>().Any(p => !Path.GetFullPath(p).StartsWith(game.Everything + Path.DirectorySeparatorChar, StringComparison.Ordinal)))
            throw new InvalidOperationException("Stopped: the core would use saves that are not made up.");
    }

    sealed class NoDesktop : IForgeDesktop {
        public IList<ForgeCommand> Show(string path, bool isFile) => throw Refuse(path);

        // Only the plan of a launch asks for this one, and the start itself is replaced above.
        public IList<ForgeCommand> Open(string target) => target == GameLauncher.SteamUrl ? [new ForgeCommand { Start = new("steam", target) }] : throw Refuse(target);

        static IOException Refuse(string what) {
            Opened.Add(what);
            return new IOException("nothing is opened in the demo.");
        }
    }
}
