using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Updates of the mods and of Mod Forge itself: looking for them, the banner over a page, the lines on the Tools page, and installing.
    public sealed class ForgeUpdates : ForgePage {
        const string ModReleases = "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/latest", AppReleases = "https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases";

        readonly IForgeWindow window;
        readonly Action refresh;       // all pages: the files of the mods are other ones now
        UpdateInfo mods, app;
        UpdateInfo newest;             // the mods, found without a game folder: there is no installed version to compare with
        string failure;                // why Mod Forge did not update itself: said in the banner until the player closes it
        string staged;                 // the downloaded new Mod Forge, waiting for a restart
        bool dismissed, installing, downloading;
        int[] gamePids = new int[0];   // the game that is in the way of an update
        Action resume;

        internal Action Closing;         // before this window closes for an update

        readonly Action<Action> worker;  // runs slow work beside the window's thread

        // A program that is not Mod Forge's own file (SelfUpdate.CanReplace) opens the web page of the release instead.
        public bool ReplacesItself { get; set; }

        internal string Program { get { return program; } set { program = value; ReplacesItself = SelfUpdate.CanReplace(value); } }
        string program = ForgePlatform.ExePath();  // this Mod Forge

        internal ForgeUpdates(ForgeSession session, IForgeWindow window, Action refresh, Action<Action> worker) : base(session, window) {
            this.worker = worker;
            this.window = window;
            this.refresh = refresh;
            ReplacesItself = SelfUpdate.CanReplace(program);
            session.Opened += delegate { Compare(newest ?? mods); Draw(); };
            Draw();
        }

        // What was found, with the version in the game folder that is open now.
        void Compare(UpdateInfo found) {
            mods = Session.Root == null ? null : found;
            newest = Session.Root == null ? found : null;
            if (mods == null) return;
            mods.InstalledVersion = UpdateChecker.DetectInstalledVersion(Session.Root);
            mods.UpdateAvailable = UpdateChecker.CompareSemver(mods.LatestVersion, mods.InstalledVersion) > 0;
        }

        static bool Up(UpdateInfo info) { return info != null && info.UpdateAvailable; }
        string ModVersion { get { return mods != null ? mods.InstalledVersion : UpdateChecker.DetectInstalledVersion(Session.Root); } }
        string AppVersion { get { return app != null ? app.InstalledVersion : UpdateChecker.DetectInstalledForgeVersion(); } }
        bool HasUpdater { get { return ForgePath.Windows && Session.Root != null && UpdaterRun.UpdaterPath(Session.Root) != null; } }
        bool CanReplace { get { return ReplacesItself && app != null && !string.IsNullOrEmpty(app.AppAssetUrl); } }

        // ---- what is on screen

        public bool Checking { get; private set; }
        public UpdateNote Banner { get; private set; }    // null: nothing to say, or closed by the player
        public string MenuText { get; private set; }
        public Tone MenuTone { get { return Up(mods) || Up(app) ? Tone.Accent : Tone.Normal; } }
        public UpdateLine ModLine { get; private set; }   // the two lines on the Tools page
        public UpdateLine AppLine { get; private set; }
        public string BlockedText { get; private set; }   // the game is in the way of the update; null: it is not
        public bool CanEndGame { get { return gamePids.Length > 0; } }
        public string EndGameTip { get { return CanEndGame ? "End Nioh 3 (" + LiveBridge.DescribePids(gamePids) + ") so the update can continue" : null; } }

        internal string BannerState { get { return Banner == null ? null : string.Join("\u001f", Banner.Title, Banner.Reason, Banner.ActionText, Banner.SecondTitle, Banner.SecondActionText, Banner.CanRun, string.Join("\n", Banner.Changes.ToArray())); } }

        void Draw() {
            bool modUp = Up(mods), appUp = Up(app), ready = !string.IsNullOrEmpty(staged), game = Session.Root != null;
            string installedMods = game ? ModVersion : null, installedApp = AppVersion;
            MenuText = Checking ? "Checking..." : modUp && appUp ? "2 Updates" : modUp ? "Update v" + mods.LatestVersion : appUp ? "Update Forge v" + app.LatestVersion : "Check updates";
            ModLine = new UpdateLine {
                Text = !game ? "Choose the game folder to see the installed version." + (newest != null ? "  Newest: v" + newest.LatestVersion : "") : modUp ? "Update available: v" + mods.LatestVersion + "  (installed: v" + installedMods + ") — preserves your INI settings." : "Installed: v" + installedMods + (mods != null ? "  ·  Up to date" : ""),
                Tone = modUp ? Tone.Warn : Tone.Dim, ButtonText = !modUp ? CheckText : installing ? "Updating..." : "Update mods (v" + mods.LatestVersion + ")", CanRun = modUp ? !installing : !Checking,
                Run = modUp ? (Action)UpdateMods : CheckMods, ButtonName = modUp ? null : "Check the Mod Suite for updates"
            };
            AppLine = new UpdateLine {
                Text = appUp ? "Update available: v" + app.LatestVersion + "  (installed: v" + installedApp + ")" + (ready ? " — downloaded & ready to restart" : "") : "Installed: v" + installedApp + (app != null ? "  ·  Up to date" : ""),
                Tone = appUp ? Tone.Warn : Tone.Dim, ButtonText = !appUp ? CheckText : downloading ? "Downloading..." : ready ? "Restart & update Forge" : "Update Forge (v" + app.LatestVersion + ")", CanRun = appUp ? !downloading : !Checking,
                Run = appUp ? (Action)UpdateApp : CheckApp, ButtonName = appUp ? null : "Check Mod Forge for updates"
            };
            Banner = null;
            if (failure != null) Banner = new UpdateNote { Title = "Mod Forge was not updated", Reason = failure, ActionText = "Open Release", CanRun = true, Changes = new List<string>() };
            else if ((modUp || appUp) && !dismissed) {
                var first = modUp ? mods : app;
                Banner = new UpdateNote {
                    Title = (modUp ? "Mod Suite" : "Mod Forge") + " update available: v" + first.LatestVersion + "  (installed: v" + first.InstalledVersion + ")",
                    ActionText = modUp ? (installing ? "Updating..." : HasUpdater ? "Run Updater" : !string.IsNullOrEmpty(mods.ModZipAssetUrl) ? "Update Mods" : "Open Release")
                        : downloading ? "Downloading..." : ready ? "Restart & Update" : CanReplace ? "Update Forge" : "Open Release",
                    CanRun = modUp ? !installing : !downloading,
                    Changes = first.Highlights.Count > 0 ? first.Highlights.ToList() : new List<string> { "See the release page for full details." }
                };
                if (modUp && appUp) {
                    Banner.SecondTitle = "Mod Forge app update also available: v" + app.LatestVersion + "  (installed: v" + app.InstalledVersion + ")";
                    Banner.SecondActionText = downloading ? "Downloading..." : ready ? "Restart & Update Forge" : CanReplace ? "Update Forge" : "Open Release";
                    Banner.CanRunSecond = !downloading;
                }
            }
            Tell();
        }

        // ---- looking for them. Channel: mods, forge or both.

        const string CheckText = "Check";
        void CheckMods() { Check(true, "mods"); }
        void CheckApp() { Check(true, "forge"); }

        public void Check(bool asked, string channel) {
            if (Checking) return;
            if (asked) {
                Checking = true;
                Play(ForgeSound.Tab);
                window.Say(channel == "mods" ? "Checking GitHub for Mod Suite updates..." : channel == "forge" ? "Checking GitHub for Nioh 3 Mod Forge updates..."
                    : "Checking GitHub for Mod Suite & Mod Forge updates...", null);
                Draw();
            }
            Checking = true;
            string root = Session.Root;
            worker(delegate {
                DualUpdateStatus found = null;
                try {
                    found = channel == "mods" ? new DualUpdateStatus { ModUpdate = UpdateChecker.CheckModUpdates(root) }
                        : channel == "forge" ? new DualUpdateStatus { ForgeUpdate = UpdateChecker.CheckForgeUpdates() } : UpdateChecker.CheckBoth(root);
                } catch { }
                window.Post(delegate {
                    Checking = false;
                    if (asked) dismissed = false;
                    bool other = Session.Root != root;
                    Apply(found, asked && !other, channel);
                    if (!other) return;
                    Compare(mods);  // another game folder was opened meanwhile
                    Draw();
                    if (asked) TellResult(channel);
                });
            });
        }

        // The result of a check.
        internal void Apply(DualUpdateStatus found, bool asked, string channel) {
            if (found != null && channel != "forge") {
                if (Session.Root == null) Compare(found.ModUpdate);
                else mods = found.ModUpdate;
            }
            if (found != null && channel != "mods") app = found.ForgeUpdate;
            Draw();
            if (asked) TellResult(channel);
            else Try(StartByItself);
        }

        void TellResult(string channel) {
            bool aboutMods = channel != "forge", aboutApp = channel != "mods";
            if (!(aboutMods && (mods ?? newest) != null) && !(aboutApp && app != null)) {
                Play(ForgeSound.Warn);
                window.Say("Could not reach GitHub releases — check your internet connection.", null);
                return;
            }
            bool modUp = Up(mods), appUp = Up(app);
            Play(modUp && aboutMods || appUp && aboutApp || modUp && appUp ? ForgeSound.ForgeImport : ForgeSound.ToggleOn);
            window.Say(modUp && appUp ? "Updates available: Mod Suite v" + mods.LatestVersion + " & Mod Forge v" + app.LatestVersion + "."
                : modUp && aboutMods ? "Mod Suite update available: v" + mods.LatestVersion + " (installed: v" + mods.InstalledVersion + ")."
                : appUp && aboutApp ? "Nioh 3 Mod Forge update available: v" + app.LatestVersion + " (installed: v" + app.InstalledVersion + ")."
                : aboutMods && Session.Root == null ? (aboutApp && app != null ? "Nioh 3 Mod Forge is up to date (v" + AppVersion + "). " : "")
                    + (newest != null ? "The newest Mod Suite is v" + newest.LatestVersion + ". " : "") + "Choose the game folder to see if the mods are up to date."
                : channel == "mods" ? "Mod Suite is up to date (v" + ModVersion + ")."
                : channel == "forge" ? "Nioh 3 Mod Forge is up to date (v" + AppVersion + ")."
                : "Everything is up to date — Mod Suite v" + ModVersion + ", Mod Forge v" + AppVersion + ".", null);
        }

        // At the start, when the player wants that: download the new Mod Forge, and run the updater of the mods once per version.
        void StartByItself() {
            if (ForgeAudio.HeadlessSilent || !Session.Prefs.AutoUpdateOnStartup || LiveBridge.IsGameRunning()) return;
            if (Up(app) && CanReplace && string.IsNullOrEmpty(staged)) Download(false);
            if (!Up(mods) || string.Equals(Session.Prefs.LastAutoUpdateTag, mods.LatestVersion, StringComparison.OrdinalIgnoreCase)) return;
            RememberTag();
            if (!HasUpdater) return;
            try { RunUpdater("AUTO_UPDATE_LAUNCH", "Mod v" + mods.LatestVersion + " via Nioh3Updater.exe"); }
            catch (Exception error) { Record("MOD_UPDATE_RESULT", "Nioh3Updater.exe was not started: " + error.Message); }
        }

        void RememberTag() {
            Session.Prefs.LastAutoUpdateTag = mods.LatestVersion;  // the check after the run must not start it again
            Session.Prefs.Save(Session.SettingsPath);
        }

        // ---- the buttons

        // The line in the More menu.
        public void RunMenu() {
            if (Up(mods) && Up(app)) {
                dismissed = false;
                Draw();
                window.Open(new ForgeLink { Page = ForgeLink.Tools });
                window.Say("Both Mod Suite and Mod Forge updates are available — choose which to install.", null);
            } else if (Up(mods)) UpdateMods();
            else if (Up(app)) UpdateApp();
            else Check(true, "both");
        }

        public void RunBanner() {
            if (failure != null) OpenAppPage();
            else if (Up(mods)) UpdateMods();
            else UpdateApp();
        }
        public void RunSecond() { UpdateApp(); }
        public void Dismiss() {
            if (failure == null) dismissed = true;
            failure = null;  // an update that is there is shown again
            Draw();
        }

        public void UpdateMods() { Try(UpdateModsNow); }
        void UpdateModsNow() {
            if (installing) return;
            Play(ForgeSound.ForgeImport);
            if (LiveBridge.IsGameRunning()) {
                Play(ForgeSound.Warn);
                Block(UpdateMods);
                return;
            }
            Unblock();
            if (HasUpdater) { RunUpdater("MOD_UPDATE_LAUNCH", "Nioh3Updater.exe"); return; }
            if (Session.Ready && mods != null && !string.IsNullOrEmpty(mods.ModZipAssetUrl)) { InstallZip(); return; }
            OpenPage(mods != null && !string.IsNullOrEmpty(mods.ReleaseUrl) ? mods.ReleaseUrl : ModReleases, "Opened Mod Suite release page.");
        }

        void OpenPage(string address, string text) {
            worker(delegate {
                string wrong = ForgeFolders.OpenWith(address);
                window.Post(delegate { window.Say(wrong ?? text, null); });
            });
        }

        void InstallZip() {
            string root = Session.Root, url = mods.ModZipAssetUrl, version = mods.LatestVersion;
            installing = true;
            Draw();
            window.Say("Downloading & installing Mod Suite v" + version + " (your INI settings will be preserved)...", null);
            worker(delegate {
                ModUpdateInstallResult done = null;
                string error = null;
                try { done = UpdateChecker.DownloadAndInstallModZip(root, url, version); } catch (Exception e) { error = e.Message; }
                window.Post(delegate {
                    installing = false;
                    if (done == null) {
                        Play(ForgeSound.Warn);
                        Draw();
                        window.Say("Mod update failed: " + (error ?? "unknown error") + ".", null);
                        return;
                    }
                    if (mods != null) { mods.InstalledVersion = version; mods.UpdateAvailable = false; }
                    ActivityLog.Record(root, "MOD_UPDATE_INSTALLED", done.Message);
                    Play(ForgeSound.Resolve);
                    refresh();
                    Draw();
                    window.Say(done.Message, null);
                });
            });
        }

        // Nioh3Updater.exe replaces Nioh3ModForge.exe too, which Windows refuses while it runs. So a Mod Forge in the game folder closes
        // first and is opened again with --after-update; from anywhere else it waits for the updater. How it went goes to the activity log.
        void RunUpdater(string action, string detail) {
            string root = Session.Root, exe = program, latest = mods != null ? mods.LatestVersion : null;
            if (!string.IsNullOrEmpty(latest) && !string.Equals(Session.Prefs.LastAutoUpdateTag, latest, StringComparison.OrdinalIgnoreCase)) RememberTag();
            Record(action, detail);
            if (UpdaterRun.RunsFromGameFolder(exe, root)) {
                Record("MOD_UPDATE_RELAUNCH", "Mod Forge closes while Nioh3Updater.exe runs, then reopens");
                if (UpdaterRun.StartForRelaunch(root, exe)) Leave();
                return;
            }
            UpdaterRun.RunAndWait(root, outcome => window.Post(delegate { UpdaterEnded(root, outcome, latest); }));
            window.Say("Launched Nioh3Updater.exe to update your mod suite.", null);
        }

        internal void UpdaterEnded(string root, UpdaterOutcome outcome, string latest) {
            string text = UpdaterRun.Describe(outcome, latest);
            ActivityLog.Record(root, "MOD_UPDATE_RESULT", text);
            Play(outcome != null && outcome.Ok ? ForgeSound.Resolve : ForgeSound.Warn);
            if (Session.Ready && string.Equals(Session.Root, root, StringComparison.OrdinalIgnoreCase)) refresh();
            window.Say(text, null);
            if (!ForgeAudio.HeadlessSilent) Check(false, "both");
        }

        // Opened again by the updater's script: --after-update <when it started, in ticks>.
        public void AfterRelaunch(string root, long since) {
            if (string.IsNullOrEmpty(root)) root = Session.Root;
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return;
            UpdaterEnded(root, UpdaterRun.Read(root, since, int.MinValue), null);
        }

        public void UpdateApp() {
            Try(delegate {
                if (downloading) return;
                Play(ForgeSound.ForgeImport);
                if (!string.IsNullOrEmpty(staged) && File.Exists(staged)) { Swap(); return; }
                if (CanReplace) { Download(true); return; }
                OpenAppPage();
            });
        }

        void OpenAppPage() { OpenPage(app != null && !string.IsNullOrEmpty(app.ReleaseUrl) ? app.ReleaseUrl : AppReleases, "Opened Mod Forge release page."); }

        void Failed(string why) {
            failure = why;
            Record("SELF_UPDATE_FAILED", why);
            Play(ForgeSound.Warn);
            Draw();
            window.Say(why, null);
        }

        // Closes this window only when the new Mod Forge runs and waits for that.
        void Swap() {
            string exe = program, root = Session.Root, settings = Session.SettingsPath;
            downloading = true;
            Draw();
            window.Say("Starting the new Mod Forge...", null);
            worker(delegate {
                string wrong = SelfUpdate.Begin(exe, root, settings, true);
                window.Post(delegate {
                    downloading = false;
                    if (wrong == null) { Leave(); return; }
                    staged = null;  // the next click downloads it again
                    Failed(wrong);
                });
            });
        }

        // For an update, which waits until this program has ended.
        public void Leave() {
            if (Closing != null) Closing();
            window.Close();
        }

        // This window works: an update that opened it is complete, or it failed and this is the version from before.
        internal void WindowWorks() {
            string wrong = SelfUpdate.Started(program, worker);
            if (wrong != null) Failed(wrong);
        }

        void Download(bool restart) {
            var update = app;
            string version = app.LatestVersion, exe = program;
            downloading = true;
            failure = null;
            Draw();
            worker(delegate {
                string file = null, error = null;
                try { file = SelfUpdate.Download(update, exe); } catch (Exception e) { error = e.Message; }
                window.Post(delegate {
                    downloading = false;
                    if (string.IsNullOrEmpty(file)) {
                        string text = "Forge download failed: " + (error ?? "unknown error").TrimEnd('.') + ".";
                        if (restart) { Failed(text); return; }
                        Play(ForgeSound.Warn);
                        Draw();
                        window.Say(text, null);
                        return;
                    }
                    staged = file;
                    Play(ForgeSound.ForgeImport);
                    Record("SELF_UPDATE_STAGED", "Forge v" + version);
                    Draw();
                    if (restart) Swap();
                    else window.Say("Downloaded Nioh 3 Mod Forge v" + version + " — click Restart & Update Forge when ready.", null);
                });
            });
        }

        // ---- the game is running, and that is in the way

        void Block(Action then) {
            gamePids = LiveBridge.GetGamePids();
            resume = then;
            BlockedText = LiveBridge.RunningBlockMessage("updating mod files") + (CanEndGame ? " If the game is closed or stuck, use End Nioh 3." : "");
            Draw();
            window.Say(BlockedText, null);
        }

        void Unblock() {
            gamePids = new int[0];
            resume = null;
            BlockedText = null;
            Draw();
        }

        public void DismissBlocked() { Unblock(); }  // the player does not want to end the game now

        internal void GameChanged(bool runs) { if (!runs && BlockedText != null) Unblock(); }

        // Only ends the game the player was told about, and asks first. Then the update goes on.
        public void EndGame() {
            Try(delegate {
                int[] pids = LiveBridge.GetGamePids().Where(p => gamePids.Contains(p)).ToArray();
                var then = resume;
                if (pids.Length == 0) {
                    Unblock();
                    if (LiveBridge.IsGameRunning()) window.Say("Nioh 3 changed while you were deciding. Try again.", null);
                    else if (then != null) then();
                    return;
                }
                string who = LiveBridge.DescribePids(pids);
                window.Ask(new ForgeQuestion { Title = "End Nioh 3?", Yes = "End Nioh 3", Tone = Tone.Danger,
                    Text = "Mod Forge still sees Nioh 3 running (" + who + ").\n\nEnd Nioh 3 now? Unsaved progress in the game is lost." },
                    delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) EndNow(pids, who, then); });
            });
        }

        void EndNow(int[] pids, string who, Action then) {
            Record("END_GAME", who);
            worker(delegate {
                int[] left = pids;
                bool runs = true;
                try { left = LiveBridge.EndGame(pids, 5000, Session.Root); runs = LiveBridge.IsGameRunning(); } catch { }
                window.Post(delegate {
                    if (left.Length > 0 || runs) {
                        Play(ForgeSound.Warn);
                        Block(then);
                        if (left.Length > 0) window.Say(LiveBridge.DidNotEnd(left), null);
                        return;
                    }
                    Unblock();
                    window.Say("Ended Nioh 3 (" + who + ").", null);
                    if (then != null) then();
                });
            });
        }
    }

    // What is said over the page when there is an update.
    public sealed class UpdateNote {
        public string Title { get; internal set; }
        public string Reason { get; internal set; }            // under the title: why an update failed; null: it is an offer. Changes is empty then
        public string ActionText { get; internal set; }
        public bool CanRun { get; internal set; }
        public IList<string> Changes { get; internal set; }
        public string SecondTitle { get; internal set; }       // Mod Forge itself too; null: only one update
        public string SecondActionText { get; internal set; }
        public bool CanRunSecond { get; internal set; }
    }

    public sealed class UpdateLine {
        public string Text { get; internal set; }
        public Tone Tone { get; internal set; }
        public string ButtonText { get; internal set; }  // "Check", or the update that is there
        public string ButtonName { get { return name ?? ButtonText; } internal set { name = value; } }  // read aloud: which one is checked
        public bool CanRun { get; internal set; }
        public Action Run { get; internal set; }
        string name;
    }
}
