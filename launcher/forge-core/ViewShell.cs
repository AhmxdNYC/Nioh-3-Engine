using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;

namespace Shrine {
    // The frame around the pages: the pages themselves, the More menu, Launch, the footer, and what is said over a page (a crash, an
    // update in ViewUpdates.cs). A window makes one of these, calls Start, and draws it.
    public sealed class ForgeShell : ViewObject {
        const int LiveMs = 1500, LaunchSeconds = 3;  // LiveMs: at every second tick, so the launch button follows the game within two seconds

        readonly IForgeWindow window;
        LaunchState lastLaunch;
        bool lastLaunchWatched, launchBusy, liveBusy, hidden;
        readonly GameButton button = new GameButton();
        DateTime nextLive, nextLaunch;
        int liveCount;
        Timer timer;
        CrashRecord crash;
        string versionRoot;
        uint gameStamp;
        string menuShown;
        long awaySignature;

        public ForgeSession Session { get; private set; }
        public ModsPage Mods { get; private set; }
        public SettingsPage Settings { get; private set; }
        public HotkeysPage Hotkeys { get; private set; }
        public SavesPage Saves { get; private set; }
        public FoldersPage Folders { get; private set; }
        public ToolsPage Tools { get; private set; }
        public ForgeUpdates Updates { get; private set; }
        public UninstallPage Uninstaller { get; private set; }  // also when no game folder can be opened. When it is done the window closes, and nothing may be saved any more
        public LaunchSettings LaunchWith { get; private set; }

        readonly ForgeStart start;
        readonly Action<Action> worker;  // runs slow work beside the window's thread

        public ForgeShell(ForgeStart start, IForgeWindow window) : this(start, window, InBackground) { }
        // The window may be gone when the work ends: there is nobody to tell then.
        static void InBackground(Action work) { ThreadPool.QueueUserWorkItem(delegate { try { work(); } catch (Exception) { } }); }
        // A test runs slow work right away.
        internal ForgeShell(ForgeStart start, IForgeWindow window, Action<Action> worker) {
            var session = Session = new ForgeSession(start.SettingsPath);
            this.start = start;
            if (start.Files.Count > 0) waiting = start.Files;
            this.window = window;
            this.worker = worker;
            ForgeAudio.Enabled = session.Prefs.SoundEnabled;
            LaunchWith = LaunchSettings.Load(session.SettingsPath);
            Page = ForgeLink.Mods;
            Pages = new[] {
                new NavItem { Id = ForgeLink.Mods, Name = "Mods", Icon = "Layers" }, new NavItem { Id = ForgeLink.Settings, Name = "Settings", Icon = "Sliders", Help = "Every setting of every mod" },
                new NavItem { Id = ForgeLink.Hotkeys, Name = "Hotkeys", Icon = "Keys", Help = "Keys and controller buttons" }, new NavItem { Id = ForgeLink.Saves, Name = "Saves", Icon = "Save", Help = "Named saves and backups" },
                new NavItem { Id = ForgeLink.Folders, Name = "Folders", Icon = "Folder", Help = "Open the folders and files the mods use" },
                new NavItem { Id = ForgeLink.Tools, Name = "Tools", Icon = "Tools", Help = "Updates, presets, health check, support files" }
            };
            UninstallEntry = new NavItem { Id = ForgeLink.Uninstall, Name = "Uninstall", Icon = "Trash", Help = "Remove our mods from the game folder. You see first what goes and what stays" };
            Mods = new ModsPage(session, window) { Worker = worker };
            Settings = new SettingsPage(session, window);
            Hotkeys = new HotkeysPage(session, window);
            Updates = new ForgeUpdates(session, window, Refresh, worker);
            Saves = new SavesPage(this, window, worker);
            Folders = new FoldersPage(this, window, worker);
            Tools = new ToolsPage(this, window, worker);
            Uninstaller = new UninstallPage(session, window, start.Root) { Worker = worker };
            Uninstaller.CloseWanted += window.Close;
            Updates.Changed += Draw;
            Mods.Changed += Draw;
            Mods.Searched += delegate { if (Page != ForgeLink.Mods) Go(ForgeLink.Mods); };
            Hotkeys.Changed += Draw;
            session.Opened += delegate { ReadVersion(); CheckGame(); RefreshOther(); Draw(); };
            lastLaunch = LaunchTracker.Load(session.SettingsPath);
            lastLaunchWatched = lastLaunch != null && (!LaunchTracker.Final(lastLaunch) || DateTime.UtcNow - lastLaunch.StartUtc() < LaunchTracker.CrashWatch || !lastLaunch.ResultLogged);
            crash = CrashGuard.LoadPendingCrash(session.SettingsPath);
            if (crash != null) Crash = CrashNote.Of(crash, true);
            ReadVersion();
            Draw();
        }

        // ---- starting and stopping

        // Repairs what an older version left, opens the game folder, and starts looking at the game and for updates.
        public void Start() {
            LaunchGuard.StopWaiting();
            Try(delegate {
                string found = start.FindGame(), undone = found == null ? null : Uninstall.Recover(found);  // an uninstall that was cut off is taken back first
                start.Repair();
                if (found != null) OpenGame(found, false);
                if (undone != null) window.Say(undone, null);
                if (WindowsPlaces.UsesTests(ForgePlatform.Places)) ActivityLog.Record(Session.Root, "TEST_PLACES", "Desktop and Documents are those of the test");
                if (start.Ignored.Count > 0) ActivityLog.Record(Session.Root, "START_OPTIONS", "Ignored, Mod Forge has no such option: " + string.Join(", ", start.Ignored.ToArray()));
            });
            Try(ShowAsked);
            if (!ForgeAudio.HeadlessSilent && start.Shot == null) LaunchGuard.EnsureStartMenuShortcut(ForgePlatform.ExePath());
            if (waiting != null && !Session.Ready) window.Say("Choose the game folder first. Then " + (waiting.Count == 1 ? Path.GetFileName(waiting[0]) + " is" : waiting.Count + " files are") + " added.", null);
            if (start.AfterUpdate != null) Updates.AfterRelaunch(start.Root, start.AfterUpdate.Value);
            timer = new Timer(delegate { window.Post(Tick); }, null, 1000, 1000);
            if (Session.Prefs.AutoUpdateOnStartup && !ForgeAudio.HeadlessSilent && start.Shot == null) Updates.Check(false, "both");
            Updates.WindowWorks();
            if (!ForgeAudio.HeadlessSilent) TipAtStart();
        }

        // What Mod Forge asks and tells once. A start that is about something else leaves it for the next one.
        public void TipAtStart() {
            if (!Session.Ready || crash != null || waiting != null || start.Files.Count > 0 || start.Shot != null || start.AfterUpdate != null || Leaving) return;
            window.Post(AskAboutData);
        }

        void ReportTipOnce() {
            if (Session.Prefs.ReportTipShown || Leaving) return;
            window.Ask(ReportTip.Card, delegate { ReportTip.Seen(Session.Prefs, Session.SettingsPath); });
        }

        // The question about data, once for the game and Mod Forge together, then "How to report".
        void AskAboutData() {
            string root = Session.Root;
            if (Leaving || !ShareChoice.Ask(root)) { ReportTipOnce(); return; }
            ActivityLog.Record(root, "SHARE_QUESTION", "shown");
            var card = ShareChoice.Card;
            card.OpenLink = link => window.Open(new ForgeLink { Page = ForgeLink.Web, Target = "https://" + link });
            bool open = true, left = false;
            Updates.Closing = delegate {
                if (!open) return;
                left = true;
                ShareChoice.NotAnswered(root);
                ActivityLog.Record(root, "SHARE_QUESTION", "closed by an update before an answer: asked again at the next start");
            };
            window.Ask(card, delegate(ForgeAnswer answer) {
                open = false;
                if (left) return;
                bool saved = ShareChoice.Set(root, answer.Yes);
                ActivityLog.Record(root, "SHARE_QUESTION", (answer.Yes ? "yes" : "no") + (saved ? "" : ", but it could not be written: it stays off"));
                Tools.DrawSwitches();
                ReportTipOnce();
            });
        }

        // --tab and --search.
        void ShowAsked() {
            if (start.Tab != null && start.Tab != Page) Go(start.Tab);
            if (string.IsNullOrEmpty(start.Search)) return;
            if (Page == ForgeLink.Settings) Settings.Search = start.Search;
            else if (Page == ForgeLink.Hotkeys) Hotkeys.Search = start.Search;
            else if (CanSearchMods) Mods.Search = start.Search;
        }

        public void Stop() {
            if (timer != null) timer.Dispose();
            timer = null;
            Settings.WriteMoved();
        }

        // The window is in front again, or not any more.
        public void SetActive(bool active) {
            if (Leaving) return;
            if (!active) { awaySignature = Session.DiskSignature(); return; }
            CheckGame();
            // The game's own menu writes the same files.
            if (awaySignature == 0 || awaySignature == Session.DiskSignature()) return;
            if (Page == ForgeLink.Mods) Mods.Refresh();
            else if (Page == ForgeLink.Settings) { Settings.Refresh(); Hotkeys.RefreshIfChanged(); }
            else if (Page == ForgeLink.Hotkeys) Hotkeys.Refresh();
            else RefreshOther();
        }

        // Saves, Folders and Tools are read when they are shown.
        void RefreshOther() {
            if (Page == ForgeLink.Saves) Saves.Refresh();
            else if (Page == ForgeLink.Folders) Folders.Refresh();
            else if (Page == ForgeLink.Tools) Tools.Refresh();
        }

        // A minimized window does not look whether the game runs.
        public void SetHidden(bool value) {
            hidden = value;
            if (!value) CheckGame();
        }

        // The mods are being removed, or are gone: nothing of Mod Forge may look at the files or save something now.
        bool Leaving { get { return Uninstaller.Running || Uninstaller.DoneText != null; } }

        // Once a second, on the window's thread. Start does it.
        public void Tick() { Tick(DateTime.UtcNow); }
        internal void Tick(DateTime now) {
            if (Leaving) return;
            Settings.Tick(now);
            if (!hidden && now >= nextLive) {
                nextLive = now.AddMilliseconds(LiveMs);
                CheckGame(now, ++liveCount % 3 == 0);
            }
            if (lastLaunchWatched && now >= nextLaunch) {
                nextLaunch = now.AddSeconds(LaunchSeconds);
                WatchLaunch(now);
            }
        }

        void Try(Action action) {
            try { action(); } catch (Exception error) { Mods.Failed(error); }
        }

        internal void Refresh() {
            Session.SyncSettings();
            Mods.Refresh();
            Settings.Refresh();
            Hotkeys.Refresh();
            RefreshOther();
        }

        // ---- the pages

        public string Page { get; private set; }      // one of the names in ForgeLink
        public string PageTitle { get { return Page == ForgeLink.Uninstall ? Uninstaller.Title : Pages.First(p => p.Id == Page).Name; } }
        public IList<NavItem> Pages { get; private set; }
        // Settings and Hotkeys have a search of their own. On the other pages the one for mods is there: typing leads to the list.
        public bool CanSearchMods { get { return Page == ForgeLink.Mods || Page == ForgeLink.Saves || Page == ForgeLink.Folders || Page == ForgeLink.Tools; } }
        public NavItem HotkeysEntry { get { return Pages[2]; } }  // the sidebar of the Mods page has these two too
        public NavItem SavesEntry { get { return Pages[3]; } }
        public NavItem UninstallEntry { get; private set; }       // at the end of the sidebar of every page

        public void Go(string page) {
            if (Leaving) return;  // Uninstall stays on screen until the window closes
            if (Page == ForgeLink.Hotkeys) Hotkeys.Leave();
            Page = page == ForgeLink.Uninstall || Pages.Any(p => p.Id == page) ? page : ForgeLink.Mods;
            if (Page == ForgeLink.Uninstall) Uninstaller.Refresh();
            else if (Page == ForgeLink.Settings) {
                Settings.RefreshIfChanged();
                window.Post(delegate { Hotkeys.RefreshIfChanged(); });  // the number on Hotkeys can wait until the page is there
            } else if (Page == ForgeLink.Hotkeys) Hotkeys.RefreshIfChanged();
            else if (Page == ForgeLink.Mods) Mods.RefreshIfChanged();
            else RefreshOther();
            CheckGame();
            Draw();
        }

        // Goes where a link points, or opens the file, folder or web page. False: only the window can do it (mods to scroll to, the box for a new category).
        public bool Follow(ForgeLink link) {
            if (link == null) return false;
            if (link.Page == ForgeLink.File || link.Page == ForgeLink.Folder) {
                bool file = link.Page == ForgeLink.File;
                Beside(delegate {
                    string wrong;
                    ForgeFolders.Open(new ForgeLocation { Label = file ? ForgePath.Name(link.Target) : "The folder", Path = link.Target, IsFile = file }, out wrong);
                    return wrong;
                });
                return true;
            }
            if (link.Page == ForgeLink.Document || link.Page == ForgeLink.Web) {
                Beside(() => ForgeFolders.OpenWith(link.Target));
                return true;
            }
            if (link.Page != ForgeLink.Uninstall && Pages.All(p => p.Id != link.Page)) return false;
            Go(link.Page);
            var files = link.Files ?? new string[0];
            if (Page == ForgeLink.Settings) {
                if (link.Target != null) Settings.Select(link.Target);
                if (files.Length > 0) Settings.Reveal(files[0]);
            } else if (Page == ForgeLink.Hotkeys && link.Target != null) Hotkeys.Reveal(link.Target);
            return Page != ForgeLink.Mods || files.Length == 0;
        }

        // Opens something outside; the answer is what went wrong, or null.
        void Beside(Func<string> open) {
            worker(delegate {
                string wrong = open();
                if (wrong != null) window.Post(delegate { window.Say(wrong, null); });
            });
        }

        // The player picked this page: with its sound.
        public void GoTo(string page) { ForgeAudio.Play(ForgeSound.Tab); Go(page); }

        void ShowMenuKey() {
            GoTo(ForgeLink.Hotkeys);
            Hotkeys.RevealMenuKey();
        }

        // ---- mods in, the game started

        public bool CanInstall { get { return Mods.CanInstall; } }
        public string InstallTip { get { return "Pick mod files on this PC: .asi, .dll, .addon64, .zip, .rar, .7z, or combo trials (.txt). You can also drop them anywhere on this window."; } }

        internal static readonly string[] ModFiles = { "asi", "dll", "addon", "addon64", "zip", "rar", "7z", "json", "fdata", "txt" };

        public void Install() {
            window.PickFiles(new ForgeFileQuestion { Title = "Install mod", Many = true, TypeName = "Mods & Outfits",
                Types = ModFiles }, delegate(IList<string> files) { if (files != null && files.Count > 0) InstallFiles(files); });
        }

        public void InstallFiles(IList<string> paths) { InstallFiles(paths, delegate { }); }
        void InstallFiles(IList<string> paths, Action after) {
            if (Page != ForgeLink.Mods) Go(ForgeLink.Mods);  // the result shows there
            Mods.Import(paths, after);
        }

        // Files dropped on the window. Call it while the drop is still going on: files of an archive program are gone after that. `slow` shows
        // a text now, before the window stands still for something big.
        public void InstallDropped(IList<string> paths, Action<string> slow) { InstallDropped(paths.Select(p => new DroppedItem { Path = p }).ToList(), slow); }
        public void InstallDropped(IList<DroppedItem> items, Action<string> slow) {
            DroppedFiles kept;
            try {
                kept = DroppedFiles.Keep(items, Session.Root, slow);
                if (kept.Paths.Count == 0) throw new IOException("No file came with that drop. If it is in an archive, unpack it first, then drop its files here.");
            } catch (IOException e) { NotDropped(e); return; }
            catch (UnauthorizedAccessException e) { NotDropped(e); return; }
            InstallFiles(kept.Paths, kept.Dispose);
        }
        void NotDropped(Exception why) {
            ActivityLog.Record(Session.Root, "DROP_FAILED", why.Message);
            if (Page != ForgeLink.Mods) Go(ForgeLink.Mods);
            var none = new DropResult();
            none.Errors.Add(why.Message);
            Mods.TellImport(none);
        }

        public void ChooseGameFolder() {
            window.PickFolder("Choose the folder containing Nioh3.exe", delegate(string folder) {
                if (string.IsNullOrEmpty(folder)) return;
                Try(delegate { OpenGame(folder, true); });
            });
        }

        void OpenGame(string folder, bool remember) {
            Session.Open(folder, remember);
            string note = string.Join(" ", new[] { Mods.FixNote, RdbSkins.TakeRefreshNote() }.Where(t => !string.IsNullOrEmpty(t)).ToArray());
            window.Say(note.Length == 0 ? "Ready — changes save automatically to disk." : note, null);
            if (waiting != null) window.Post(InstallWaiting);
        }

        IList<string> waiting;  // the files this program was started with, until there is a game folder
        void InstallWaiting() {
            var files = waiting;
            waiting = null;
            if (files != null) Try(delegate { InstallFiles(files); });
        }

        public bool CanLaunch { get { return button.State == GameButtonState.Launch ? Mods.CanPlay : !button.IsBusy; } }  // the button works: it starts the game, or stops it
        public string LaunchText { get { return button.Text(ClashText == null ? "Launch Nioh 3" : "Launch anyway"); } }
        public bool StopsGame { get { return button.Stops; } }  // the button is drawn as one that stops
        public string ClashText { get { return Mods.ClashText; } }  // the mods that clash, beside the launch button; null: none
        public void ShowClashes() {
            if (Page != ForgeLink.Mods) Go(ForgeLink.Mods);
            Mods.ShowClashes();
        }
        public string LaunchTip { get { return button.Tip(Mods.PlayTip); } }

        // The button: starts the game, or stops the one that runs.
        public void Launch() {
            if (button.State == GameButtonState.Running) { StopGame(); return; }
            Try(delegate {
                bool vanilla = VanillaLaunch.IsVanillaMode(Session.Root);
                StartGame(vanilla ? "Launch (Vanilla mode active)" : "Launch (Modded)", delegate(LaunchPlan plan) {
                    ForgeAudio.Play(ForgeSound.Launch);
                    string clashing = Mods.ClashingMods;  // read before the notices are read again
                    Mods.ShowHiddenNotices();  // "Not now" lasts until this launch
                    window.Say((clashing == null ? "" : "Launching anyway. Clashing mods: " + clashing + ". ") + (plan.Commands != null ? "Launch requested through Steam."
                        : "Launch requested with " + plan.Description + "." + (plan.Note == null ? "" : " " + plan.Note)), null);
                });
            });
        }

        void StartGame(string detail, Action<LaunchPlan> then) {
            if (button.IsBusy) { window.Say(GameButton.Busy, null); return; }
            var plan = GameLauncher.Plan(LaunchWith, Session.Root);
            if (!plan.Ok) {
                ForgeAudio.Play(ForgeSound.ToggleOff);
                window.Say("Can't launch: " + plan.Error, null);
                return;
            }
            // Steam focuses a running copy by itself; starting Nioh3.exe or another launcher would open a second one.
            if (LaunchWith.Method != LaunchMethod.Steam && LiveBridge.IsGameRunning()) {
                OfferEndGame(LiveBridge.GetGamePids(), () => StartGame(detail, then));
                return;
            }
            string method = GameLauncher.MethodLabel(LaunchWith.Method);
            ActivityLog.Record(Session.Root, "LAUNCH_GAME", detail + " via " + method);
            button.Started(DateTime.UtcNow);
            Draw();
            worker(delegate {
                string error = GameLauncher.Start(plan);
                window.Post(delegate {
                    if (error != null) { button.NotStarted(); Draw(); }
                    Try(delegate {
                        if (error == null) { Watch(method); then(plan); return; }
                        ForgeAudio.Play(ForgeSound.Warn);
                        window.Say(error, null);
                        ActivityLog.Record(Session.Root, "LAUNCH_FAILED", error);
                    });
                });
            });
        }

        // Every click on a button, for the activity log. The window calls it: the title of the window ("main" for this one), what is written on
        // the button, its name in the window, and what a switch is now.
        public void Clicked(string where, string label, string name, bool? on) {
            label = string.Join(" ", (label ?? "").Split((char[])null, StringSplitOptions.RemoveEmptyEntries));
            ActivityLog.Record(Session.Root, "UI_CLICK", (string.IsNullOrEmpty(where) ? "?" : where) + ": " + (label.Length == 0 ? "(no label)" : label.Length > 80 ? label.Substring(0, 80) : label)
                + (string.IsNullOrEmpty(name) ? "" : " [" + name + "]") + (on == null ? "" : on.Value ? " -> on" : " -> off"));
        }

        // A game that hangs is in the way of the next start. Only ends the one the player was told about.
        void OfferEndGame(int[] pids, Action then) {
            if (pids.Length == 0) { window.Say("Nioh 3 is already running.", null); return; }
            string who = LiveBridge.DescribePids(pids);
            window.Ask(new ForgeQuestion { Title = "End Nioh 3?", Yes = "End Nioh 3", Tone = Tone.Danger,
                Text = "Nioh 3 is already running (" + who + ").\n\nEnd it and start it again? Unsaved progress in the game is lost." }, delegate(ForgeAnswer answer) {
                if (answer == null || !answer.Yes) { window.Say("Nioh 3 is already running.", null); return; }
                if (button.IsBusy) return;
                button.StopBegins();
                Draw();
                ActivityLog.Record(Session.Root, "END_GAME", who);
                window.Say("Ending Nioh 3...", null);
                worker(delegate {
                    int[] left = pids;
                    bool runs = true;
                    try { left = LiveBridge.EndGame(pids, 5000, Session.Root); runs = LiveBridge.IsGameRunning(); } catch { }
                    window.Post(delegate {
                        button.StopEnded(left.Length > 0 || runs);
                        CheckGame();
                        Draw();
                        if (left.Length == 0 && !runs) { Try(then); return; }
                        ForgeAudio.Play(ForgeSound.Warn);
                        window.Say(left.Length > 0 ? LiveBridge.DidNotEnd(left) : "Nioh 3 is already running.", null);
                    });
                });
            });
        }

        void StopGame() {
            int[] pids = LiveBridge.GetGamePids();
            if (pids.Length == 0) {
                window.Say(LiveBridge.IsGameRunning() ? GameButton.Unknown : GameButton.Gone, null);
                CheckGame();
                return;
            }
            window.Ask(new ForgeQuestion { Title = GameButton.AskTitle, Text = GameButton.AskText, Yes = GameButton.AskYes, Tone = Tone.Danger }, delegate(ForgeAnswer answer) {
                if (answer == null || !answer.Yes || button.IsBusy) return;
                if (button.State != GameButtonState.Running) { window.Say(GameButton.Gone, null); return; }  // it ended while the question was open
                button.StopBegins();
                Draw();
                window.Say(GameButton.Working, null);
                worker(delegate {
                    var result = GameButton.Stop(pids, Session.Root);
                    window.Post(delegate {
                        button.StopEnded(result.Runs);
                        CheckGame();
                        Draw();
                        if (result.Runs) ForgeAudio.Play(ForgeSound.Warn);
                        window.Say(result.Text, null);
                    });
                });
            });
        }

        void Watch(string method) {
            var on = Session.Ready ? Session.Library.Read().Where(m => m.Enabled).Select(m => m.Name).ToList() : new List<string>();
            lastLaunch = LaunchTracker.Begin(Session.SettingsPath, Session.Root, method, VanillaLaunch.IsVanillaMode(Session.Root), on, DateTime.UtcNow);
            lastLaunchWatched = true;
            nextLaunch = DateTime.MinValue;
            Draw();
        }

        // Starts the game without mods, or brings them back.
        public void FlipVanilla() {
            if (!Session.Ready) return;
            Try(delegate {
                bool back = VanillaLaunch.IsVanillaMode(Session.Root);
                var result = back ? VanillaLaunch.RestoreMods(Session.Root) : VanillaLaunch.EnterVanillaMode(Session.Root);
                ForgeAudio.Play(back ? ForgeSound.ToggleOn : ForgeSound.Launch);
                ActivityLog.Record(Session.Root, back ? "VANILLA_RESTORE" : "VANILLA_ENTER", result.Message);
                Mods.Refresh();
                Session.RaiseModsChanged();
                Draw();
                if (back || !result.IsVanilla) window.Say(result.Message, null);
                else StartGame("Launch (Vanilla mode entered)", delegate {
                    window.Say(result.Message + " Launching clean vanilla with " + GameLauncher.MethodLabel(LaunchWith.Method) + ".", null);
                });
            });
        }

        // ---- the last launch: which mods loaded. It is read from the logs.

        public string LastLaunchText { get; private set; }  // null: no launch yet
        public Tone LastLaunchTone { get; private set; }
        public string LastLaunchTip { get { return "Click to see what loaded in the last launch from Mod Forge"; } }

        public void ShowLastLaunch() {
            if (lastLaunch == null) { window.Say("No launch from Mod Forge recorded yet.", null); return; }
            Try(delegate {
                if (Session.Ready) LaunchTracker.Evaluate(Session.Root, lastLaunch, DateTime.UtcNow);
                ActivityLog.Record(Session.Root, "LAUNCH_DETAILS_OPEN", lastLaunch.Summary);
                window.ShowText(new ForgeText { Title = "Last launch - what loaded",
                    Text = ForgeScrub.Text(lastLaunch.Summary + Environment.NewLine + Environment.NewLine + string.Join(Environment.NewLine, lastLaunch.Details.ToArray())) });
            });
        }

        void WatchLaunch(DateTime now) {
            string root = Session.Root;
            if (launchBusy || lastLaunch == null || root == null) return;
            launchBusy = true;
            var state = lastLaunch;
            worker(delegate {
                bool more = true;
                try { more = LaunchTracker.Tick(Session.SettingsPath, root, state, now); } catch { }
                window.Post(delegate {
                    launchBusy = false;
                    if (!more && ReferenceEquals(state, lastLaunch)) lastLaunchWatched = false;
                    Draw();
                });
            });
        }

        // ---- the game: its version, and whether it runs

        public IList<GameVersion> GameVersions { get; private set; }  // empty without a game folder
        public string GameVersionsTitle { get { return "Supported game versions"; } }
        public string VersionText { get; private set; }
        public string VersionTip { get; private set; }  // may be null
        public string ActiveText { get { return Mods.FooterText; } }
        public bool GameRuns { get; private set; }
        public bool GameIsLive { get; private set; }    // changes reach the running game right away
        public string GameText { get { return !GameRuns ? null : GameIsLive ? "Nioh 3 running · Live" : "Nioh 3 running · Next launch"; } }  // null while it is closed
        public string GameTip { get { return GameIsLive ? "Changes apply right away" : "Changes apply the next time you launch the game"; } }

        void ReadVersion() {
            string root = Session.Root;
            if (root == versionRoot && GameVersions != null) return;
            versionRoot = root;
            uint size;
            if (root == null || !DiagnosticsBundle.TryReadPeHeader(EngineLayout.At(root, "Nioh3.exe"), out gameStamp, out size)) gameStamp = 0;
            uint mine = gameStamp;
            var list = new List<GameVersion>();
            if (root != null)
                foreach (var v in GameBuilds.Supported) list.Add(new GameVersion(v.Value, v.Key == mine, true, "Mod Forge and its mods support Nioh 3 " + v.Value));
            if (mine != 0 && !GameBuilds.IsKnown(mine)) list.Add(new GameVersion(GameBuilds.Short(mine), true, false, GameBuilds.UnknownNote));
            GameVersions = list;
            string build = mine == 0 ? "" : GameBuilds.Short(mine);
            VersionText = root == null ? "No game folder yet" : mine == 0 ? "Installed version: unknown"
                : "Installed version: " + build + (build.StartsWith("DLC2 ", StringComparison.Ordinal) ? "  (game: " + build.Substring(5) + ")" : "");
            VersionTip = mine == 0 ? null : GameBuilds.IsKnown(mine) ? "Your game version is supported" : GameBuilds.UnknownNote;
        }

        void CheckGame() { CheckGame(DateTime.UtcNow, true); }
        // `draw`: also when nothing about the game is different.
        void CheckGame(DateTime now, bool draw) {
            if (liveBusy) return;
            liveBusy = true;
            worker(delegate {
                bool runs = false, live = false;
                try {
                    runs = LiveBridge.SeesGame();
                    live = runs && (LiveBridge.GameRunningOverride != null || LiveBridge.IsLiveEventListening());
                } catch { }
                window.Post(delegate {
                    liveBusy = false;
                    bool other = runs != GameRuns;
                    var before = button.State;
                    button.Saw(runs, now);
                    draw |= other || live != GameIsLive || before != button.State;
                    GameRuns = runs;
                    GameIsLive = live;
                    if (other) {
                        Updates.GameChanged(runs);
                        if (Page == ForgeLink.Saves) Saves.Refresh();
                    }
                    if (draw) Draw();
                });
            });
        }

        // ---- a crash of Mod Forge itself

        public CrashNote Crash { get; private set; }  // null: none

        // The window caught an error nobody expected.
        public void Caught(Exception error) {
            if (error == null) return;
            crash = CrashGuard.RecordCrash(Session.SettingsPath, Session.Root, Page, error);
            Crash = CrashNote.Of(crash, false);
            ForgeAudio.Play(ForgeSound.Warn);
            window.Say("Caught unexpected error (" + error.GetType().Name + ") — crash log saved safely.", null);
            Draw();
        }

        public void ReportCrash() {
            ShowReport(crash, "crash banner Report button");
            DismissCrash();
        }

        internal void ShowReport(CrashRecord about, string button) { window.ShowReport(new ReportForm(Session, window, worker, about, button)); }

        public void DismissCrash() {
            CrashGuard.ClearPendingCrash(Session.SettingsPath);
            crash = null;
            Crash = null;
            Draw();
        }

        // ---- choices

        public void SetAutoFix(bool on) {
            Session.Prefs.AutoFixLoader = on;
            Session.Prefs.Save(Session.SettingsPath);
            ForgeAudio.Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(Session.Root, "PREF_AUTOFIX", on ? "ON" : "OFF");
            window.Say(on ? "Auto-fix ASI / dinput8 is On — proxy mods & loader clashes are handled automatically."
                : "Auto-fix ASI / dinput8 is Off — loader DLLs and dinput8.dll will not be modified automatically.", null);
            Tools.DrawSwitches();
            Draw();
        }

        public void SetSound(bool on) {
            Session.Prefs.SoundEnabled = on;
            ForgeAudio.Enabled = on;
            Session.Prefs.Save(Session.SettingsPath);
            if (on) ForgeAudio.Play(ForgeSound.ToggleOn);
            window.Say(on ? "UI sound effects enabled." : "UI sound effects muted.", null);
            Tools.DrawSwitches();
            Draw();
        }

        // ---- the More menu

        public IList<ForgeMenuItem> Menu { get; private set; }  // a new list only when a line in it is different

        List<ForgeMenuItem> BuildMenu() {
            var list = new List<ForgeMenuItem>();
            foreach (var page in Pages.Skip(1)) {
                string id = page.Id;
                list.Add(new ForgeMenuItem { Text = page.Name, Tip = page.Help, Run = delegate { GoTo(id); } });
            }
            bool ready = Session.Ready, vanilla = ready && VanillaLaunch.IsVanillaMode(Session.Root);
            list.Add(ForgeMenuItem.Line());
            list.Add(new ForgeMenuItem { Text = "New mod pack...", Tip = "Group installed mods into one group", Run = Mods.NewPack });
            list.Add(new ForgeMenuItem { Text = "New category...", Tip = "Make your own category for mods", Run = delegate { Go(ForgeLink.Mods); window.Open(new ForgeLink { Page = ForgeLink.NewCategory }); } });
            int toOn = Mods.CountToSwitch(true, GameRuns), toOff = Mods.CountToSwitch(false, GameRuns);
            list.Add(new ForgeMenuItem { Text = "Enable all mods", Enabled = toOn > 0, Run = Mods.EnableAll,
                Tip = (toOn > 0 ? "Turn on " + toOn + (toOn == 1 ? " mod" : " mods") : "Nothing to turn on") + (Mods.AnyStaysOff ? ". Mods that are off by default stay off" : "") });
            list.Add(new ForgeMenuItem { Text = "Disable all mods", Enabled = toOff > 0, Run = Mods.DisableAll, Tip = toOff > 0 ? "Turn off " + toOff + (toOff == 1 ? " mod" : " mods") : "Nothing to turn off" });
            list.Add(new ForgeMenuItem { Text = "Reset all mods...", Enabled = ready, Run = Settings.ResetAllMods, Tip = "Put the settings of every mod back to default. Asks first" });
            list.Add(new ForgeMenuItem { Text = "Refresh list", Tip = "Look at the game folder again", Run = delegate { Mods.Refresh(); window.Say("Library refreshed.", null); } });
            list.Add(ForgeMenuItem.Line());
            list.Add(new ForgeMenuItem { Text = vanilla ? "Restore Mods" : "Launch Vanilla", Tone = vanilla ? Tone.Warn : Tone.Normal, Enabled = ready, Run = FlipVanilla,
                Tip = vanilla ? "Return sidelined mod loader files with SHA256 verification" : "Sideline the mod loader safely for a clean vanilla run (reversible with 1 click)" });
            list.Add(new ForgeMenuItem { Text = Updates.MenuText, Tone = Updates.MenuTone, Enabled = !Updates.Checking, Run = Updates.RunMenu, Tip = "Check GitHub for the latest Nioh 3 Mod Forge & Engine release" });
            if (Mods.MenuKeyText != null) list.Add(new ForgeMenuItem { Text = "In-game menu:", Value = Mods.MenuKeyText, Tip = Mods.MenuKeyTip, Run = ShowMenuKey });
            list.Add(ForgeMenuItem.Line());
            bool fix = Session.Prefs.AutoFixLoader, sound = Session.Prefs.SoundEnabled;
            list.Add(new ForgeMenuItem { Text = "Auto-fix ASI / dinput8: " + (fix ? "On" : "Off"), Tone = fix ? Tone.Normal : Tone.Dim, StaysOpen = true, Run = delegate { SetAutoFix(!fix); },
                Tip = "On (recommended): automatically converts standalone dinput8.dll proxy mods into .asi and resolves loader clashes without overwriting dinput8.dll" });
            list.Add(new ForgeMenuItem { Text = "Sound: " + (sound ? "On" : "Off"), Tone = sound ? Tone.Normal : Tone.Dim, StaysOpen = true, Tip = "Toggle UI sound effects", Run = delegate { SetSound(!sound); } });
            list.Add(ForgeMenuItem.Line());
            list.Add(new ForgeMenuItem { Text = "Choose game folder...", Tip = "Pick the folder that has Nioh3.exe", Run = ChooseGameFolder });
            list.Add(new ForgeMenuItem { Text = "Open game folder", Enabled = ready, Detail = ready ? Session.Root : "No Nioh 3 folder selected — click Choose folder", DetailTone = ready ? Tone.Normal : Tone.Warn,
                Tip = ready ? "Connected to " + Session.Root + " (click to open in " + (ForgePath.Windows ? "Explorer" : "your file manager") + ")" : "Click Choose folder and select the folder containing Nioh3.exe",
                Run = delegate { if (Session.Ready && Directory.Exists(Session.Root)) Follow(new ForgeLink { Page = ForgeLink.Folder, Target = Session.Root }); } });
            list.Add(new ForgeMenuItem { Text = "Report issue", Tip = "Build a scrubbed Support Zip and open an issue report", Run = delegate { ShowReport(null, "header Report issue button"); } });
            list.Add(new ForgeMenuItem { Text = "Source", Tip = "View open-source repository on GitHub", Run = delegate { Follow(new ForgeLink { Page = ForgeLink.Web, Target = "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge" }); } });
            list.Add(ForgeMenuItem.Line());
            list.Add(new ForgeMenuItem { Text = "Uninstall...", Tip = "Remove our mods from the game folder", Run = delegate { GoTo(ForgeLink.Uninstall); } });
            return list;
        }

        static string Shown(ForgeMenuItem i) { return string.Join("\u001f", i.Text, i.Tip, i.Value, i.Detail, i.Tone, i.DetailTone, i.Enabled); }

        // ---- what is on screen

        void Draw() {
            foreach (var page in Pages) {
                page.Selected = page.Id == Page;
                if (page.Id == ForgeLink.Hotkeys) {
                    int clashes = Session.Keybinds != null ? Session.Keybinds.Conflicts.Count : 0;
                    page.Badge = clashes > 0 ? clashes.ToString() : null;
                    page.BadgeTip = clashes > 0 ? clashes + (clashes == 1 ? " active shortcut conflict" : " active shortcut conflicts") : null;
                }
                page.Settle();
            }
            UninstallEntry.Selected = Page == ForgeLink.Uninstall;
            UninstallEntry.Settle();
            var s = lastLaunch;
            bool said = s != null && !string.IsNullOrEmpty(s.Summary);
            LastLaunchText = said ? LaunchTracker.Short(s).Replace("Last launch: ", "") : null;
            LastLaunchTone = said && (s.Failed.Count > 0 || s.Crashes.Count > 0 || s.Status == "no-loader-log" || s.Status == "incomplete") ? Tone.Warn : Tone.Normal;
            var menu = BuildMenu();
            string shown = string.Join("\n", menu.Select(Shown).ToArray());
            if (shown != menuShown) { menuShown = shown; Menu = menu; }
            RaiseIfChanged(Page, menuShown, CanInstall, CanLaunch, LaunchText, LaunchTip, ClashText, LastLaunchText, LastLaunchTone, versionRoot, gameStamp, ActiveText, GameText,
                Crash == null ? null : Crash.Title + Crash.Detail, Updates.BannerState);
        }
    }

    // A version of the game Mod Forge knows, or the player's own one.
    public sealed class GameVersion {
        public string Name { get; private set; }
        public bool Mine { get; private set; }
        public bool Supported { get; private set; }
        public string Tip { get; private set; }
        public bool Good { get { return Mine && Supported; } }
        public string Text { get { return (Good ? "\u2713 " : "") + Name + (Mine ? "  \u00B7  your game" : ""); } }
        internal GameVersion(string name, bool mine, bool supported, string tip) { Name = name; Mine = mine; Supported = supported; Tip = tip; }
    }

    // What is said over the page after a crash of Mod Forge.
    public sealed class CrashNote {
        public string Title { get; private set; }
        public string Detail { get; private set; }

        internal static CrashNote Of(CrashRecord rec, bool before) {
            string type = string.IsNullOrEmpty(rec.ExceptionType) ? "Error" : rec.ExceptionType.Split('.').Last();
            return new CrashNote {
                Title = before ? "Mod Forge recovered from a crash (" + rec.TimestampUtc + " UTC)" : "Mod Forge caught an error — crash report saved",
                Detail = type + ": " + (rec.Message ?? "") + (string.IsNullOrEmpty(rec.CrashLogPath) ? "" : " · Saved to " + ForgePath.Name(rec.CrashLogPath))
            };
        }
    }
}
