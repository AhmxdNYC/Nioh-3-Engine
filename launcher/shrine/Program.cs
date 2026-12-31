using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;

[assembly: AssemblyTitle("Nioh 3 Mod Forge")]
[assembly: AssemblyDescription("Mod manager, INI settings, keybind conflict resolver, and updater for Nioh 3")]
[assembly: AssemblyCompany("nioh3-engine mods")]
[assembly: AssemblyProduct("Nioh 3 Mod Forge")]
[assembly: AssemblyCopyright("Open Source (https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge)")]
[assembly: AssemblyVersion("1.9.34.0")]
[assembly: AssemblyFileVersion("1.9.34.0")]

namespace Shrine {
    static class Program {
        [DllImport("kernel32.dll")] static extern bool AttachConsole(int processId);
        [STAThread]
        public static void Main(string[] args) {
            Environment.Exit(RealMain(args));
        }

        // The self-test and its pictures: a Nioh3.exe that happens to run on this PC (the real one, or the stand-in of the mods' own
        // tests) is not looked at, signalled or ended. It put its "Nioh 3 running" badge into one of two pictures that must be the same.
        static void NoGame() {
            LiveBridge.GamePidsOverride = () => new int[0];
            LiveBridge.EventNameOverride = "Local\\Nioh3Selftest_NoGame_" + Guid.NewGuid().ToString("N");
        }

        static int RealMain(string[] args) {
            UpdatePrompt.Install();
            string shot = Value(args, "--shot");
            string log = Value(args, "--log");
            string root = Value(args, "--root");
            if (!string.IsNullOrEmpty(root)) root = EngineLayout.FindGame(root) ?? root;
            string settings = Value(args, "--settings");
            if (Has(args, "--selftest")) {
                ForgeAudio.HeadlessSilent = true;
                NoGame();
                AttachConsole(-1);
                var app = new Application();
                return Verify.Run(app, shot, log);
            }
            if (shot != null) {
                ForgeAudio.HeadlessSilent = true;
                NoGame();
                if (string.IsNullOrEmpty(root)) return 2;
                var app = new Application();
                var desktop = new Desktop(settings ?? Path.GetTempFileName(), root, false);
                if (Has(args, "--report-tip")) { desktop.DrawReportTip(shot); return 0; }
                string tab = Value(args, "--tab");
                if (tab != null) desktop.SwitchTab(tab);
                if (Has(args, "--expand")) desktop.SetAllGroupsOpen(true);  // pictures of the list opened, filtered, or with a mod's details
                if (Value(args, "--open") != null) desktop.OpenGroup(Value(args, "--open"));
                if (Value(args, "--filter") != null) desktop.SetModsFilter(Value(args, "--filter"));
                if (Value(args, "--details") != null) desktop.ShowModDetails(Value(args, "--details"), true);
                if (Has(args, "--categories")) desktop.ShowCategories(true);
                string search = Value(args, "--search");  // #197566: picture of the list with a search typed
                if (search != null) {
                    string box = desktop.ActiveTab == "settings" ? "SettingsSearchBox"
                        : desktop.ActiveTab == "keybinds" ? "KeybindsSearchBox" : "SearchBox";
                    desktop.Find<TextBox>(box).Text = search;
                }
                string warning = Value(args, "--warning");  // after a click on a warning: a mod file or a group key
                if (warning != null) {
                    var tags = desktop.WarningsOn(warning);
                    if (tags.Count == 0) return 3;
                    tags[Has(args, "--last") ? tags.Count - 1 : 0].RaiseEvent(new RoutedEventArgs(System.Windows.Controls.Primitives.ButtonBase.ClickEvent));
                }
                desktop.Capture(shot);
                return 0;
            }
            var start = ForgeStart.Of(args);
            settings = start.SettingsPath;
            start.Repair();  // also when the game starts Mod Forge
            int? ended = start.RunWithoutWindow(args);
            if (ended != null) return ended.Value;

            Desktop liveDesktop = null;
            AppDomain.CurrentDomain.UnhandledException += delegate(object s, UnhandledExceptionEventArgs ev) {
                var ex = ev.ExceptionObject as Exception;
                if (ex != null) {
                    string gRoot = liveDesktop != null ? liveDesktop.ConnectedRoot : root;
                    string tabName = liveDesktop != null ? liveDesktop.ActiveTab : "startup";
                    CrashGuard.RecordCrash(settings, gRoot, tabName, ex);
                }
            };
            TaskScheduler.UnobservedTaskException += delegate(object s, UnobservedTaskExceptionEventArgs ev) {
                string gRoot = liveDesktop != null ? liveDesktop.ConnectedRoot : root;
                string tabName = liveDesktop != null ? liveDesktop.ActiveTab : "background";
                CrashGuard.RecordCrash(settings, gRoot, tabName, ev.Exception);
                ev.SetObserved();
            };

            var interactive = Application.Current ?? new Application();  // the update prompt has made one when it was shown
            interactive.ShutdownMode = ShutdownMode.OnLastWindowClose;
            interactive.DispatcherUnhandledException += delegate(object s, System.Windows.Threading.DispatcherUnhandledExceptionEventArgs ev) {
                if (liveDesktop != null) {
                    liveDesktop.HandleCaughtCrash(ev.Exception);
                    ev.Handled = true;
                } else {
                    CrashGuard.RecordCrash(settings, root, "startup", ev.Exception);
                }
            };
            LaunchGuard.EnsureStartMenuShortcut(typeof(Program).Assembly.Location);
            using (var interactiveLock = new System.Threading.Mutex(false, "Local\\Nioh3ModForgeInteractive")) {
                liveDesktop = new Desktop(settings, root, root == null);
                long afterUpdate;
                if (long.TryParse(Value(args, "--after-update"), System.Globalization.NumberStyles.Integer,
                        System.Globalization.CultureInfo.InvariantCulture, out afterUpdate)) {
                    var shown = liveDesktop;  // #287: reopened by the updater script; log how the updater run went
                    shown.Window.Loaded += delegate { shown.ReportUpdaterAfterRelaunch(root, afterUpdate); };
                }
                liveDesktop.Window.ContentRendered += delegate {
                    liveDesktop.WindowWorks();
                    if (Value(args, "--after-update") == null)
                        liveDesktop.Window.Dispatcher.BeginInvoke(System.Windows.Threading.DispatcherPriority.ApplicationIdle, new Action(liveDesktop.ReportTipAtStart));
                };
                interactive.Run(liveDesktop.Window);
                GC.KeepAlive(interactiveLock);
            }
            return 0;
        }

        public static bool Has(string[] args, string name) {
            return args.Any(arg => string.Equals(arg, name, StringComparison.OrdinalIgnoreCase));
        }

        public static string Value(string[] args, string name) {
            for (int i = 0; i < args.Length - 1; i++)
                if (string.Equals(args[i], name, StringComparison.OrdinalIgnoreCase)) return args[i + 1];
            return null;
        }
    }
}
