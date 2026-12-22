using System;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using Forge.Demo;
using Shrine;

namespace Forge.App.Tests;

/// <summary>
/// The tests use the real core, so it must not find the player's game, settings or saves. Before the first test this gives the core a
/// home folder of its own in a temporary folder, a game that never runs and a launcher that starts nothing. When any of that did not
/// take, no test runs at all.
/// </summary>
static class Isolation {
    // In the pictures the paths can be read: there they are plain ones, when no other test program has them.
    static readonly string Plain = Path.Combine(Path.GetTempPath(), "demo");
    public static readonly string Home = Directory.CreateDirectory(Pictures.Folder != null && !Path.Exists(Plain) ? Plain : Path.Combine(Path.GetTempPath(), "forge-app-tests-" + Guid.NewGuid().ToString("N"))).FullName;

    sealed class NoGame : IGameProcess {
        public int[] Pids() => [];
        public bool IsGame(int pid) => false;
        public bool HasSignal => false;
        public bool Signal(string name) => false;
        public bool Listening(string name) => false;
        public bool Uses(string root, string dll) => false;
    }

    sealed class RunningGame : IGameProcess {
        public int[] Pids() => [1];
        public bool IsGame(int pid) => true;
        public bool HasSignal => false;
        public bool Signal(string name) => false;
        public bool Listening(string name) => false;
        public bool Uses(string root, string dll) => false;
    }

    /// <summary>Does something while a made-up game runs. No window may be opened in it.</summary>
    public static void WhileTheGameRuns(Action act) {
        var none = ForgePlatform.Game;
        try {
            ForgePlatform.Game = new RunningGame();
            LiveBridge.IsGameRunning(true);
            act();
        } finally {
            ForgePlatform.Game = none;
            LiveBridge.IsGameRunning(true);
        }
    }

    [ModuleInitializer]
    internal static void Start() {
        ForgePlatform.Game = new NoGame();
        Pretend.Begin(Home, () => { });
        LiveBridge.KillOverride = _ => throw new InvalidOperationException("A test wanted to end a program.");
        Check();
        AppDomain.CurrentDomain.ProcessExit += (_, _) => { try { Directory.Delete(Home, true); } catch (IOException) { } };
    }

    /// <summary>Windows keeps this folder to itself, whatever HOME says. The core asks for it only on Linux: on Windows it asks its places
    /// (ForgePlatform.Places), and those are checked.</summary>
    static string? ProfileTheCoreUses => OperatingSystem.IsWindows() ? null : Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);

    /// <summary>Throws when the core could reach anything outside the temporary folder.</summary>
    public static void Check() {
        var places = ForgePlatform.Places;
        string?[] all = [ForgePlatform.TrashFolder ?? "/", ProfileTheCoreUses, Path.GetTempPath(), Environment.GetEnvironmentVariable("HOME"), Environment.GetEnvironmentVariable("XDG_DATA_HOME"), places.Programs, places.Desktop, places.State, places.Snapshots, places.SaveRoot(null!), places.SaveLibrary(null!), .. places.GameFolders()];
        string? outside = all.OfType<string>().FirstOrDefault(p => !IsOurs(p));
        if (outside != null) throw new InvalidOperationException("The tests do not run: the core would use a real folder.");
        if (places is WindowsPlaces) throw new InvalidOperationException("The tests do not run: the core would use the folders of this PC.");
        if (ForgePlatform.Game is not NoGame) throw new InvalidOperationException("The tests do not run: the core would look for the real game.");
        if (LiveBridge.KillOverride == null) throw new InvalidOperationException("The tests do not run: the core could end a real program.");
        if (ForgePlatform.Desktop is LinuxDesktop or WindowsDesktop) throw new InvalidOperationException("The tests do not run: the core could open something on the desktop.");
        if (!ForgeAudio.HeadlessSilent || UpdateChecker.FetchReleasesListOverride == null || UpdateChecker.FetchJsonOverride == null || ForgeNet.Allowed(new Uri(ReportSender.DefaultBase)))
            throw new InvalidOperationException("The tests do not run: the core could reach the internet.");
        if (ForgePlatform.TellHook == null) throw new InvalidOperationException("The tests do not run: the core could show a message on the desktop.");
        if (ForgePlatform.StartHelper == null) throw new InvalidOperationException("The tests do not run: the core could start the program that cleans up after an uninstall.");
        if (GameLauncher.StartHook == null) throw new InvalidOperationException("The tests do not run: the core could start the real game.");
    }

    static bool refused;

    /// <summary>No page is opened, by this test or a later one, when the core would touch saves that are not the made-up ones.</summary>
    public static void Saves(MadeUpGame game, string? folder) {
        if (refused) throw new InvalidOperationException("The tests stopped: the core would have used real saves.");
        refused = true;
        if (folder == null) Pretend.Prepare(game); else Pretend.Check(game, folder);
        if (!IsOurs(game.SaveRoot) || !IsOurs(game.SaveLibrary) || !IsOurs(game.Snapshots)) throw new InvalidOperationException("The tests stopped: the made-up saves are in a real folder.");
        refused = false;
    }

    /// <summary>A path below the temporary folder of these tests, without any way out of it.</summary>
    public static bool IsOurs(string path) => path.Length > 0 && Path.GetFullPath(path) is var full && (full == Home || full.StartsWith(Home + Path.DirectorySeparatorChar, StringComparison.Ordinal));

    public static MadeUpGame Game(bool tidy) => new(tidy, Home, Home == Plain && !Path.Exists(Path.Combine(Home, "pc")) ? "pc" : null);
}
