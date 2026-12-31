using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // The Tools page: updates (ForgeShell.Updates has them), how the game is started, choices, profiles, the health check, support.
    public sealed class ToolsPage : ForgePage {
        readonly ForgeShell shell;
        readonly IForgeWindow window;
        readonly Action<Action> worker;
        bool capturing, zipping, checking;
        int healthAsked;

        internal ToolsPage(ForgeShell shell, IForgeWindow window, Action<Action> worker) : base(shell.Session, window) {
            this.shell = shell;
            this.window = window;
            this.worker = worker;
            Launch = new LaunchWithForm(this, shell.LaunchWith, window);
            var prefs = Session.Prefs;
            Switches = new[] {
                new ForgeSwitch("AutoFix", "Auto-fix ASI loader & dinput8.dll conflicts", "Automatically converts standalone dinput8.dll proxy mods and resolves ReShade / loader clashes", () => prefs.AutoFixLoader, shell.SetAutoFix),
                new ForgeSwitch("Sound", "UI sound effects", "Subtle audio feedback when toggling mods, resolving hotkeys, or launching", () => prefs.SoundEnabled, shell.SetSound),
                new ForgeSwitch("LaunchWithGame", "Check for updates when launching Nioh 3", "Checks for mod and Mod Forge updates when Nioh 3 starts and offers Update & Relaunch", ChecksWithGame, SetLaunchWithGame),
                new ForgeSwitch("AutoUpdate", "Check for updates on startup", "Checks GitHub releases automatically when you open Nioh 3 Mod Forge", () => prefs.AutoUpdateOnStartup, SetAutoUpdate),
                new ForgeSwitch("AskBeforeGame", "Ask about updates before the game starts", "Only when Steam starts Nioh 3 through Mod Forge (the launch option below). Off: the game starts right away", () => prefs.AsksBeforeGame, SetAskBeforeGame),
                new ForgeSwitch("Diagnostics", "Share crash and bug data", "The same switch as Share data in the game's mod menu. On: crashes of the game report themselves, publicly on GitHub", () => ShareChoice.On(Session.Root), SetShareData)
            };
            Profiles = new List<ProfileRow>();
            Health = new List<HealthRow>();
            NewProfileName = "";
            HealthText = NoGame;
            HealthTone = Tone.Dim;
        }

        public LaunchWithForm Launch { get; private set; }
        public IList<ForgeSwitch> Switches { get; private set; }

        // Reads everything on the page again.
        public void Refresh() {
            DrawSwitches();
            Launch.Draw();
            ReadProfiles();
            CheckHealth();
            Tell();
        }

        // ---- choices

        internal void DrawSwitches() { foreach (var s in Switches) s.Settle(); }

        void Choose(string kind, bool on, string whenOn, string whenOff) {
            Session.Prefs.Save(Session.SettingsPath);
            Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            Record(kind, on ? "ON" : "OFF");
            Host.Say(on ? whenOn : whenOff, null);
            DrawSwitches();
        }

        // On only when both say so: this choice, and the settings of the game's menu, where the player may have set 0.
        bool ChecksWithGame() { return Session.Prefs.LaunchWithGame && (!Session.Ready || LaunchGuard.ReadGameLaunchSetting(Session.Root, true)); }

        void SetLaunchWithGame(bool on) {
            Session.Prefs.LaunchWithGame = on;
            if (Session.Ready) LaunchGuard.SetGameLaunchSetting(Session.Root, on);
            Choose("PREF_LAUNCH_WITH_GAME", on, "Launch with Nioh 3 is On — launching Nioh 3 will automatically check for mod & Mod Forge updates.",
                "Launch with Nioh 3 is Off — launching Nioh 3 will not open Mod Forge or check for updates.");
        }

        void SetAutoUpdate(bool on) {
            Session.Prefs.AutoUpdateOnStartup = on;
            Choose("PREF_AUTOUPDATE", on, "Auto-update on startup is On — Mod Forge will check & apply new releases automatically.",
                "Auto-update on startup is Off — use Check updates in the header whenever you want to update.");
        }

        void SetAskBeforeGame(bool on) {
            Session.Prefs.AskBeforeGame = on;
            Choose("PREF_ASK_BEFORE_GAME", on, "Before Steam starts the game, Mod Forge looks for updates and asks when there is one.", "The game starts right away, without a look for updates.");
        }

        void SetShareData(bool on) {
            if (!ShareChoice.Set(Session.Root, on)) {
                Host.Say(!Session.Ready ? "Choose the game folder first." : ReportSender.ReportsIni(Session.Root) == null ? "The Reports tool is not installed: nothing is sent." : "Not changed: " + Path.GetFileName(ReportSender.ReportsIni(Session.Root)) + " could not be written.", null);
                DrawSwitches();
                return;
            }
            Choose("PREF_DATA_SHARING", on, "Share data is On, here and in the game: crashes report themselves.", "Share data is Off, here and in the game: nothing is sent by itself.");
        }

        public void CopySteamOption() {
            Try(delegate {
                window.Copy(LaunchGuard.BuildSteamLaunchOption(ForgePlatform.ExePath()), delegate(string wrong) {
                    if (wrong != null) { Host.Say("Could not copy the launch option: " + wrong, null); return; }
                    Play(ForgeSound.ForgeImport);
                    Host.Say("Copied Steam Launch Option! Paste into Steam → Nioh 3 → Properties → Launch Options.", null);
                });
            });
        }

        // ---- profiles

        public IList<ProfileRow> Profiles { get; private set; }
        public string NewProfileName { get; set; }       // the box beside "Save current"
        public int NameLength { get { return 48; } }
        public int DescriptionLength { get { return 240; } }
        public bool CanUseProfiles { get { return Session.Ready; } }
        public bool CanRestoreProfiles { get; private set; }  // a preset was changed or deleted

        void ReadProfiles() {
            var old = Profiles;
            var now = new List<ProfileRow>();
            foreach (var p in ProfileStore.ListAll(Session.Root)) {
                var row = old.FirstOrDefault(r => string.Equals(r.Id, p.Id, StringComparison.OrdinalIgnoreCase)) ?? new ProfileRow(this);
                row.Fill(p, Session.Ready);
                now.Add(row);
            }
            Profiles = Keep(old, now);
            CanRestoreProfiles = Session.Ready && ProfileStore.HasCustomizedBuiltIns(Session.Root);
        }

        void DrawProfiles() { ReadProfiles(); Tell(); }

        // Everything a click on a profile does: nothing without a game folder, and the list is read again after it.
        void WithProfiles(Action action) {
            if (!Session.Ready) return;
            Try(action);
            Try(DrawProfiles);
        }

        public void SaveProfile() {
            WithProfiles(delegate {
                string name = (NewProfileName ?? "").Trim();
                var made = ProfileStore.SnapshotCurrent(name.Length == 0 ? "My Setup" : name, Session.Library, Session.Settings);
                ProfileStore.SaveCustom(Session.Root, made);
                Record("PROFILE_SAVE", made.Name);
                NewProfileName = "";
                Host.Say("Saved custom profile \"" + made.Name + "\".", null);
            });
        }

        static readonly string[] Json = { "json" };
        const string ProfileType = "Nioh 3 Mod Forge Profile";

        public void ImportProfile() {
            window.PickFiles(new ForgeFileQuestion { Title = "Import a profile", TypeName = ProfileType, Types = Json }, delegate(IList<string> files) {
                if (files == null || files.Count == 0) return;
                WithProfiles(delegate {
                    var got = ProfileStore.ImportFromFile(Session.Root, files[0]);
                    Record("PROFILE_IMPORT", got.Name);
                    Host.Say("Imported custom profile \"" + got.Name + "\".", null);
                });
            });
        }

        public void RestoreProfiles() {
            WithProfiles(delegate {
                ProfileStore.RestoreBuiltIns(Session.Root);
                CloseEditors(null);
                Play(ForgeSound.ToggleOn);
                Record("PROFILE_RESTORE_DEFAULTS", "Restored built-in presets");
                Host.Say("Restored all default presets.", null);
            });
        }

        internal void CloseEditors(ProfileRow except) { foreach (var row in Profiles) if (row != except) row.CancelEdit(); }

        internal void Apply(ModProfile profile) {
            if (!Session.Ready) return;
            Try(delegate {
                if (!ProfileStore.Overwrites(profile, Session.Library, Session.Settings)) { ApplyNow(profile); return; }
                Host.Ask(new ForgeQuestion { Title = "Apply profile", Yes = "Apply",
                    Text = "Apply \"" + profile.Name + "\"?\n\nIt changes mods or settings of yours that are not saved in any profile. To keep them, cancel and save them as a profile first." },
                    delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) ApplyNow(profile); });
            });
        }

        void ApplyNow(ModProfile profile) {
            if (!Session.Ready) return;
            Try(delegate {
                try {
                    var done = ProfileStore.Apply(profile, Session.Library, Session.Settings);
                    Play(ForgeSound.Resolve);
                    Record("PROFILE_APPLY", done.Message);
                    Host.Say(done.Message, null);
                } finally { shell.Refresh(); }  // this page too
            });
        }

        internal void Export(ModProfile profile) {
            window.PickSave(new ForgeSaveQuestion { Title = "Export a profile", Name = ForgePath.SafeName(profile.Name) + ".json", TypeName = ProfileType, Type = "json" }, delegate(string file) {
                if (file == null) return;
                Try(delegate {
                    ProfileStore.ExportToFile(profile, file);
                    Play(ForgeSound.Tab);
                    Host.Say("Exported profile \"" + profile.Name + "\".", null);
                });
            });
        }

        // A preset only hides, and Restore defaults brings it back. What the player made or changed is gone, so that is asked.
        internal void Delete(ProfileRow row) {
            if (!Session.Ready) return;
            if (row.Profile.BuiltIn) { DeleteNow(row); return; }
            Host.Ask(new ForgeQuestion { Title = "Delete profile", Yes = "Delete", Tone = Tone.Danger, Text = "Delete the profile \"" + row.Name + "\"?\n\nIt cannot be brought back. Your mods and settings stay as they are." },
                delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) DeleteNow(row); });
        }

        void DeleteNow(ProfileRow row) {
            WithProfiles(delegate {
                var p = row.Profile;
                ProfileStore.DeleteProfile(Session.Root, p);
                row.Editing = false;
                Play(ForgeSound.ToggleOff);
                Record("PROFILE_DELETE", p.Name);
                Host.Say(p.BuiltIn ? "Removed preset \"" + p.Name + "\" (click Restore defaults anytime to bring it back)." : "Deleted profile \"" + p.Name + "\".", null);
            });
        }

        internal void SaveEdit(ProfileRow row) {
            WithProfiles(delegate {
                bool again = row.EditOverwrites;
                var saved = ProfileStore.UpdateProfile(Session.Root, row.Profile, row.EditName, row.EditText, again, Session.Library, Session.Settings);
                row.Editing = false;
                Play(ForgeSound.ForgeImport);
                Record("PROFILE_EDIT", saved.Name + (again ? " (recaptured)" : ""));
                Host.Say("Saved profile \"" + saved.Name + "\"" + (again ? " with current mods & settings." : "."), null);
            });
        }

        // ---- health

        const string NoGame = "Choose the game folder to run health checks or build a support zip.";
        public string HealthText { get; private set; }
        public Tone HealthTone { get; private set; }
        public IList<HealthRow> Health { get; private set; }
        public bool CanCheckHealth { get { return Session.Ready && !checking; } }

        public void CheckAgain() {
            Refresh();
            Host.Say("Health check refreshed.", null);
        }

        // It reads many files, so it runs beside the window's thread. A newer question makes an older answer worthless.
        void CheckHealth() {
            int asked = ++healthAsked;
            var library = Session.Library;
            var keys = Session.Keybinds;
            if (library == null) {
                checking = false;
                ShowHealth(NoGame, Tone.Dim, new List<HealthRow>());
                return;
            }
            checking = true;
            if (Health.Count == 0) HealthText = "Checking...";
            worker(delegate {
                HealthReport report = null;
                string wrong = null;
                try { report = DiagnosticsBundle.RunHealthCheck(library.Root, library, keys); } catch (Exception error) { wrong = error.Message; }
                window.Post(delegate {
                    if (asked != healthAsked) return;
                    checking = false;
                    if (report == null) ShowHealth("The health check did not finish: " + wrong, Tone.Danger, new List<HealthRow>());
                    else ShowHealth("Patch: " + report.DetectedPatch + "  ·  " + Count(report.WarningCount, "warning") + ", " + Count(report.ErrorCount, "error"),
                        report.ErrorCount > 0 ? Tone.Danger : report.WarningCount > 0 ? Tone.Warn : Tone.Dim, report.Items.Select(i => new HealthRow(i)).ToList());
                    Tell();
                });
            });
        }

        static string Count(int n, string what) { return n + " " + what + (n == 1 ? "" : "s"); }

        void ShowHealth(string text, Tone tone, List<HealthRow> rows) {
            HealthText = text;
            HealthTone = tone;
            Health = KeepSame(Health, rows, r => r.Title + "\n" + r.Text + "\n" + r.Tone);
        }

        // ---- support

        public bool CanReport { get { return Session.Ready; } }
        public void Report() { shell.ShowReport(null, "Tools tab Report issue button"); }

        public bool CanMakeZip { get { return Session.Ready && !zipping; } }

        public void MakeSupportZip() {
            if (!CanMakeZip) return;
            zipping = true;
            Tell();
            var library = Session.Library;
            var keys = Session.Keybinds;
            Record("SUPPORT_ZIP", "Creating support bundle");
            worker(delegate {
                BundleResult made = null;
                Exception wrong = null;
                try { made = DiagnosticsBundle.CreateSupportZip(library.Root, library, keys, null); } catch (Exception error) { wrong = error; }
                window.Post(delegate {
                    zipping = false;
                    if (wrong != null) Failed(wrong);
                    else {
                        Host.Say(made.Message, null);
                        shell.Follow(new ForgeLink { Page = ForgeLink.File, Target = made.ZipPath });
                    }
                    Tell();
                });
            });
        }

        public bool CanCapture { get { return Session.Ready && !capturing; } }
        public string CaptureText { get { return capturing ? "Capturing (30s)..." : "Freeze capture (30s)"; } }

        public void Capture() {
            if (!Session.Ready) { Host.Say("Choose the game folder first.", null); return; }
            if (capturing) { Host.Say("Emergency freeze capture is already running.", null); return; }
            Host.AskText(new ForgeTextQuestion { Title = "Emergency boot / freeze capture (30s)", Label = "Optional short note (what happened?):", Yes = "Launch & capture (30s)", MaxLength = 300,
                Why = "Launches Nioh 3 (or attaches if already frozen), monitors for 30 seconds (stopping early on crash or Fatal Error popup), scrubs your Windows username, saves a local backup, and auto-uploads a diagnostic report." },
                delegate(string note) { if (note != null && CanCapture) StartCapture(note); });
        }

        public Action CaptureSecond { get; set; }  // what a second of the capture is; null: a real one. A test does not wait

        void StartCapture(string note) {
            capturing = true;
            var capture = new FreezeCapture(note) { Root = Session.Root, Library = Session.Library, Launch = shell.LaunchWith.Copy(), Say = text => window.Post(delegate { Host.Say(text, null); }) };
            if (CaptureSecond != null) capture.Second = CaptureSecond;
            Host.Say("Emergency Capture started — launching Nioh 3 and monitoring for 30 seconds...", null);
            Tell();
            worker(delegate {
                string text;
                try { text = capture.Run(); } catch (Exception error) { text = "Emergency Capture error: " + error.Message; }
                window.Post(delegate {
                    capturing = false;
                    Play(capture.Sent ? ForgeSound.ForgeImport : ForgeSound.Warn);
                    Host.Say(text, null);
                    Tell();
                });
            });
        }
    }

    // A choice that is on or off.
    public sealed class ForgeSwitch : ViewObject {
        readonly Func<bool> read;
        readonly Action<bool> set;
        internal ForgeSwitch(string id, string title, string text, Func<bool> read, Action<bool> set) { Id = id; Title = title; Text = text; this.read = read; this.set = set; Settle(); }

        public string Id { get; private set; }
        public string Title { get; private set; }
        public string Text { get; private set; }
        public bool On { get { return read(); } }
        public string ButtonText { get { return On ? "On" : "Off"; } }
        public void Flip() { set(!On); }
        internal void Settle() { RaiseIfChanged(On); }
    }

    public sealed class LaunchChoice {
        public LaunchMethod Method { get; internal set; }
        public string Text { get; internal set; }
    }

    // "Launch with". Setting a value saves it: set a text when the player leaves its box.
    public sealed class LaunchWithForm : ViewObject {
        readonly ToolsPage page;
        readonly LaunchSettings now;
        readonly IForgeWindow window;

        internal LaunchWithForm(ToolsPage page, LaunchSettings settings, IForgeWindow window) {
            this.page = page;
            this.window = window;
            now = settings;
            Methods = new[] { LaunchMethod.Steam, LaunchMethod.Direct, LaunchMethod.Custom }.Where(m => ForgePath.Windows || m != LaunchMethod.Direct)
                .Select(m => new LaunchChoice { Method = m, Text = GameLauncher.MethodLabel(m) + (m == LaunchMethod.Steam ? " (default)" : "") }).ToList();
            Draw();
        }

        public IList<LaunchChoice> Methods { get; private set; }
        public int MaxLength { get { return GameLauncher.MaxFieldLength; } }
        public bool ShowDirect { get { return now.Method == LaunchMethod.Direct; } }
        public bool ShowCustom { get { return now.Method == LaunchMethod.Custom; } }
        public string PathLabel { get { return ForgePath.Windows ? "Program (.exe, .bat, .cmd, .lnk or .url)" : "Program or command"; } }
        public string Hint { get { return ForgePath.Windows || !ShowCustom ? null : LinuxLaunch.Hint(now); } }
        public string Text { get; private set; }   // what Launch Nioh 3 does now, or why it cannot
        public Tone Tone { get; private set; }

        public LaunchChoice Selected {
            get { return Methods.FirstOrDefault(m => m.Method == now.Method) ?? Methods[0]; }
            set {
                if (value == null || value.Method == now.Method) return;
                now.Method = value.Method;
                if (Save()) window.Say("Launch Nioh 3 now starts the game with " + GameLauncher.MethodLabel(now.Method) + ".", null);
            }
        }

        public string DirectArgs { get { return now.DirectArgs ?? ""; } set { Set(DirectArgs, value, t => now.DirectArgs = t); } }
        public string CustomPath { get { return now.CustomPath ?? ""; } set { Set(CustomPath, value, t => now.CustomPath = t); } }
        public string CustomArgs { get { return now.CustomArgs ?? ""; } set { Set(CustomArgs, value, t => now.CustomArgs = t); } }
        public string CustomFolder { get { return now.CustomWorkDir ?? ""; } set { Set(CustomFolder, value, t => now.CustomWorkDir = t); } }

        void Set(string old, string text, Action<string> put) {
            text = text ?? "";
            if (text.Length > MaxLength) text = text.Substring(0, MaxLength);
            if (text == old) return;
            put(text);
            Save();
        }

        bool Save() {
            bool saved = true;
            try { now.Save(page.Session.SettingsPath); } catch (Exception error) {
                saved = false;
                window.Say("Could not save Launch with: " + error.Message, null);
            }
            page.Record("PREF_LAUNCH_WITH", GameLauncher.MethodId(now.Method));
            Draw();
            return saved;
        }

        public void PickProgram() {
            window.PickFiles(new ForgeFileQuestion { Title = "Pick the program that starts Nioh 3", TypeName = ForgePath.Windows ? "Programs and shortcuts" : null,
                Types = ForgePath.Windows ? GameLauncher.CustomExtensions.Select(e => e.Substring(1)).ToArray() : null }, delegate(IList<string> files) { if (files != null && files.Count > 0) CustomPath = files[0]; });
        }

        public void PickWorkFolder() {
            window.PickFolder("Working folder for the launch program (optional)", delegate(string folder) { if (!string.IsNullOrEmpty(folder)) CustomFolder = folder; });
        }

        internal void Draw() {
            var plan = GameLauncher.Plan(now, page.Session.Root);
            if (!plan.Ok) { Text = plan.Error; Tone = Tone.Warn; }
            else if (now.Method == LaunchMethod.Steam) { Text = "Launch Nioh 3 asks Steam to start the game (" + GameLauncher.SteamUrl + ")."; Tone = Tone.Dim; }
            else {
                string args = plan.StartInfo.Arguments;
                Text = "Launch Nioh 3 starts " + plan.StartInfo.FileName + (string.IsNullOrEmpty(args) ? "" : " " + args) + (plan.Note == null ? "" : ". " + plan.Note)
                    + (plan.Variables.Count == 0 ? "" : "\nIt sets " + string.Join(" ", plan.Variables.ToArray()));
                Tone = Tone.Good;
            }
            RaiseIfChanged(now.Method, DirectArgs, CustomPath, CustomArgs, CustomFolder, Text, Tone, Hint);
        }
    }

    public sealed class ProfileRow : ViewObject {
        readonly ToolsPage page;
        internal ModProfile Profile;
        bool ready;
        internal ProfileRow(ToolsPage page) { this.page = page; }

        public string Id { get { return Profile.Id; } }
        public string Name { get { return Profile.Name; } }
        public string Text { get { return Profile.Description ?? ""; } }
        public string Badge { get { return Profile.BuiltIn ? "Preset" : !string.IsNullOrEmpty(Profile.OverridesBuiltInId) ? "Edited" : "Custom"; } }
        public string BadgeTip { get { return Profile.BuiltIn ? "Built-in preset" : "Saved profile"; } }
        public bool CanUse { get { return ready; } }      // Apply, Edit and Delete; Export always works
        public string DeleteTip { get { return Profile.BuiltIn ? "Hide this preset (you can bring it back with Restore defaults)" : "Delete this custom profile"; } }

        public bool Editing { get; internal set; }        // its form is open; only one is
        public string EditButtonText { get { return Editing ? "Close" : "Edit"; } }
        public string EditName { get; set; }
        public string EditText { get; set; }
        public bool EditOverwrites { get; set; }
        public string OverwriteText { get { return "Overwrite with my current active mods & INI settings"; } }

        internal void Fill(ModProfile profile, bool canUse) { Profile = profile; ready = canUse; if (!canUse) Editing = false; Settle(); }
        void Settle() { RaiseIfChanged(Name, Text, Badge, ready, Editing, DeleteTip); }

        public void Apply() { page.Apply(Profile); }
        public void Export() { page.Export(Profile); }
        public void Delete() { page.Delete(this); }
        public void SaveEdit() { if (Editing) page.SaveEdit(this); }

        public void FlipEdit() {
            if (!ready) return;
            ForgePage.Play(ForgeSound.Tab);
            Editing = !Editing;
            EditName = Name;
            EditText = Text;
            EditOverwrites = false;
            page.CloseEditors(this);
            Settle();
        }
        public void CancelEdit() { Editing = false; Settle(); }
    }

    public sealed class HealthRow {
        internal HealthRow(HealthCheckItem item) {
            Title = item.Title;
            Text = item.Detail;
            Tone = item.Severity == HealthSeverity.Error ? Tone.Danger : item.Severity == HealthSeverity.Warn ? Tone.Warn : Tone.Good;
            Badge = item.Severity == HealthSeverity.Error ? "Issue" : item.Severity == HealthSeverity.Warn ? "Warning" : null;
        }
        public string Title { get; private set; }
        public string Text { get; private set; }
        public Tone Tone { get; private set; }
        public string Badge { get; private set; }  // null: all is well
    }
}
