using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using Microsoft.Win32;

namespace Shrine {
    public sealed partial class Desktop {
        UpdateInfo latestUpdate;
        UpdateInfo latestForgeUpdate;
        bool updateDismissed;
        bool updateChecking;
        string stagedSelfUpdatePath;
        string editingProfileId;

        public UpdateInfo LatestUpdate { get { return latestUpdate; } }
        public UpdateInfo LatestForgeUpdate { get { return latestForgeUpdate; } }

        void WireToolsAndUpdates() {
            Find<Button>("TabFolders").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("folders"); };
            Find<Button>("TabTools").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("tools"); };
            Find<Button>("HeaderUpdateBtn").Click += delegate {
                bool modReady = latestUpdate != null && latestUpdate.UpdateAvailable;
                bool forgeReady = latestForgeUpdate != null && latestForgeUpdate.UpdateAvailable;
                if (modReady && !forgeReady) {
                    Run(RunModUpdateAction);
                } else if (forgeReady && !modReady) {
                    Run(RunForgeUpdateAction);
                } else if (modReady && forgeReady) {
                    updateDismissed = false;
                    RenderDualUpdateUi();
                    SwitchTab("tools");
                    Say("Both Mod Suite and Mod Forge updates are available — choose which to install.");
                } else {
                    StartAsyncUpdateCheck(true, "both");
                }
            };
            Find<Button>("CheckModUpdatesBtn").Click += delegate { StartAsyncUpdateCheck(true, "mods"); };
            Find<Button>("InstallModUpdateBtn").Click += delegate { Run(RunModUpdateAction); };
            Find<Button>("EndGameBtn").Click += delegate { Run(EndGameAndResume); };
            Find<Button>("CheckForgeUpdatesBtn").Click += delegate { StartAsyncUpdateCheck(true, "forge"); };
            Find<Button>("InstallForgeUpdateBtn").Click += delegate { Run(RunForgeUpdateAction); };
            Find<Button>("ForgeUpdateActionBtn").Click += delegate { Run(RunForgeUpdateAction); };
            var copySteamBtn = Find<Button>("CopySteamLaunchOptBtn");
            if (copySteamBtn != null) copySteamBtn.Click += delegate {
                string opt = LaunchGuard.BuildSteamLaunchOption(typeof(Desktop).Assembly.Location);
                try { Clipboard.SetText(opt); } catch { }
                ForgeAudio.Play(ForgeSound.ForgeImport);
                Say("Copied Steam Launch Option! Paste into Steam → Nioh 3 → Properties → Launch Options.");
            };
            Find<Button>("HeaderReportBtn").Click += delegate { Run(delegate { ReportIssueOrCrash(null, "header Report issue button"); }); };
            Find<Button>("ToolsReportBtn").Click += delegate { Run(delegate { ReportIssueOrCrash(null, "Tools tab Report issue button"); }); };
            Find<Button>("SaveProfileBtn").Click += delegate { Run(SaveCustomProfile); };
            var profBox = Find<TextBox>("ProfileNameBox");
            if (profBox != null) profBox.TextChanged += delegate {
                var hint = Find<TextBlock>("ProfileNameHint");
                if (hint != null) hint.Visibility = profBox.Text.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
            };
            Find<Button>("ImportProfileBtn").Click += delegate { Run(ImportCustomProfile); };
            Find<Button>("RestoreBuiltInsBtn").Click += delegate { Run(RestoreBuiltInProfiles); };
            Find<Button>("RunHealthCheckBtn").Click += delegate { Run(delegate { RefreshTools(); Say("Health check refreshed."); }); };
            Find<Button>("FoldersRefreshBtn").Click += delegate { Run(delegate { RefreshFolders(); Say("Folder list refreshed."); }); };
            Find<Button>("ToolsEmergencyCaptureBtn").Click += delegate { Run(StartEmergencyFreezeCapture); };
            Find<Button>("CreateSupportZipBtn").Click += delegate { Run(CreateSupportBundle); };
            Find<Button>("LaunchVanilla").Click += delegate { Run(ToggleVanillaOrLaunch); };
            Find<Button>("UpdateChangelogBtn").Click += delegate { ToggleUpdateChangelog(); };
            Find<Button>("UpdateActionBtn").Click += delegate { Run(RunUpdateAction); };
            Find<Button>("UpdateDismissBtn").Click += delegate {
                updateDismissed = true;
                Find<Border>("UpdateBanner").Visibility = Visibility.Collapsed;
            };
        }

        public void StartAsyncUpdateCheck() { StartAsyncUpdateCheck(false, "both"); }
        public void StartAsyncUpdateCheck(bool manual) { StartAsyncUpdateCheck(manual, "both"); }

        public void StartAsyncUpdateCheck(bool manual, string channel) {
            if (updateChecking) return;
            updateChecking = true;
            var hdrBtn = Find<Button>("HeaderUpdateBtn");
            var modCheckBtn = Find<Button>("CheckModUpdatesBtn");
            var forgeCheckBtn = Find<Button>("CheckForgeUpdatesBtn");
            if (manual) {
                if (hdrBtn != null) { hdrBtn.Content = "Checking..."; hdrBtn.IsEnabled = false; }
                if (modCheckBtn != null && (channel == "both" || channel == "mods")) modCheckBtn.IsEnabled = false;
                if (forgeCheckBtn != null && (channel == "both" || channel == "forge")) forgeCheckBtn.IsEnabled = false;
                ForgeAudio.Play(ForgeSound.Tab);
                Say(channel == "mods" ? "Checking GitHub for Mod Suite updates..."
                    : channel == "forge" ? "Checking GitHub for Nioh 3 Mod Forge updates..."
                    : "Checking GitHub for Mod Suite & Mod Forge updates...");
            }
            string root = library != null ? library.Root : null;
            ThreadPool.QueueUserWorkItem(delegate {
                DualUpdateStatus dual = null;
                try {
                    if (channel == "mods") dual = new DualUpdateStatus { ModUpdate = UpdateChecker.CheckModUpdates(root), ForgeUpdate = latestForgeUpdate };
                    else if (channel == "forge") dual = new DualUpdateStatus { ModUpdate = latestUpdate, ForgeUpdate = UpdateChecker.CheckForgeUpdates() };
                    else dual = UpdateChecker.CheckBoth(root);
                } catch { }
                Window.Dispatcher.BeginInvoke(new Action(delegate {
                    updateChecking = false;
                    if (hdrBtn != null) hdrBtn.IsEnabled = true;
                    if (modCheckBtn != null) modCheckBtn.IsEnabled = true;
                    if (forgeCheckBtn != null) forgeCheckBtn.IsEnabled = true;
                    if (manual) updateDismissed = false;
                    ApplyDualUpdateStatus(dual, manual, channel);
                }));
            });
        }

        public void ApplyUpdateInfo(UpdateInfo info) { ApplyUpdateInfo(info, false); }

        public void ApplyUpdateInfo(UpdateInfo info, bool manual) {
            if (info != null && string.Equals(info.Channel, "forge", StringComparison.OrdinalIgnoreCase)) {
                latestForgeUpdate = info;
                ApplyDualUpdateStatus(new DualUpdateStatus { ModUpdate = latestUpdate, ForgeUpdate = info }, manual, "forge");
            } else {
                latestUpdate = info;
                ApplyDualUpdateStatus(new DualUpdateStatus { ModUpdate = info, ForgeUpdate = latestForgeUpdate }, manual, "mods");
            }
        }

        public void ApplyDualUpdateStatus(DualUpdateStatus status, bool manual, string channel) {
            if (status != null) {
                if (channel == "both" || channel == "mods") latestUpdate = status.ModUpdate;
                if (channel == "both" || channel == "forge") latestForgeUpdate = status.ForgeUpdate;
            }
            RenderDualUpdateUi();

            bool modUp = latestUpdate != null && latestUpdate.UpdateAvailable;
            bool forgeUp = latestForgeUpdate != null && latestForgeUpdate.UpdateAvailable;
            bool anyReachable = (channel == "mods" && latestUpdate != null)
                || (channel == "forge" && latestForgeUpdate != null)
                || (channel == "both" && (latestUpdate != null || latestForgeUpdate != null));

            if (manual) {
                if (!anyReachable) {
                    ForgeAudio.Play(ForgeSound.Warn);
                    Say("Could not reach GitHub releases — check your internet connection.");
                } else if (modUp && forgeUp) {
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                    Say("Updates available: Mod Suite v" + latestUpdate.LatestVersion + " & Mod Forge v" + latestForgeUpdate.LatestVersion + ".");
                } else if (modUp && (channel == "both" || channel == "mods")) {
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                    Say("Mod Suite update available: v" + latestUpdate.LatestVersion + " (installed: v" + latestUpdate.InstalledVersion + ").");
                } else if (forgeUp && (channel == "both" || channel == "forge")) {
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                    Say("Nioh 3 Mod Forge update available: v" + latestForgeUpdate.LatestVersion + " (installed: v" + latestForgeUpdate.InstalledVersion + ").");
                } else {
                    ForgeAudio.Play(ForgeSound.ToggleOn);
                    string vMod = latestUpdate != null ? latestUpdate.InstalledVersion : UpdateChecker.DetectInstalledVersion(library != null ? library.Root : null);
                    string vForge = latestForgeUpdate != null ? latestForgeUpdate.InstalledVersion : UpdateChecker.DetectInstalledForgeVersion();
                    Say(channel == "mods" ? ("Mod Suite is up to date (v" + vMod + ").")
                        : channel == "forge" ? ("Nioh 3 Mod Forge is up to date (v" + vForge + ").")
                        : ("Everything is up to date — Mod Suite v" + vMod + ", Mod Forge v" + vForge + "."));
                }
            } else if (!ForgeAudio.HeadlessSilent && prefs.AutoUpdateOnStartup && !LiveBridge.IsGameRunning()) {
                // Background startup auto-staging for Mod Forge app (safe, non-disruptive) or Nioh3Updater.exe launch (once per tag)
                if (forgeUp && !string.IsNullOrEmpty(latestForgeUpdate.ForgeAssetUrl) && string.IsNullOrEmpty(stagedSelfUpdatePath)) {
                    DownloadSelfUpdateAsync(latestForgeUpdate.ForgeAssetUrl, latestForgeUpdate.LatestVersion, false);
                }
                if (modUp && !string.Equals(prefs.LastAutoUpdateTag, latestUpdate.LatestVersion, StringComparison.OrdinalIgnoreCase)) {
                    prefs.LastAutoUpdateTag = latestUpdate.LatestVersion;
                    prefs.Save(settingsPath);
                    if (library != null && UpdaterRun.UpdaterPath(library.Root) != null) {
                        try {
                            LaunchModUpdater("AUTO_UPDATE_LAUNCH", "Mod v" + latestUpdate.LatestVersion + " via Nioh3Updater.exe");
                        } catch (Exception ex) {
                            ActivityLog.Record(library.Root, "MOD_UPDATE_RESULT", "Nioh3Updater.exe was not started: " + ex.Message);
                        }
                    }
                }
            }
        }

        void RenderDualUpdateUi() {
            var banner = Find<Border>("UpdateBanner");
            var hdrBtn = Find<Button>("HeaderUpdateBtn");
            var modBannerRow = Find<DockPanel>("ModUpdateBannerRow");
            var forgeBannerRow = Find<DockPanel>("ForgeUpdateBannerRow");
            var modStatusTxt = Find<TextBlock>("ModUpdateStatusText");
            var forgeStatusTxt = Find<TextBlock>("ForgeUpdateStatusText");
            var installModBtn = Find<Button>("InstallModUpdateBtn");
            var installForgeBtn = Find<Button>("InstallForgeUpdateBtn");

            bool modUp = latestUpdate != null && latestUpdate.UpdateAvailable;
            bool forgeUp = latestForgeUpdate != null && latestForgeUpdate.UpdateAvailable;
            string instMod = latestUpdate != null ? latestUpdate.InstalledVersion : UpdateChecker.DetectInstalledVersion(library != null ? library.Root : null);
            string instForge = latestForgeUpdate != null ? latestForgeUpdate.InstalledVersion : UpdateChecker.DetectInstalledForgeVersion();

            // Tools tab status lines
            if (modStatusTxt != null) {
                modStatusTxt.Text = modUp
                    ? ("Update available: v" + latestUpdate.LatestVersion + "  (installed: v" + instMod + ") — preserves your INI settings.")
                    : ("Installed: v" + instMod + (latestUpdate != null ? "  ·  Up to date" : ""));
                modStatusTxt.Foreground = Brush(modUp ? Theme.WarnText : Theme.TextDim);
            }
            if (installModBtn != null) {
                installModBtn.Visibility = modUp ? Visibility.Visible : Visibility.Collapsed;
                if (modUp) installModBtn.Content = "Update mods (v" + latestUpdate.LatestVersion + ")";
            }
            if (forgeStatusTxt != null) {
                forgeStatusTxt.Text = forgeUp
                    ? ("Update available: v" + latestForgeUpdate.LatestVersion + "  (installed: v" + instForge + ")"
                        + (!string.IsNullOrEmpty(stagedSelfUpdatePath) ? " — downloaded & ready to restart" : ""))
                    : ("Installed: v" + instForge + (latestForgeUpdate != null ? "  ·  Up to date" : ""));
                forgeStatusTxt.Foreground = Brush(forgeUp ? Theme.WarnText : Theme.TextDim);
            }
            if (installForgeBtn != null) {
                installForgeBtn.Visibility = forgeUp ? Visibility.Visible : Visibility.Collapsed;
                if (forgeUp) installForgeBtn.Content = !string.IsNullOrEmpty(stagedSelfUpdatePath) ? "Restart & update Forge" : ("Update Forge (v" + latestForgeUpdate.LatestVersion + ")");
            }

            // Footer button state
            if (hdrBtn != null) {
                if (modUp && forgeUp) {
                    hdrBtn.Content = "2 Updates";
                    hdrBtn.Foreground = Brush(Theme.Accent);
                } else if (modUp) {
                    hdrBtn.Content = "Update v" + latestUpdate.LatestVersion;
                    hdrBtn.Foreground = Brush(Theme.Accent);
                } else if (forgeUp) {
                    hdrBtn.Content = "Update Forge v" + latestForgeUpdate.LatestVersion;
                    hdrBtn.Foreground = Brush(Theme.Accent);
                } else {
                    hdrBtn.Content = "Check updates";
                    hdrBtn.Foreground = Brush(Theme.Text);
                }
            }

            if ((!modUp && !forgeUp) || updateDismissed) {
                banner.Visibility = Visibility.Collapsed;
                return;
            }

            // Populate banner rows
            if (modUp) {
                modBannerRow.Visibility = Visibility.Visible;
                Find<TextBlock>("UpdateBannerTitle").Text = "Mod Suite update available: v" + latestUpdate.LatestVersion + "  (installed: v" + latestUpdate.InstalledVersion + ")";
                bool hasUpdater = library != null && File.Exists(EngineLayout.At(library.Root, "Nioh3Updater.exe"));
                bool hasZip = !string.IsNullOrEmpty(latestUpdate.ModZipAssetUrl);
                Find<Button>("UpdateActionBtn").Content = hasUpdater ? "Run Updater" : hasZip ? "Update Mods" : "Open Release";
                FillChangelogBody(latestUpdate);
            } else {
                // Only Forge update is available — use main row cleanly so dismiss/changelog stay visible
                modBannerRow.Visibility = Visibility.Visible;
                Find<TextBlock>("UpdateBannerTitle").Text = "Mod Forge update available: v" + latestForgeUpdate.LatestVersion + "  (installed: v" + latestForgeUpdate.InstalledVersion + ")";
                Find<Button>("UpdateActionBtn").Content = !string.IsNullOrEmpty(stagedSelfUpdatePath)
                    ? "Restart & Update"
                    : !string.IsNullOrEmpty(latestForgeUpdate.ForgeAssetUrl) ? "Update Forge" : "Open Release";
                FillChangelogBody(latestForgeUpdate);
            }

            if (modUp && forgeUp) {
                forgeBannerRow.Visibility = Visibility.Visible;
                Find<TextBlock>("ForgeUpdateBannerTitle").Text = "Mod Forge app update also available: v" + latestForgeUpdate.LatestVersion + "  (installed: v" + latestForgeUpdate.InstalledVersion + ")";
                Find<Button>("ForgeUpdateActionBtn").Content = !string.IsNullOrEmpty(stagedSelfUpdatePath) ? "Restart & Update Forge" : "Update Forge";
            } else {
                forgeBannerRow.Visibility = Visibility.Collapsed;
            }
            banner.Visibility = Visibility.Visible;
        }

        void FillChangelogBody(UpdateInfo info) {
            var body = Find<StackPanel>("UpdateChangelogBody");
            body.Children.Clear();
            if (info == null || info.Highlights.Count == 0) {
                body.Children.Add(new TextBlock {
                    Text = "See the release page for full details.",
                    Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote
                });
                return;
            }
            foreach (string h in info.Highlights) {
                body.Children.Add(new TextBlock {
                    Text = "• " + h,
                    Foreground = Brush(Theme.TextMuted), FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(4, 1, 0, 1)
                });
            }
        }

        void DownloadSelfUpdateAsync(string url, string version, bool autoRestart) {
            string currentExe = typeof(Desktop).Assembly.Location;
            string root = library != null ? library.Root : null;
            var actionBtn = Find<Button>("UpdateActionBtn");
            var forgeBtn = Find<Button>("ForgeUpdateActionBtn");
            if (forgeBtn != null) { forgeBtn.Content = "Downloading..."; forgeBtn.IsEnabled = false; }
            ThreadPool.QueueUserWorkItem(delegate {
                string staged = null;
                string err = null;
                try { staged = UpdateChecker.DownloadSelfUpdate(url, currentExe); }
                catch (Exception ex) { err = ex.Message; }
                Window.Dispatcher.BeginInvoke(new Action(delegate {
                    if (forgeBtn != null) forgeBtn.IsEnabled = true;
                    if (!string.IsNullOrEmpty(err) || string.IsNullOrEmpty(staged)) {
                        ForgeAudio.Play(ForgeSound.Warn);
                        RenderDualUpdateUi();
                        Say("Forge download failed: " + (err ?? "unknown error") + ".");
                        return;
                    }
                    stagedSelfUpdatePath = staged;
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                    ActivityLog.Record(root, "SELF_UPDATE_STAGED", "Forge v" + version);
                    RenderDualUpdateUi();
                    if (autoRestart) {
                        if (UpdateChecker.LaunchSelfUpdateSwap(currentExe, stagedSelfUpdatePath, root))
                            Window.Close();
                    } else {
                        Say("Downloaded Nioh 3 Mod Forge v" + version + " — click Restart & Update Forge when ready.");
                    }
                }));
            });
        }

        void ToggleUpdateChangelog() {
            var body = Find<StackPanel>("UpdateChangelogBody");
            bool open = body.Visibility != Visibility.Visible;
            body.Visibility = open ? Visibility.Visible : Visibility.Collapsed;
            Find<Button>("UpdateChangelogBtn").Content = open ? "Hide changelog" : "Changelog";
        }

        void RunUpdateAction() {
            if (latestUpdate != null && latestUpdate.UpdateAvailable)
                RunModUpdateAction();
            else
                RunForgeUpdateAction();
        }

        void RunModUpdateAction() {
            ForgeAudio.Play(ForgeSound.ForgeImport);
            if (LiveBridge.IsGameRunning()) {
                ForgeAudio.Play(ForgeSound.Warn);
                OfferEndGame("updating mod files", RunModUpdateAction);
                return;
            }
            HideEndGame();
            if (library != null) {
                if (UpdaterRun.UpdaterPath(library.Root) != null) {
                    LaunchModUpdater("MOD_UPDATE_LAUNCH", "Nioh3Updater.exe");
                    return;
                }
                if (latestUpdate != null && !string.IsNullOrEmpty(latestUpdate.ModZipAssetUrl)) {
                    string dlUrl = latestUpdate.ModZipAssetUrl;
                    string ver = latestUpdate.LatestVersion;
                    string root = library.Root;
                    var btn = Find<Button>("InstallModUpdateBtn");
                    if (btn != null) { btn.Content = "Updating..."; btn.IsEnabled = false; }
                    Say("Downloading & installing Mod Suite v" + ver + " (your INI settings will be preserved)...");
                    ThreadPool.QueueUserWorkItem(delegate {
                        ModUpdateInstallResult res = null;
                        string err = null;
                        try { res = UpdateChecker.DownloadAndInstallModZip(root, dlUrl, ver); }
                        catch (Exception ex) { err = ex.Message; }
                        Window.Dispatcher.BeginInvoke(new Action(delegate {
                            if (btn != null) btn.IsEnabled = true;
                            if (!string.IsNullOrEmpty(err) || res == null) {
                                ForgeAudio.Play(ForgeSound.Warn);
                                RenderDualUpdateUi();
                                Say("Mod update failed: " + (err ?? "unknown error") + ".");
                                return;
                            }
                            if (latestUpdate != null) {
                                latestUpdate.InstalledVersion = ver;
                                latestUpdate.UpdateAvailable = false;
                            }
                            ActivityLog.Record(root, "MOD_UPDATE_INSTALLED", res.Message);
                            ForgeAudio.Play(ForgeSound.Resolve);
                            if (settingsStore != null) settingsStore.Reload();
                            Refresh();
                            RefreshSettings();
                            RefreshTools();
                            RenderDualUpdateUi();
                            Say(res.Message);
                        }));
                    });
                    return;
                }
            }
            string url = (latestUpdate != null && !string.IsNullOrEmpty(latestUpdate.ReleaseUrl))
                ? latestUpdate.ReleaseUrl : "https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest";
            Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
            Say("Opened Mod Suite release page.");
        }

        // #287: run Nioh3Updater.exe so it can finish and Mod Forge hears how it went. From the game folder Mod Forge
        // closes first (the updater replaces Nioh3ModForge.exe, which Windows refuses while it runs) and is reopened
        // with --after-update; from anywhere else it waits for the updater in the background. Either way the outcome
        // goes to the activity log as MOD_UPDATE_RESULT.
        void LaunchModUpdater(string action, string detail) {
            string root = library.Root;
            string exe = typeof(Desktop).Assembly.Location;
            string latest = latestUpdate != null ? latestUpdate.LatestVersion : null;
            if (!string.IsNullOrEmpty(latest) && !string.Equals(prefs.LastAutoUpdateTag, latest, StringComparison.OrdinalIgnoreCase)) {
                prefs.LastAutoUpdateTag = latest;  // the re-check after the run must not start it again
                prefs.Save(settingsPath);
            }
            ActivityLog.Record(root, action, detail);
            if (UpdaterRun.RunsFromGameFolder(exe, root)) {
                ActivityLog.Record(root, "MOD_UPDATE_RELAUNCH", "Mod Forge closes while Nioh3Updater.exe runs, then reopens");
                if (UpdaterRun.StartForRelaunch(root, exe)) Window.Close();
                return;
            }
            UpdaterRun.RunAndWait(root, outcome => Window.Dispatcher.BeginInvoke(new Action(delegate {
                ReportUpdaterOutcome(root, outcome, latest);
            })));
            Say("Launched Nioh3Updater.exe to update your mod suite.");
        }

        public void ReportUpdaterOutcome(string root, UpdaterOutcome outcome, string latest) {
            string msg = UpdaterRun.Describe(outcome, latest);
            ActivityLog.Record(root, "MOD_UPDATE_RESULT", msg);
            bool ok = outcome != null && outcome.Ok;
            ForgeAudio.Play(ok ? ForgeSound.Resolve : ForgeSound.Warn);
            if (library != null && string.Equals(library.Root, root, StringComparison.OrdinalIgnoreCase)) {
                try {
                    if (settingsStore != null) settingsStore.Reload();
                    Refresh();
                    RefreshTools();
                } catch { }
            }
            Say(msg);
            if (!ForgeAudio.HeadlessSilent) StartAsyncUpdateCheck(false, "both");
        }

        // Reopened by the updater script (--after-update <UTC ticks when it started>).
        public void ReportUpdaterAfterRelaunch(string root, long sinceTicks) {
            if (string.IsNullOrEmpty(root)) root = library != null ? library.Root : null;
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root)) return;
            ReportUpdaterOutcome(root, UpdaterRun.Read(root, sinceTicks, int.MinValue), null);
        }

        // #292: when Mod Forge sees Nioh 3 running and that blocks an action, show the PIDs and an End Nioh 3 button
        // (with a confirm) instead of only refusing. After the game ends the blocked action runs again.
        public static Func<string, bool> ConfirmEndGameOverride;
        int[] endGamePids = new int[0];
        Action endGameResume;

        internal void OfferEndGame(string action, Action resume) {
            endGamePids = LiveBridge.GetGamePids();
            endGameResume = resume;
            var btn = Find<Button>("EndGameBtn");
            if (btn != null) {
                btn.Visibility = endGamePids.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
                btn.ToolTip = endGamePids.Length > 0 ? "End Nioh 3 (" + LiveBridge.DescribePids(endGamePids) + ") so the update can continue" : null;
            }
            string msg = LiveBridge.RunningBlockMessage(action);
            if (endGamePids.Length > 0) msg += " If the game is closed or stuck, use End Nioh 3.";
            var st = Find<TextBlock>("ModUpdateStatusText");
            if (st != null) st.Text = msg;
            Say(msg);
        }

        void HideEndGame() {
            endGamePids = new int[0];
            endGameResume = null;
            var btn = Find<Button>("EndGameBtn");
            if (btn != null) btn.Visibility = Visibility.Collapsed;
        }

        bool ConfirmEndGame(string text) {
            if (ConfirmEndGameOverride != null) return ConfirmEndGameOverride(text);
            if (ForgeAudio.HeadlessSilent) return false;
            return AskYesNo("End Nioh 3?", text, "End Nioh 3");
        }

        public void EndGameAndResume() {
            int[] pids = LiveBridge.GetGamePids().Where(p => endGamePids.Contains(p)).ToArray();
            Action resume = endGameResume;
            if (pids.Length == 0) {
                HideEndGame();
                if (!LiveBridge.IsGameRunning()) { if (resume != null) resume(); }
                else Say("Nioh 3 changed while you were deciding. Try again.");
                return;
            }
            string who = LiveBridge.DescribePids(pids);
            if (!ConfirmEndGame("Mod Forge still sees Nioh 3 running (" + who + ").\n\nEnd Nioh 3 now? Unsaved progress in the game is lost."))
                return;
            ActivityLog.Record(library != null ? library.Root : null, "END_GAME", who);
            int[] left = LiveBridge.EndGame(pids, 5000);
            if (left.Length > 0 || LiveBridge.IsGameRunning()) {
                ForgeAudio.Play(ForgeSound.Warn);
                OfferEndGame("updating mod files", resume);
                if (left.Length > 0) Say("Nioh 3 (" + LiveBridge.DescribePids(left) + ") did not end. Close it from Task Manager, then try again.");
                return;
            }
            HideEndGame();
            Say("Ended Nioh 3 (" + who + ").");
            UpdateLiveBadge(false);
            if (resume != null) resume();
        }

        void RunForgeUpdateAction() {
            ForgeAudio.Play(ForgeSound.ForgeImport);
            if (!string.IsNullOrEmpty(stagedSelfUpdatePath) && File.Exists(stagedSelfUpdatePath)) {
                string currentExe = typeof(Desktop).Assembly.Location;
                if (UpdateChecker.LaunchSelfUpdateSwap(currentExe, stagedSelfUpdatePath, library != null ? library.Root : null)) {
                    Window.Close();
                    return;
                }
            }
            if (latestForgeUpdate != null && !string.IsNullOrEmpty(latestForgeUpdate.ForgeAssetUrl)) {
                DownloadSelfUpdateAsync(latestForgeUpdate.ForgeAssetUrl, latestForgeUpdate.LatestVersion, true);
                return;
            }
            string url = (latestForgeUpdate != null && !string.IsNullOrEmpty(latestForgeUpdate.ReleaseUrl))
                ? latestForgeUpdate.ReleaseUrl : "https://github.com/AhmxdNYC/Nioh-3-Engine/releases";
            Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
            Say("Opened Mod Forge release page.");
        }

        public void UpdateVanillaButton() {
            var btn = Find<Button>("LaunchVanilla");
            bool ready = library != null;
            btn.IsEnabled = ready;
            bool vanilla = ready && VanillaLaunch.IsVanillaMode(library.Root);
            if (vanilla) {
                btn.Content = "Restore Mods";
                btn.Background = Brush(Theme.WarnBg);
                btn.BorderBrush = Brush(Theme.WarnEdge);
                btn.Foreground = Brush(Theme.WarnText);
                btn.ToolTip = "Return sidelined mod loader files with SHA256 verification";
            } else {
                btn.Content = "Launch Vanilla";
                btn.Background = System.Windows.Media.Brushes.Transparent;
                btn.Foreground = Brush(Theme.Text);
                btn.ToolTip = "Sideline the mod loader safely for a clean vanilla run (reversible with 1 click)";
            }
        }

        void ToggleVanillaOrLaunch() {
            if (library == null) return;
            if (VanillaLaunch.IsVanillaMode(library.Root)) {
                var res = VanillaLaunch.RestoreMods(library.Root);
                ForgeAudio.Play(ForgeSound.ToggleOn);
                ActivityLog.Record(library.Root, "VANILLA_RESTORE", res.Message);
                Refresh();
                RefreshTools();
                UpdateVanillaButton();
                Say(res.Message);
                return;
            }
            var entered = VanillaLaunch.EnterVanillaMode(library.Root);
            ForgeAudio.Play(ForgeSound.Launch);
            ActivityLog.Record(library.Root, "VANILLA_ENTER", entered.Message);
            Refresh();
            RefreshTools();
            UpdateVanillaButton();
            if (entered.IsVanilla) {
                if (LaunchGameConfigured("LAUNCH_GAME", "Launch (Vanilla mode entered)"))
                    Say(entered.Message + " Launching clean vanilla with " + GameLauncher.MethodLabel(LaunchWith.Method) + ".");
            } else {
                Say(entered.Message);
            }
        }

        public void RefreshTools() {
            UpdateVanillaButton();
            if (launchSettings != null) RenderLaunchWithState();
            RenderDualUpdateUi();
            var profRows = Find<StackPanel>("ProfilesRows");
            var healthRows = Find<StackPanel>("HealthRows");
            var healthSum = Find<TextBlock>("HealthSummary");
            profRows.Children.Clear();
            healthRows.Children.Clear();

            bool ready = library != null;
            Find<Button>("SaveProfileBtn").IsEnabled = ready;
            Find<Button>("ImportProfileBtn").IsEnabled = ready;
            Find<Button>("RunHealthCheckBtn").IsEnabled = ready;
            Find<Button>("ToolsEmergencyCaptureBtn").IsEnabled = ready && !emergencyCaptureRunning;
            Find<Button>("CreateSupportZipBtn").IsEnabled = ready;
            Find<Button>("ToolsReportBtn").IsEnabled = ready;
            Find<Button>("HeaderReportBtn").IsEnabled = ready;

            // 1. Profiles
            var profiles = ProfileStore.ListAll(ready ? library.Root : null);
            var restoreBtn = Find<Button>("RestoreBuiltInsBtn");
            if (restoreBtn != null)
                restoreBtn.Visibility = (ready && ProfileStore.HasCustomizedBuiltIns(library.Root)) ? Visibility.Visible : Visibility.Collapsed;
            foreach (var prof in profiles) {
                profRows.Children.Add(BuildProfileRow(prof, ready));
            }

            // 2. Health Check
            if (!ready) {
                healthSum.Text = "Choose the game folder to run health checks or build a support zip.";
            } else {
                var report = DiagnosticsBundle.RunHealthCheck(library.Root, library, keybindStore);
                healthSum.Text = "Patch: " + report.DetectedPatch + "  ·  "
                    + report.WarningCount + " warning" + (report.WarningCount == 1 ? "" : "s") + ", "
                    + report.ErrorCount + " error" + (report.ErrorCount == 1 ? "" : "s");
                healthSum.Foreground = Brush(report.ErrorCount > 0 ? Theme.ErrorText : report.WarningCount > 0 ? Theme.WarnText : Theme.TextDim);
                foreach (var it in report.Items) {
                    healthRows.Children.Add(BuildHealthRow(it));
                }
            }

            if (activeTab == "folders") RefreshFolders();
        }

        public List<ForgeLocation> FolderLocations { get; private set; }

        void RefreshFolders() {
            var rows = Find<StackPanel>("FolderRows");
            var sum = Find<TextBlock>("FoldersSummary");
            if (rows == null) return;
            rows.Children.Clear();
            List<ForgeLocation> locs;
            string error = null;
            try { locs = ForgeFolders.Resolve(library != null ? library.Root : null, settingsPath); }
            catch (Exception e) { locs = new List<ForgeLocation>(); error = "Could not list the folders: " + e.Message; }
            FolderLocations = locs;
            if (sum != null && error != null) sum.Text = error;
            else if (sum != null) {
                int found = locs.Count(l => l.Exists);
                sum.Text = (library == null ? "Choose the game folder to see the mod folders. " : "")
                    + "Opens each place in File Explorer (files open with the file selected). "
                    + found + " of " + locs.Count + " found.";
            }
            foreach (string group in ForgeFolders.Groups) {
                var inGroup = locs.Where(l => l.Group == group).ToList();
                if (inGroup.Count == 0) continue;
                rows.Children.Add(new TextBlock {
                    Text = group.ToUpperInvariant(), Foreground = Brush(Theme.GroupTitle), FontSize = Theme.FontTiny, FontWeight = FontWeights.SemiBold,
                    Margin = new Thickness(2, rows.Children.Count == 0 ? 6 : 14, 0, 2)
                });
                foreach (var loc in inGroup) rows.Children.Add(BuildFolderRow(loc));
            }
        }

        FrameworkElement BuildFolderRow(ForgeLocation loc) {
            var row = new DockPanel { LastChildFill = true };
            var buttons = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            DockPanel.SetDock(buttons, Dock.Right);
            bool known = !string.IsNullOrEmpty(loc.Path);
            var open = new Button {
                Content = loc.Exists ? (loc.IsFile ? "Show file" : "Open folder") : "(not found)",
                Padding = new Thickness(10, 4, 10, 4), FontSize = Theme.FontNote, MinWidth = 96,
                IsEnabled = loc.Exists,
                ToolTip = loc.Exists ? (loc.IsFile ? "Open its folder in File Explorer with the file selected" : "Open in File Explorer")
                    : (known || library != null ? "Not found on this PC" : "Choose the Nioh 3 folder first")
            };
            ToolTipService.SetShowOnDisabled(open, true);
            open.Click += delegate {
                string msg;
                if (ForgeFolders.Open(loc, out msg)) Say("Opened " + loc.Label + ".");
                else { Say(msg); RefreshFolders(); }
            };
            buttons.Children.Add(open);
            var copy = new Button {
                Content = "Copy path", Padding = new Thickness(10, 4, 10, 4), FontSize = Theme.FontNote, Margin = new Thickness(6, 0, 0, 0),
                IsEnabled = known, ToolTip = known ? loc.Path : null
            };
            copy.Click += delegate {
                try { Clipboard.SetText(loc.Path); Say("Copied: " + loc.Path); }
                catch (Exception e) { Say("Could not copy the path: " + e.Message); }
            };
            buttons.Children.Add(copy);
            row.Children.Add(buttons);

            var text = new StackPanel { Margin = new Thickness(0, 0, 12, 0) };
            text.Children.Add(new TextBlock {
                Text = loc.Label, Foreground = Brush(loc.Exists ? Theme.Text : Theme.TextFaint),
                FontSize = Theme.FontButton, FontWeight = FontWeights.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis
            });
            text.Children.Add(new TextBlock {
                Text = loc.Description, Foreground = Brush(loc.Exists ? Theme.TextDim : Theme.Disabled),
                FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 1, 0, 0)
            });
            if (known) text.Children.Add(new TextBlock {
                Text = loc.Path, Foreground = Brush(Theme.Disabled), FontSize = Theme.FontTiny,
                TextTrimming = TextTrimming.CharacterEllipsis, ToolTip = loc.Path, Margin = new Thickness(0, 1, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(2, 7, 2, 7)
            };
        }

        void RestoreBuiltInProfiles() {
            if (library == null) return;
            ProfileStore.RestoreBuiltIns(library.Root);
            editingProfileId = null;
            ForgeAudio.Play(ForgeSound.ToggleOn);
            ActivityLog.Record(library.Root, "PROFILE_RESTORE_DEFAULTS", "Restored built-in presets");
            RefreshTools();
            Say("Restored all default presets.");
        }

        FrameworkElement BuildProfileRow(ModProfile prof, bool ready) {
            bool isEditing = !string.IsNullOrEmpty(editingProfileId) && string.Equals(editingProfileId, prof.Id, StringComparison.OrdinalIgnoreCase);
            var container = new StackPanel();
            var row = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = row,
                BorderThickness = new Thickness(0, 1, 0, 0),
                BorderBrush = Brush(Theme.EdgeFaint),
                Background = Brush(isEditing ? Theme.PanelRaised : Theme.Clear),
                Padding = new Thickness(2, 2, 0, 2)
            };
            card.MouseEnter += delegate { card.Background = Brush(Theme.PanelRaised); };
            card.MouseLeave += delegate { card.Background = Brush(isEditing ? Theme.PanelRaised : Theme.Clear); };

            var btns = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 8, 12, 8) };
            DockPanel.SetDock(btns, Dock.Right);
            var captured = prof;
            var applyBtn = new Button { Content = "Apply", Padding = new Thickness(12, 4, 12, 4), FontSize = Theme.FontNote, IsEnabled = ready, BorderBrush = Brush(Theme.EdgeStrong), Foreground = Brush(Theme.Text), FontWeight = FontWeights.SemiBold };
            applyBtn.Click += delegate {
                Run(delegate {
                    var res = ProfileStore.Apply(captured, library, settingsStore);
                    ForgeAudio.Play(ForgeSound.Resolve);
                    ActivityLog.Record(library.Root, "PROFILE_APPLY", res.Message);
                    Refresh();
                    RefreshSettings();
                    RefreshTools();
                    UpdateLiveBadge();
                    Say(res.Message);
                });
            };
            btns.Children.Add(applyBtn);

            var editBtn = new Button {
                Content = isEditing ? "Close" : "Edit",
                Padding = new Thickness(9, 4, 9, 4),
                FontSize = Theme.FontNote,
                IsEnabled = ready,
                Margin = new Thickness(6, 0, 0, 0),
                BorderBrush = Brush(isEditing ? Theme.Accent : Theme.EdgeSoft),
                Foreground = Brush(isEditing ? Theme.Text : Theme.TextMuted)
            };
            editBtn.Click += delegate {
                ForgeAudio.Play(ForgeSound.Tab);
                editingProfileId = isEditing ? null : captured.Id;
                RefreshTools();
            };
            btns.Children.Add(editBtn);

            var exportBtn = new Button { Content = "Export", Padding = new Thickness(8, 4, 8, 4), FontSize = Theme.FontNote, Margin = new Thickness(6, 0, 0, 0) };
            exportBtn.Click += delegate {
                var dlg = new SaveFileDialog { FileName = captured.Name + ".json", Filter = "Nioh 3 Mod Forge Profile (*.json)|*.json" };
                if (dlg.ShowDialog(Window) == true) {
                    Run(delegate {
                        ProfileStore.ExportToFile(captured, dlg.FileName);
                        ForgeAudio.Play(ForgeSound.Tab);
                        Say("Exported profile \"" + captured.Name + "\".");
                    });
                }
            };
            btns.Children.Add(exportBtn);

            var delBtn = new Button {
                Content = "Delete",
                Padding = new Thickness(8, 4, 8, 4),
                FontSize = Theme.FontNote,
                IsEnabled = ready,
                Margin = new Thickness(6, 0, 0, 0),
                Foreground = Brush(Theme.TextDim),
                ToolTip = prof.BuiltIn ? "Hide this preset (you can bring it back with Restore defaults)" : "Delete this custom profile"
            };
            delBtn.Click += delegate {
                Run(delegate {
                    ProfileStore.DeleteProfile(library.Root, captured);
                    if (string.Equals(editingProfileId, captured.Id, StringComparison.OrdinalIgnoreCase)) editingProfileId = null;
                    ForgeAudio.Play(ForgeSound.ToggleOff);
                    ActivityLog.Record(library.Root, "PROFILE_DELETE", captured.Name);
                    RefreshTools();
                    Say(captured.BuiltIn
                        ? "Removed preset \"" + captured.Name + "\" (click Restore defaults anytime to bring it back)."
                        : "Deleted profile \"" + captured.Name + "\".");
                });
            };
            btns.Children.Add(delBtn);
            row.Children.Add(btns);

            var text = new StackPanel { Margin = new Thickness(14, 9, 10, 9) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock { Text = prof.Name, Foreground = Brush(Theme.Text), FontWeight = FontWeights.SemiBold, FontSize = Theme.FontLabel, VerticalAlignment = VerticalAlignment.Center });
            string pillText = prof.BuiltIn ? "Preset" : (!string.IsNullOrEmpty(prof.OverridesBuiltInId) ? "Edited" : "Custom");
            head.Children.Add(Pill(pillText, Theme.TextDim, Theme.PanelRaised, prof.BuiltIn ? "Built-in preset" : "Saved profile"));
            text.Children.Add(head);
            text.Children.Add(new TextBlock { Text = prof.Description ?? "", Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            row.Children.Add(text);
            container.Children.Add(card);

            if (isEditing && ready) {
                var edCard = new Border {
                    Background = Brush(Theme.PanelDeep),
                    BorderBrush = Brush(Theme.EdgeSoft),
                    BorderThickness = new Thickness(1, 0, 1, 1),
                    CornerRadius = new CornerRadius(0, 0, 8, 8),
                    Padding = new Thickness(14, 10, 14, 10),
                    Margin = new Thickness(8, 0, 8, 0)
                };
                var edStack = new StackPanel();
                var nameRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
                nameRow.Children.Add(new TextBlock { Text = "Name:", Width = 86, Foreground = Brush(Theme.TextMuted), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center });
                var nameBox = new TextBox { Text = captured.Name ?? "", MaxLength = 48, Padding = new Thickness(7, 4, 7, 4), FontSize = Theme.FontButton };
                nameRow.Children.Add(nameBox);
                edStack.Children.Add(nameRow);

                var descRow = new DockPanel { Margin = new Thickness(0, 0, 0, 8) };
                descRow.Children.Add(new TextBlock { Text = "Description:", Width = 86, Foreground = Brush(Theme.TextMuted), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center });
                var descBox = new TextBox { Text = captured.Description ?? "", MaxLength = 240, Padding = new Thickness(7, 4, 7, 4), FontSize = Theme.FontControl };
                descRow.Children.Add(descBox);
                edStack.Children.Add(descRow);

                var foot = new DockPanel();
                var footBtns = new StackPanel { Orientation = Orientation.Horizontal };
                DockPanel.SetDock(footBtns, Dock.Right);
                var recaptureChk = new CheckBox {
                    Content = "Overwrite with my current active mods & INI settings",
                    Foreground = Brush(Theme.TextMuted),
                    FontSize = Theme.FontNote,
                    VerticalAlignment = VerticalAlignment.Center
                };
                var cancelEd = new Button { Content = "Cancel", Padding = new Thickness(10, 4, 10, 4), FontSize = Theme.FontNote, Margin = new Thickness(0, 0, 6, 0) };
                cancelEd.Click += delegate {
                    editingProfileId = null;
                    RefreshTools();
                };
                var saveEd = new Button {
                    Content = "Save changes",
                    Padding = new Thickness(12, 4, 12, 4),
                    FontSize = Theme.FontNote,
                    BorderBrush = Brush(Theme.Text),
                    Foreground = Brush(Theme.Ink),
                    Background = Brush(Theme.Text),
                    FontWeight = FontWeights.SemiBold
                };
                saveEd.Click += delegate {
                    Run(delegate {
                        bool recapture = recaptureChk.IsChecked == true;
                        var saved = ProfileStore.UpdateProfile(library.Root, captured, nameBox.Text, descBox.Text, recapture, library, settingsStore);
                        editingProfileId = null;
                        ForgeAudio.Play(ForgeSound.ForgeImport);
                        ActivityLog.Record(library.Root, "PROFILE_EDIT", saved.Name + (recapture ? " (recaptured)" : ""));
                        RefreshTools();
                        Say("Saved profile \"" + saved.Name + "\"" + (recapture ? " with current mods & settings." : "."));
                    });
                };
                footBtns.Children.Add(cancelEd);
                footBtns.Children.Add(saveEd);
                foot.Children.Add(footBtns);
                foot.Children.Add(recaptureChk);
                edStack.Children.Add(foot);
                edCard.Child = edStack;
                container.Children.Add(edCard);
            }
            return container;
        }

        FrameworkElement BuildHealthRow(HealthCheckItem item) {
            var row = new DockPanel { LastChildFill = true };
            string dotColor = item.Severity == HealthSeverity.Error ? Theme.Error : item.Severity == HealthSeverity.Warn ? Theme.Warn : Theme.Ok;
            string fgColor = item.Severity == HealthSeverity.Error ? Theme.ErrorText : item.Severity == HealthSeverity.Warn ? Theme.WarnText : Theme.OkText;
            string bgColor = item.Severity == HealthSeverity.Error ? Theme.ErrorBg : item.Severity == HealthSeverity.Warn ? Theme.WarnBg : Theme.OkBg;
            string badge = item.Severity == HealthSeverity.Error ? "Issue" : item.Severity == HealthSeverity.Warn ? "Warning" : "";
            row.Children.Add(new Border {
                Width = 8, Height = 8, CornerRadius = new CornerRadius(Theme.RadiusChip),
                Background = Brush(dotColor),
                VerticalAlignment = VerticalAlignment.Top,
                Margin = new Thickness(0, 5, 10, 0)
            });
            var text = new StackPanel();
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock { Text = item.Title, Foreground = Brush(Theme.Text), FontSize = Theme.FontButton, FontWeight = FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center });
            if (!string.IsNullOrEmpty(badge)) head.Children.Add(Pill(badge, fgColor, bgColor, item.Detail));
            text.Children.Add(head);
            text.Children.Add(new TextBlock { Text = item.Detail, Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brush(Theme.Clear),
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(2, 9, 2, 9)
            };
        }

        void SaveCustomProfile() {
            if (library == null || settingsStore == null) return;
            var box = Find<TextBox>("ProfileNameBox");
            string name = box.Text.Trim();
            if (string.IsNullOrEmpty(name)) name = "My Setup";
            var snap = ProfileStore.SnapshotCurrent(name, library, settingsStore);
            ProfileStore.SaveCustom(library.Root, snap);
            ActivityLog.Record(library.Root, "PROFILE_SAVE", snap.Name);
            box.Clear();
            RefreshTools();
            Say("Saved custom profile \"" + snap.Name + "\".");
        }

        void ImportCustomProfile() {
            if (library == null) return;
            var dlg = new OpenFileDialog { Filter = "Nioh 3 Mod Forge Profile (*.json)|*.json|All files|*.*" };
            if (dlg.ShowDialog(Window) != true) return;
            var imported = ProfileStore.ImportFromFile(library.Root, dlg.FileName);
            ActivityLog.Record(library.Root, "PROFILE_IMPORT", imported.Name);
            RefreshTools();
            Say("Imported custom profile \"" + imported.Name + "\".");
        }

        void CreateSupportBundle() {
            if (library == null) return;
            ActivityLog.Record(library.Root, "SUPPORT_ZIP", "Creating support bundle");
            var res = DiagnosticsBundle.CreateSupportZip(library.Root, library, keybindStore, null);
            Say(res.Message);
            try { Process.Start("explorer.exe", "/select,\"" + res.ZipPath + "\""); } catch { }
        }

        void ReportIssue() {
            ReportIssueOrCrash(null, "Report issue");
        }

        void ReportCrash() {
            var crash = pendingCrash;
            ReportIssueOrCrash(crash, "crash banner Report button");
            CrashGuard.ClearPendingCrash(settingsPath);
            ShowCrashBanner(null, false);
        }

        // Report window = the in-game Report box: type the problem, Send, see "Sent. Thank you! Reference X" or "Not sent: ...".
        // Same endpoint / JSON / install id as the game (ReportSender), so it lands in the same inbox.
        void ReportIssueOrCrash(CrashRecord crash, string button) {
            string root = library != null ? library.Root : null;
            var origin = new ReportSender.Origin { Window = crash != null ? "Report this Mod Forge crash window" : "Report a problem window", Button = button, Settings = settingsPath };
            ActivityLog.Record(root, "REPORT_OPEN", origin.ToString());
            var lib = library;
            var keys = keybindStore;
            var dlg = new Window {
                Title = "Report a problem", Owner = Window, WindowStartupLocation = WindowStartupLocation.CenterOwner,
                Width = 520, SizeToContent = SizeToContent.Height, ResizeMode = ResizeMode.NoResize,
                Background = Brush(Theme.Dialog), Foreground = Brush(Theme.Text)
            };
            var stack = new StackPanel { Margin = new Thickness(18) };
            stack.Children.Add(new TextBlock { Text = crash != null ? "Report this Mod Forge crash" : "Report a problem", FontSize = Theme.FontWarning, FontWeight = FontWeights.SemiBold });
            stack.Children.Add(new TextBlock {
                Text = "Goes straight to the mod team, the same way as the Report box in the game's mod menu.",
                FontSize = Theme.FontNote, Foreground = Brush(Theme.TextDim), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 6, 0, 12)
            });
            Func<string, TextBlock> label = t => new TextBlock { Text = t, FontSize = Theme.FontNote, Foreground = Brush(Theme.TextMuted), Margin = new Thickness(0, 0, 0, 4) };
            stack.Children.Add(label("What is it about?"));
            var cat = new ComboBox { FontSize = Theme.FontControl, Margin = new Thickness(0, 0, 0, 10) };
            foreach (string c in ReportSender.Categories) cat.Items.Add(c);
            cat.SelectedIndex = crash != null ? Array.IndexOf(ReportSender.Categories, "Mod Forge app") : 0;
            stack.Children.Add(cat);
            stack.Children.Add(label("What went wrong? (what you did, what you expected, what happened)"));
            var box = new TextBox {
                AcceptsReturn = true, TextWrapping = TextWrapping.Wrap, MaxLength = 900, Height = 130, Padding = new Thickness(8, 6, 8, 6), FontSize = Theme.FontControl,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Background = Brush(Theme.Panel), Foreground = Brush(Theme.Text), BorderBrush = Brush(Theme.EdgeSoft), CaretBrush = Brush(Theme.Accent)
            };
            stack.Children.Add(box);
            var count = new TextBlock { Text = "0 / 900", FontSize = Theme.FontTiny, Foreground = Brush(Theme.TextFaint), HorizontalAlignment = HorizontalAlignment.Right };
            stack.Children.Add(count);
            stack.Children.Add(label("Contact (optional, only if you want a reply: Discord or Nexus name)"));
            var contact = new TextBox {
                MaxLength = 80, Padding = new Thickness(8, 5, 8, 5), FontSize = Theme.FontControl, Margin = new Thickness(0, 0, 0, 10),
                Background = Brush(Theme.Panel), Foreground = Brush(Theme.Text), BorderBrush = Brush(Theme.EdgeSoft), CaretBrush = Brush(Theme.Accent)
            };
            stack.Children.Add(contact);
            var share = new CheckBox {
                IsChecked = prefs.ShareDiagnosticData, Foreground = Brush(Theme.Text), FontSize = Theme.FontNote,
                Content = new TextBlock { Text = "Attach logs and diagnostics (needed to send). Your Windows user name, PC name and Steam id are removed.", TextWrapping = TextWrapping.Wrap, Width = 450 }
            };
            stack.Children.Add(share);
            var included = new TextBlock {
                Text = "Included: preparing the list of what will be sent...", FontSize = Theme.FontSmall, Foreground = Brush(Theme.TextDim), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 8, 0, 0)
            };
            stack.Children.Add(included);
            string previewText = null;
            System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                string pv;
                try { pv = ReportSender.Prepare(root, lib, keys, crash, null, origin).Preview; }
                catch (Exception ex) { pv = "Included: system + game build, mods, last launch, activity log, crash logs, file list, configs and logs (preview failed: " + ex.Message + ")"; }
                dlg.Dispatcher.BeginInvoke(new Action(delegate { previewText = pv; included.Text = pv; }));
            });
            var status = new TextBlock { FontSize = Theme.FontControl, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 12, 0, 0), Foreground = Brush(Theme.TextMuted) };
            stack.Children.Add(status);
            var btns = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 14, 0, 0) };
            var closeB = new Button { Content = "Close", Padding = new Thickness(12, 6, 12, 6), FontSize = Theme.FontControl, Margin = new Thickness(0, 0, 8, 0) };
            var sendB = new Button {
                Content = "Send", Padding = new Thickness(18, 6, 18, 6), FontSize = Theme.FontControl, FontWeight = FontWeights.SemiBold,
                Background = Brush(Theme.Text), BorderBrush = Brush(Theme.Text), Foreground = Brush(Theme.Ink)
            };
            btns.Children.Add(closeB);
            btns.Children.Add(sendB);
            stack.Children.Add(btns);
            dlg.Content = stack;

            bool sending = false, sent = false;
            Action refresh = delegate {
                count.Text = box.Text.Length + " / 900";
                sendB.IsEnabled = !sending && !sent && box.Text.Trim().Length > 0 && share.IsChecked == true;
                if (!sending && !sent && status.Tag == null)
                    status.Text = share.IsChecked != true ? "Tick 'Attach logs and diagnostics' to send (like 'Share data' in the game menu)."
                        : box.Text.Trim().Length == 0 ? "Type what went wrong first." : "";
            };
            box.TextChanged += delegate { status.Tag = null; refresh(); };
            share.Checked += delegate { status.Tag = null; refresh(); };
            share.Unchecked += delegate { status.Tag = null; refresh(); };
            closeB.Click += delegate { dlg.Close(); };
            dlg.Closing += delegate(object o, System.ComponentModel.CancelEventArgs e) { if (sending) e.Cancel = true; };
            sendB.Click += delegate {
                if (sending || sent) return;
                sending = true;
                status.Tag = 1;
                status.Text = "Sending (report, then the logs bundle)...";
                status.Foreground = Brush(Theme.TextMuted);
                refresh();
                closeB.IsEnabled = false;
                string c = Convert.ToString(cat.SelectedItem), t = box.Text, who = contact.Text;
                bool sh = share.IsChecked == true;
                System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                    ReportSender.Result r;
                    try { r = ReportSender.Send(root, lib, keys, c, t, who, crash, sh, origin, previewText); }
                    catch (Exception ex) { r = new ReportSender.Result { Status = "Not sent: " + ex.Message }; }
                    dlg.Dispatcher.BeginInvoke(new Action(delegate {
                        sending = false;
                        sent = r.Ok;
                        closeB.IsEnabled = true;
                        status.Text = r.Status;
                        status.Foreground = Brush(r.Ok ? Theme.OkTextSent : Theme.ErrorTextSent);
                        refresh();
                        if (r.Ok) sendB.Content = "Sent";
                        Say(r.Status);
                    }));
                });
            };
            refresh();
            box.Focus();
            dlg.ShowDialog();
        }

        bool emergencyCaptureRunning;

        void StartEmergencyFreezeCapture() {
            if (library == null) { Say("Choose the game folder first."); return; }
            if (emergencyCaptureRunning) { Say("Emergency freeze capture is already running."); return; }

            var dlg = new Window {
                Title = "Emergency Boot / Freeze Capture (30s)",
                Owner = Window,
                WindowStartupLocation = WindowStartupLocation.CenterOwner,
                Width = 470,
                Height = 265,
                ResizeMode = ResizeMode.NoResize,
                Background = Brush(Theme.Dialog),
                Foreground = Brush(Theme.Text)
            };
            bool start = false;
            string noteText = "";
            var stack = new StackPanel { Margin = new Thickness(18) };
            stack.Children.Add(new TextBlock {
                Text = "Emergency boot / freeze capture (30s)",
                FontSize = Theme.FontWarning, FontWeight = FontWeights.SemiBold, Foreground = Brush(Theme.Text)
            });
            stack.Children.Add(new TextBlock {
                Text = "Launches Nioh 3 (or attaches if already frozen), monitors for 30 seconds (stopping early on crash or Fatal Error popup), scrubs your Windows username, saves a local backup, and auto-uploads a diagnostic report.",
                FontSize = Theme.FontNote, Foreground = Brush(Theme.TextDim), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 6, 0, 10)
            });
            stack.Children.Add(new TextBlock { Text = "Optional short note (what happened?):", FontSize = Theme.FontNote, Foreground = Brush(Theme.TextMuted), Margin = new Thickness(0, 0, 0, 4) });
            var noteBox = new TextBox {
                Text = "", MaxLength = 300, Padding = new Thickness(8, 6, 8, 6), FontSize = Theme.FontControl,
                Background = Brush(Theme.Panel), Foreground = Brush(Theme.Text), BorderBrush = Brush(Theme.EdgeSoft), CaretBrush = Brush(Theme.Accent)
            };
            stack.Children.Add(noteBox);
            var btns = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 14, 0, 0) };
            var cancelB = new Button { Content = "Cancel", Padding = new Thickness(12, 6, 12, 6), FontSize = Theme.FontControl, Margin = new Thickness(0, 0, 8, 0) };
            cancelB.Click += delegate { dlg.Close(); };
            var goB = new Button {
                Content = "Launch & capture (30s)", Padding = new Thickness(14, 6, 14, 6), FontSize = Theme.FontControl, FontWeight = FontWeights.SemiBold,
                Background = Brush(Theme.Text), BorderBrush = Brush(Theme.Text), Foreground = Brush(Theme.Ink)
            };
            goB.Click += delegate { start = true; noteText = noteBox.Text; dlg.Close(); };
            btns.Children.Add(cancelB);
            btns.Children.Add(goB);
            stack.Children.Add(btns);
            dlg.Content = stack;
            noteBox.Focus();
            dlg.ShowDialog();
            if (!start) return;

            emergencyCaptureRunning = true;
            var capBtn = Find<Button>("ToolsEmergencyCaptureBtn");
            if (capBtn != null) { capBtn.IsEnabled = false; capBtn.Content = "Capturing (30s)..."; }
            string capRoot = library.Root;
            var capLaunch = launchSettings ?? LaunchSettings.Load(settingsPath);
            var capLib = library;
            string finalNote = string.IsNullOrWhiteSpace(noteText)
                ? "Emergency boot/freeze capture (30s)"
                : ("Emergency capture (30s): " + noteText.Trim());
            Say("Emergency Capture started — launching Nioh 3 and monitoring for 30 seconds...");
            ActivityLog.Record(capRoot, "EMERGENCY_CAPTURE_START", finalNote);

            System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                string launchState = "unknown";
                string procSummary = "not running";
                var timeline = new List<string>();
                var loadedMods = new List<string>();
                try {
                    int pid = 0;
                    var existing = Process.GetProcessesByName("Nioh3");
                    if (existing.Length > 0) {
                        pid = existing[0].Id;
                        launchState = "attached to already-running Nioh3.exe (PID " + pid + ")";
                    } else {
                        string capLaunchErr = GameLauncher.Start(GameLauncher.Plan(capLaunch, capRoot));
                        if (capLaunchErr != null) timeline.Add("launch failed: " + capLaunchErr);
                        for (int w = 0; w < 45 && capLaunchErr == null; w++) {
                            var ps = Process.GetProcessesByName("Nioh3");
                            if (ps.Length > 0) { pid = ps[0].Id; break; }
                            System.Threading.Thread.Sleep(1000);
                        }
                        launchState = pid > 0 ? ("launched via " + GameLauncher.MethodLabel(capLaunch.Method) + " (PID " + pid + ")") : "Nioh3.exe did not start within 45s";
                    }

                    if (pid > 0) {
                        for (int s = 1; s <= 30; s++) {
                            Process proc = null;
                            try { proc = Process.GetProcessById(pid); } catch { }
                            if (proc == null || proc.HasExited) {
                                timeline.Add("t=" + s + "s: EXITED");
                                procSummary = "exited early at t=" + s + "s";
                                break;
                            }
                            var dlgs = DiagnosticsBundle.FindFatalDialogs(pid);
                            double wsMb = Math.Round(proc.WorkingSet64 / 1048576.0, 1);
                            double cpuS = 0;
                            try { cpuS = Math.Round(proc.TotalProcessorTime.TotalSeconds, 2); } catch { }
                            bool resp = true;
                            try { resp = proc.Responding; } catch { }
                            int thrs = 0;
                            try { thrs = proc.Threads.Count; } catch { }
                            string line = "t=" + s + "s: alive responding=" + resp + " cpu=" + cpuS + "s ws=" + wsMb + "MB threads=" + thrs;
                            if (dlgs.Count > 0) {
                                line += " DIALOG=" + string.Join(" | ", dlgs.ToArray());
                                timeline.Add(line);
                                procSummary = "FATAL/ERROR DIALOG at t=" + s + "s: " + string.Join(" | ", dlgs.ToArray());
                                break;
                            }
                            if (s == 1 || (s % 5) == 0 || s == 30 || !resp) timeline.Add(line);
                            int secSnap = s;
                            if ((s % 5) == 0 || s == 1) {
                                Window.Dispatcher.BeginInvoke(new Action(delegate {
                                    Say("Emergency Capture: monitoring Nioh3.exe (" + secSnap + "/30s)...");
                                }));
                            }
                            if (s == 30) {
                                procSummary = "still running at t=30s (responding=" + resp + ", cpu=" + cpuS + "s, ws=" + wsMb + "MB, threads=" + thrs + ")";
                                try {
                                    foreach (ProcessModule m in proc.Modules) {
                                        string fn = m.FileName ?? "";
                                        string mn = m.ModuleName ?? "";
                                        if (fn.StartsWith(capRoot, StringComparison.OrdinalIgnoreCase)
                                            || mn.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)
                                            || mn.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase)
                                            || mn.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase)) {
                                            loadedMods.Add(mn + " (" + m.ModuleMemorySize + " B)");
                                        }
                                    }
                                } catch { }
                            }
                            System.Threading.Thread.Sleep(1000);
                        }
                    }

                    var payload = DiagnosticsBundle.BuildEmergencyFreezePayload(
                        capRoot, capLib, finalNote, launchState, procSummary, timeline, loadedMods);
                    string reply;
                    bool uploaded = DiagnosticsBundle.SubmitEmergencyFreezeReport(payload.JsonBody, out reply);
                    ActivityLog.Record(capRoot, "EMERGENCY_CAPTURE_DONE", (uploaded ? "UPLOADED " : "LOCAL_ONLY ") + Path.GetFileName(payload.LocalReportPath) + (uploaded ? "" : " (" + reply + ")"));

                    Window.Dispatcher.BeginInvoke(new Action(delegate {
                        emergencyCaptureRunning = false;
                        if (capBtn != null) { capBtn.IsEnabled = library != null; capBtn.Content = "Freeze Capture (30s)"; }
                        if (uploaded) {
                            ForgeAudio.Play(ForgeSound.ForgeImport);
                            Say("Emergency report uploaded automatically! Local backup: " + Path.GetFileName(payload.LocalReportPath));
                        } else {
                            ForgeAudio.Play(ForgeSound.Warn);
                            Say("Upload failed (" + reply + ") — local scrubbed report saved: " + Path.GetFileName(payload.LocalReportPath));
                        }
                    }));
                } catch (Exception ex) {
                    Window.Dispatcher.BeginInvoke(new Action(delegate {
                        emergencyCaptureRunning = false;
                        if (capBtn != null) { capBtn.IsEnabled = library != null; capBtn.Content = "Freeze Capture (30s)"; }
                        ForgeAudio.Play(ForgeSound.Warn);
                        Say("Emergency Capture error: " + ex.Message);
                    }));
                }
            });
        }
    }
}
