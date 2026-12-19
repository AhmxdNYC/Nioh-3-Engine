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
[assembly: AssemblyCopyright("Open Source (https://github.com/AhmxdNYC/Nioh-3-Engine)")]
[assembly: AssemblyVersion("1.9.34.0")]
[assembly: AssemblyFileVersion("1.9.34.0")]

namespace Shrine {
    static class Program {
        [DllImport("kernel32.dll")] static extern bool AttachConsole(int processId);
        [STAThread]
        public static void Main(string[] args) {
            Environment.Exit(RealMain(args));
        }

        static int RealMain(string[] args) {
            string shot = Value(args, "--shot");
            string log = Value(args, "--log");
            string root = Value(args, "--root");
            string settings = Value(args, "--settings");
            if (Has(args, "--selftest")) {
                ForgeAudio.HeadlessSilent = true;
                AttachConsole(-1);
                var app = new Application();
                return Verify.Run(app, shot, log);
            }
            if (shot != null) {
                ForgeAudio.HeadlessSilent = true;
                if (string.IsNullOrEmpty(root)) return 2;
                var app = new Application();
                var desktop = new Desktop(settings ?? Path.GetTempFileName(), root, false);
                string tab = Value(args, "--tab");
                if (tab != null) desktop.SwitchTab(tab);
                string search = Value(args, "--search");  // #197566: picture of the list with a search typed
                if (search != null) {
                    string box = desktop.ActiveTab == "settings" ? "SettingsSearchBox"
                        : desktop.ActiveTab == "keybinds" ? "KeybindsSearchBox" : "SearchBox";
                    desktop.Find<TextBox>(box).Text = search;
                }
                desktop.Capture(shot);
                return 0;
            }
            if (settings == null)
                settings = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Nioh3Shrine", "game-folder.txt");

            // v2.0.6: clean stale old .asi copies at every start (also the automatic one at game boot)
            try {
                string repairRoot = root;
                if (string.IsNullOrEmpty(repairRoot) && File.Exists(settings)) repairRoot = File.ReadAllText(settings).Trim();
                LegacyAsiRepair.Run(repairRoot);
                if (!Has(args, "--selftest")) RdbSkins.RefreshBodyMasksIfStale(repairRoot);
            } catch { }
            if (Has(args, "--launch-game") || Has(args, "--check-update-prompt")) {
                bool postPrompt = Has(args, "--check-update-prompt");
                int rc = LaunchGuard.RunLaunchWrapper(settings, root, args, postPrompt);
                if (rc != 99) return rc;
            }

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

            var interactive = new Application();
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
