using System;
using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Microsoft.Win32;

namespace Shrine {
    // The WPF side of "Launch with" (Tools page). The rules are in LaunchWith.cs.
    public sealed partial class Desktop {
        LaunchSettings launchSettings;
        bool launchUiSyncing;

        readonly GameButton gameButton = new GameButton();
        string playTip;
        internal Action<Action> gameWork = work => System.Threading.ThreadPool.QueueUserWorkItem(delegate { work(); });  // beside the window; tests swap it

        void OnWindow(Action action) {
            if (Window.Dispatcher.CheckAccess()) action();
            else Window.Dispatcher.BeginInvoke(action);
        }

        // "Launch Nioh 3", or "Stop Nioh 3" while the game runs.
        void DrawPlay() {
            var play = Find<Button>("Play");
            var style = (Style)Window.Resources[gameButton.Stops ? "StopButton" : "LaunchButton"];
            if (!ReferenceEquals(play.Style, style)) play.Style = style;
            string text = gameButton.Text("Launch Nioh 3");
            if (!text.Equals(play.Content)) play.Content = text;
            play.IsEnabled = gameButton.State == GameButtonState.Launch ? library != null : !gameButton.IsBusy;
            play.ToolTip = gameButton.Tip(playTip);
        }

        void StopGame() {
            int[] pids = LiveBridge.GetGamePids();
            if (pids.Length == 0) {
                Say(LiveBridge.IsGameRunning() ? GameButton.Unknown : GameButton.Gone);
                UpdateLiveBadge();
                return;
            }
            if (!ConfirmEndGame(GameButton.AskTitle, GameButton.AskText, GameButton.AskYes) || gameButton.IsBusy) return;
            if (gameButton.State != GameButtonState.Running) { Say(GameButton.Gone); return; }  // it ended while the question was open
            gameButton.StopBegins();
            DrawPlay();
            Say(GameButton.Working);
            string root = library != null ? library.Root : null;
            gameWork(delegate {
                var result = GameButton.Stop(pids, root);
                OnWindow(delegate {
                    gameButton.StopEnded(result.Runs);
                    UpdateLiveBadge();
                    if (result.Runs) ForgeAudio.Play(ForgeSound.Warn);
                    Say(result.Text);
                });
            });
        }

        public LaunchSettings LaunchWith { get { return launchSettings; } }

        // Play / Launch vanilla go through here. Returns true when the game (or the chosen launcher) was started.
        public bool LaunchGameConfigured(string logTag, string logDetail) {
            if (gameButton.IsBusy) { Say(GameButton.Busy); return false; }
            var s = launchSettings ?? LaunchSettings.Load(settingsPath);
            string root = library != null ? library.Root : null;
            var plan = GameLauncher.Plan(s, root);
            if (!plan.Ok) {
                ForgeAudio.Play(ForgeSound.ToggleOff);
                Say("Can't launch: " + plan.Error);
                return false;
            }
            // Steam focuses a running copy by itself; starting Nioh3.exe or another launcher would open a second one.
            if (s.Method != LaunchMethod.Steam && LiveBridge.IsGameRunning()) {
                Say("Nioh 3 is already running.");
                return false;
            }
            ActivityLog.Record(root, logTag, logDetail + " via " + GameLauncher.MethodLabel(s.Method));
            string err = GameLauncher.Start(plan);
            if (err == null) gameButton.Started(DateTime.UtcNow);
            DrawPlay();
            if (err != null) { Say(err); ActivityLog.Record(root, "LAUNCH_FAILED", err); return false; }
            OnGameLaunched(GameLauncher.MethodLabel(s.Method), VanillaLaunch.IsVanillaMode(root));
            return true;
        }

        void WireLaunchWith() {
            launchSettings = LaunchSettings.Load(settingsPath);
            var box = Find<ComboBox>("LaunchMethodBox");
            if (box == null) return;
            box.Items.Clear();
            foreach (LaunchMethod m in new[] { LaunchMethod.Steam, LaunchMethod.Direct, LaunchMethod.Custom })
                box.Items.Add(new ComboBoxItem { Content = GameLauncher.MethodLabel(m) + (m == LaunchMethod.Steam ? " (default)" : ""), Tag = m });
            SyncLaunchWithUi();
            box.SelectionChanged += delegate { if (!launchUiSyncing) SaveLaunchWithFromUi(true); };
            foreach (string name in new[] { "LaunchDirectArgsBox", "LaunchCustomPathBox", "LaunchCustomArgsBox", "LaunchCustomDirBox" }) {
                var tb = Find<TextBox>(name);
                if (tb != null) tb.LostKeyboardFocus += delegate { if (!launchUiSyncing) SaveLaunchWithFromUi(false); };
            }
            var browse = Find<Button>("LaunchCustomBrowseBtn");
            if (browse != null) browse.Click += delegate {
                var dlg = new OpenFileDialog {
                    Title = "Pick the program that starts Nioh 3",
                    Filter = "Programs and shortcuts (*.exe, *.bat, *.cmd, *.lnk, *.url)|*.exe;*.bat;*.cmd;*.lnk;*.url",
                    DereferenceLinks = false
                };
                if (dlg.ShowDialog(Window) == true) {
                    Find<TextBox>("LaunchCustomPathBox").Text = dlg.FileName;
                    SaveLaunchWithFromUi(false);
                }
            };
            var dirBrowse = Find<Button>("LaunchCustomDirBrowseBtn");
            if (dirBrowse != null) dirBrowse.Click += delegate {
                var dlg = new System.Windows.Forms.FolderBrowserDialog { Description = "Working folder for the launch program (optional)", ShowNewFolderButton = false };
                using (dlg) if (dlg.ShowDialog() == System.Windows.Forms.DialogResult.OK) {
                    Find<TextBox>("LaunchCustomDirBox").Text = dlg.SelectedPath;
                    SaveLaunchWithFromUi(false);
                }
            };
        }

        void SyncLaunchWithUi() {
            var box = Find<ComboBox>("LaunchMethodBox");
            if (box == null) return;
            launchUiSyncing = true;
            try {
                foreach (ComboBoxItem item in box.Items)
                    if ((LaunchMethod)item.Tag == launchSettings.Method) box.SelectedItem = item;
                Find<TextBox>("LaunchDirectArgsBox").Text = launchSettings.DirectArgs ?? "";
                Find<TextBox>("LaunchCustomPathBox").Text = launchSettings.CustomPath ?? "";
                Find<TextBox>("LaunchCustomArgsBox").Text = launchSettings.CustomArgs ?? "";
                Find<TextBox>("LaunchCustomDirBox").Text = launchSettings.CustomWorkDir ?? "";
            } finally { launchUiSyncing = false; }
            RenderLaunchWithState();
        }

        void SaveLaunchWithFromUi(bool methodChanged) {
            var box = Find<ComboBox>("LaunchMethodBox");
            var item = box != null ? box.SelectedItem as ComboBoxItem : null;
            var next = new LaunchSettings {
                Method = item != null ? (LaunchMethod)item.Tag : LaunchMethod.Steam,
                DirectArgs = Find<TextBox>("LaunchDirectArgsBox").Text ?? "",
                CustomPath = Find<TextBox>("LaunchCustomPathBox").Text ?? "",
                CustomArgs = Find<TextBox>("LaunchCustomArgsBox").Text ?? "",
                CustomWorkDir = Find<TextBox>("LaunchCustomDirBox").Text ?? ""
            };
            if (next.ToJson() == launchSettings.ToJson()) { RenderLaunchWithState(); return; }
            SetLaunchWith(next);
            if (methodChanged) Say("Launch Nioh 3 now starts the game with " + GameLauncher.MethodLabel(next.Method) + ".");
        }

        public void SetLaunchWith(LaunchSettings next) {
            launchSettings = next ?? new LaunchSettings();
            try { launchSettings.Save(settingsPath); }
            catch (Exception error) { Say("Could not save Launch with: " + error.Message); }
            ActivityLog.Record(library != null ? library.Root : null, "PREF_LAUNCH_WITH", GameLauncher.MethodId(launchSettings.Method));
            if (!launchUiSyncing) SyncLaunchWithUi();
        }

        void RenderLaunchWithState() {
            var direct = Find<FrameworkElement>("LaunchDirectPanel");
            var custom = Find<FrameworkElement>("LaunchCustomPanel");
            if (direct != null) direct.Visibility = launchSettings.Method == LaunchMethod.Direct ? Visibility.Visible : Visibility.Collapsed;
            if (custom != null) custom.Visibility = launchSettings.Method == LaunchMethod.Custom ? Visibility.Visible : Visibility.Collapsed;
            var state = Find<TextBlock>("LaunchWithStatus");
            if (state == null) return;
            var plan = GameLauncher.Plan(launchSettings, library != null ? library.Root : null);
            if (!plan.Ok) {
                state.Text = plan.Error;
                state.Foreground = Brush(Theme.Warn);
            } else if (launchSettings.Method == LaunchMethod.Steam) {
                state.Text = "Launch Nioh 3 asks Steam to start the game (steam://rungameid/3681010).";
                state.Foreground = Brush(Theme.TextDim);
            } else {
                string args = plan.StartInfo.Arguments;
                state.Text = "Launch Nioh 3 starts " + plan.StartInfo.FileName + (string.IsNullOrEmpty(args) ? "" : " " + args);
                state.Foreground = Brush(Theme.OkTextLaunch);
            }
        }
    }
}
