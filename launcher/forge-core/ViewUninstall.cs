using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Threading;

namespace Shrine {
    // One of the two ways to uninstall.
    public sealed class UninstallOption : ViewObject {
        public UninstallChoice Choice { get; internal set; }
        public string Name { get; internal set; }
        public string Help { get; internal set; }
        public bool Selected { get; internal set; }
        internal UninstallPage Page;
        public void Pick() { Page.Pick(Choice); }
    }

    public sealed class UninstallRow { public string Name { get; set; } public string Detail { get; set; } public string Tip { get; set; } }

    // "Goes away", "Comes back" or "Stays", with a row for each folder or kind of file.
    public sealed class UninstallGroup {
        public UninstallFate Fate { get; set; }
        public string Title { get; set; }
        public string Detail { get; set; }  // "1,204 files, 312 MB"
        public Tone Tone { get; set; }
        public IList<UninstallRow> Rows { get; set; }
    }

    // More > Uninstall... It works without a session that could be opened, so also when the mods or their files are broken.
    // The window calls Refresh when it shows the page, and closes the program on CloseWanted without writing anything.
    public sealed class UninstallPage : ForgePage {
        public Action<Action> Worker = work => ThreadPool.QueueUserWorkItem(delegate { work(); });
        public event Action CloseWanted;

        UninstallPlan plan;
        readonly string root;
        int reading;     // only the newest reading counts
        bool running;

        // gameFolder: null = the folder that is open, else the one Mod Forge lies in.
        public UninstallPage(ForgeSession session, IForgeHost host, string gameFolder = null) : base(session, host) {
            root = gameFolder;
            Options = new List<UninstallOption> {
                new UninstallOption { Page = this, Choice = UninstallChoice.KeepSettings, Selected = true, Name = "Remove our mods, keep my settings", Help = "Settings, records and outfits stay in the game folder. A new install uses them again." },
                new UninstallOption { Page = this, Choice = UninstallChoice.Everything, Name = "Remove everything of ours", Help = "Also your settings, records and outfits. Saves and mods of others always stay." },
            };
            Groups = new List<UninstallGroup>();
        }

        public string Title { get { return "Uninstall"; } }
        public IList<UninstallOption> Options { get; private set; }
        public IList<UninstallGroup> Groups { get; private set; }
        public UninstallChoice Choice { get { return Options.First(o => o.Selected).Choice; } }
        public bool Running { get { return running; } }             // files are being moved: the window must stay open
        public UninstallPlan Plan { get { return plan; } }          // every file, for a full list
        public string BusyText { get; private set; }                // null: nothing is running
        public string BlockedText { get { return plan == null ? null : plan.Blocked; } }
        public bool CanConfirmSteam { get { return plan != null && plan.CanConfirmSteam; } }  // show "I verified the game files in Steam"
        public string NoticeText { get; private set; }              // an earlier uninstall that was cut off was taken back
        public string DoneText { get; private set; }                // the uninstall is finished: show only this
        public string EmptyText { get { return plan != null && plan.Blocked == null && plan.Nothing ? "Nothing of our mods is in this game folder." : null; } }
        public bool CanUninstall { get { return BusyText == null && DoneText == null && plan != null && plan.Blocked == null && !plan.Nothing; } }

        string Folder {
            get {
                string exe = ForgePlatform.ExePath();
                return root ?? Session.Root ?? EngineLayout.FindGame(string.IsNullOrEmpty(exe) ? null : Path.GetDirectoryName(exe));
            }
        }

        public void Refresh() { Read(false); }
        public void ConfirmSteam() { Read(true); }

        internal void Pick(UninstallChoice choice) {
            if (running || DoneText != null || Choice == choice) return;
            foreach (var o in Options) { o.Selected = o.Choice == choice; o.RaiseChanged(); }
            Play(ForgeSound.Tab);
            Read(plan != null && plan.SteamVerified);
        }

        void Read(bool steam) {
            if (DoneText != null || running) return;
            string folder = Folder;
            var choice = Choice;
            int turn = ++reading;
            BusyText = "Looking at the game folder";
            Tell();
            Worker(delegate {
                string notice = null, error = null;
                UninstallPlan now = null;
                try {
                    notice = Uninstall.Recover(folder);
                    now = Uninstall.Plan(folder, choice, steam);
                } catch (Exception e) {
                    if (!(e is IOException) && !(e is UnauthorizedAccessException)) ActivityLog.Record(folder, "UNINSTALL_ERROR", e.ToString());
                    error = "The game folder cannot be read: " + e.Message;
                }
                Host.Post(delegate {
                    if (turn != reading) return;
                    BusyText = null;
                    plan = now ?? new UninstallPlan { Root = folder, Choice = choice, Blocked = error };
                    if (notice != null) NoticeText = notice;
                    Groups = Grouped(plan);
                    Tell();
                });
            });
        }

        public void Start() {
            if (!CanUninstall) return;
            var shown = plan;
            Host.Ask(new ForgeQuestion {
                Title = "Uninstall the mods?",
                Text = Uninstall.Files(shown.Count(UninstallFate.GoesAway)) + " will be removed (" + SizeText(shown.Bytes(UninstallFate.GoesAway)) + ")."
                    + (shown.Count(UninstallFate.GivenBack) > 0 ? " " + Uninstall.Files(shown.Count(UninstallFate.GivenBack)) + " will be put back as before the mods." : "")
                    + (shown.Choice == UninstallChoice.KeepSettings ? " Your settings, records and outfits stay." : " Your mod settings, records and outfits go too.")
                    + " Your saves and mods of others are not touched. Mod Forge closes afterwards.",
                Yes = "Uninstall", Tone = Tone.Danger,
                OptionText = "Keep the removed files in a folder in the game folder, not in the " + Uninstall.Sys.TrashName,
            }, answer => { if (answer != null && answer.Yes) Go(shown, answer.Option); });
        }

        void Go(UninstallPlan shown, bool keepFolder) {
            if (!CanUninstall) return;
            running = true;
            BusyText = "Uninstalling";
            Record("UNINSTALL", shown.Choice + ": " + shown.Count(UninstallFate.GoesAway) + " files, " + shown.Count(UninstallFate.GivenBack) + " given back");
            Tell();
            Worker(delegate {
                UninstallResult res;
                try { res = Uninstall.Run(shown, keepFolder, t => Host.Post(delegate { BusyText = t; Tell(); })); }
                catch (Exception e) { res = new UninstallResult { Text = "The uninstall stopped: " + e.Message }; }
                Host.Post(delegate {
                    running = false;
                    BusyText = null;
                    if (!res.Done) { NoticeText = res.Text; Read(shown.SteamVerified); return; }
                    DoneText = res.Text;
                    Groups = new List<UninstallGroup>();
                    Tell();
                });
            });
        }

        // The button under DoneText. The files are gone: Mod Forge has nothing left to work with.
        public void Close() { if (DoneText != null && CloseWanted != null) CloseWanted(); }

        static IList<UninstallGroup> Grouped(UninstallPlan plan) {
            var res = new List<UninstallGroup>();
            foreach (var fate in new[] { UninstallFate.GoesAway, UninstallFate.GivenBack, UninstallFate.Stays }) {
                var files = plan.Files.Where(f => f.Fate == fate).ToList();
                if (files.Count == 0) continue;
                res.Add(new UninstallGroup {
                    Fate = fate, Tone = fate == UninstallFate.GoesAway ? Tone.Warn : fate == UninstallFate.GivenBack ? Tone.Good : Tone.Normal,
                    Title = fate == UninstallFate.GoesAway ? "Goes away" : fate == UninstallFate.GivenBack ? "Comes back as before" : "Stays",
                    Detail = fate == UninstallFate.Stays ? "" : Uninstall.Files(files.Count) + ", " + SizeText(files.Sum(f => f.Bytes)),
                    Rows = files.GroupBy(f => fate == UninstallFate.GoesAway || f.Why.StartsWith("yours", StringComparison.Ordinal) ? f.Group : f.Name)
                        .Select(g => new UninstallRow {
                            Name = g.Key, Detail = g.First().Why.Length > 0 ? g.First().Why : Uninstall.Files(g.Count()) + ", " + SizeText(g.Sum(f => f.Bytes)),
                            Tip = string.Join("\n", g.Take(30).Select(f => f.Name).ToArray()) + (g.Count() > 30 ? "\nand " + (g.Count() - 30).ToString(CultureInfo.InvariantCulture) + " more" : "") }).ToList(),
                });
            }
            return res;
        }

        internal static string SizeText(long bytes) {
            return bytes < 1024 * 1024 ? Math.Max(1, bytes / 1024).ToString(CultureInfo.InvariantCulture) + " KB"
                : bytes < 1024L * 1024 * 1024 ? (bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB" : (bytes / 1073741824.0).ToString("0.00", CultureInfo.InvariantCulture) + " GB";
        }
    }
}
