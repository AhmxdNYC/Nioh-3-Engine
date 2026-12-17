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
            Find<Button>("HeaderReportBtn").Click += delegate { Run(ReportIssue); };
            Find<Button>("ToolsReportBtn").Click += delegate { Run(ReportIssue); };
            Find<Button>("SaveProfileBtn").Click += delegate { Run(SaveCustomProfile); };
            Find<Button>("ImportProfileBtn").Click += delegate { Run(ImportCustomProfile); };
            Find<Button>("RestoreBuiltInsBtn").Click += delegate { Run(RestoreBuiltInProfiles); };
            Find<Button>("RunHealthCheckBtn").Click += delegate { Run(delegate { RefreshTools(); Say("Health check refreshed."); }); };
            Find<Button>("ToolsEmergencyCaptureBtn").Click += delegate { Run(StartEmergencyFreezeCapture); };
            Find<Button>("CreateSupportZipBtn").Click += delegate { Run(CreateSupportBundle); };
            Find<Button>("CreateSnapshotBtn").Click += delegate { Run(CreateSaveSnapshot); };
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
                    if (library != null) {
                        string updater = Path.Combine(library.Root, "Nioh3Updater.exe");
                        if (File.Exists(updater) && !AtomicIo.IsLink(updater)) {
                            try {
                                ActivityLog.Record(library.Root, "AUTO_UPDATE_LAUNCH", "Mod v" + latestUpdate.LatestVersion + " via Nioh3Updater.exe");
                                Process.Start(new ProcessStartInfo(updater) { WorkingDirectory = library.Root, UseShellExecute = true });
                                Say("Auto-update started: launched Nioh3Updater.exe for v" + latestUpdate.LatestVersion + ".");
                            } catch { }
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
                    : ("Installed: v" + instMod + (latestUpdate != null ? "  ·  Up to date" : "  ·  Click Check Mod Updates to look for releases."));
                modStatusTxt.Foreground = Brush(modUp ? "#F6D86B" : "#A8A093");
            }
            if (installModBtn != null) {
                installModBtn.Visibility = modUp ? Visibility.Visible : Visibility.Collapsed;
                if (modUp) installModBtn.Content = "Update Mods (v" + latestUpdate.LatestVersion + ")";
            }
            if (forgeStatusTxt != null) {
                forgeStatusTxt.Text = forgeUp
                    ? ("Update available: v" + latestForgeUpdate.LatestVersion + "  (installed: v" + instForge + ")"
                        + (!string.IsNullOrEmpty(stagedSelfUpdatePath) ? " — downloaded & ready to restart" : ""))
                    : ("Installed: v" + instForge + (latestForgeUpdate != null ? "  ·  Up to date" : "  ·  Click Check Forge Updates to look for releases."));
                forgeStatusTxt.Foreground = Brush(forgeUp ? "#F6D86B" : "#A8A093");
            }
            if (installForgeBtn != null) {
                installForgeBtn.Visibility = forgeUp ? Visibility.Visible : Visibility.Collapsed;
                if (forgeUp) installForgeBtn.Content = !string.IsNullOrEmpty(stagedSelfUpdatePath) ? "Restart & Update Forge" : ("Update Forge (v" + latestForgeUpdate.LatestVersion + ")");
            }

            // Footer button state
            if (hdrBtn != null) {
                if (modUp && forgeUp) {
                    hdrBtn.Content = "2 Updates";
                    hdrBtn.BorderBrush = Brush("#F6D86B");
                    hdrBtn.Foreground = Brush("#F6D86B");
                } else if (modUp) {
                    hdrBtn.Content = "Update v" + latestUpdate.LatestVersion;
                    hdrBtn.BorderBrush = Brush("#F6D86B");
                    hdrBtn.Foreground = Brush("#F6D86B");
                } else if (forgeUp) {
                    hdrBtn.Content = "Update Forge v" + latestForgeUpdate.LatestVersion;
                    hdrBtn.BorderBrush = Brush("#F6D86B");
                    hdrBtn.Foreground = Brush("#F6D86B");
                } else {
                    hdrBtn.Content = "Check updates";
                    hdrBtn.BorderBrush = Brush("#3A3024");
                    hdrBtn.Foreground = Brush("#F0EAE0");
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
                bool hasUpdater = library != null && File.Exists(Path.Combine(library.Root, "Nioh3Updater.exe"));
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
                    Foreground = Brush("#C4BEB0"), FontSize = 12
                });
                return;
            }
            foreach (string h in info.Highlights) {
                body.Children.Add(new TextBlock {
                    Text = "• " + h,
                    Foreground = Brush("#ECE8DE"), FontSize = 12, TextWrapping = TextWrapping.Wrap,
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
                Say("Close Nioh 3 before updating mod files.");
                return;
            }
            if (library != null) {
                string updater = Path.Combine(library.Root, "Nioh3Updater.exe");
                if (File.Exists(updater) && !AtomicIo.IsLink(updater)) {
                    ActivityLog.Record(library.Root, "MOD_UPDATE_LAUNCH", "Nioh3Updater.exe");
                    Process.Start(new ProcessStartInfo(updater) { WorkingDirectory = library.Root, UseShellExecute = true });
                    Say("Launched Nioh3Updater.exe to update your mod suite.");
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
                btn.Background = Brush("#2A2012");
                btn.BorderBrush = Brush("#F2A93B");
                btn.Foreground = Brush("#F2D25A");
                btn.ToolTip = "Return sidelined mod loader files with SHA256 verification";
            } else {
                btn.Content = "Launch Vanilla";
                btn.Background = Brush("#1C1814");
                btn.BorderBrush = Brush("#2A241C");
                btn.Foreground = Brush("#ECE8DE");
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
                Process.Start(new ProcessStartInfo("steam://rungameid/3681010") { UseShellExecute = true });
                Say(entered.Message + " Launching clean vanilla through Steam.");
            } else {
                Say(entered.Message);
            }
        }

        public void RefreshTools() {
            UpdateVanillaButton();
            RenderDualUpdateUi();
            var profRows = Find<StackPanel>("ProfilesRows");
            var healthRows = Find<StackPanel>("HealthRows");
            var snapRows = Find<StackPanel>("SnapshotRows");
            var healthSum = Find<TextBlock>("HealthSummary");
            var snapPathTxt = Find<TextBlock>("SnapshotPathText");
            profRows.Children.Clear();
            healthRows.Children.Clear();
            snapRows.Children.Clear();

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
                healthSum.Foreground = Brush(report.ErrorCount > 0 ? "#F26D5A" : report.WarningCount > 0 ? "#F2A93B" : "#C4BEB0");
                foreach (var it in report.Items) {
                    healthRows.Children.Add(BuildHealthRow(it));
                }
            }

            // 3. Save Snapshots
            string saveRoot = SaveSnapshotStore.DefaultSaveRoot();
            bool saveFound = Directory.Exists(saveRoot);
            Find<Button>("CreateSnapshotBtn").IsEnabled = saveFound;
            snapPathTxt.Text = saveFound
                ? "Save folder: " + saveRoot
                : "Nioh 3 save folder not found yet (" + saveRoot + ").";
            var snaps = SaveSnapshotStore.List();
            if (snaps.Count == 0) {
                snapRows.Children.Add(new TextBlock {
                    Text = "No snapshots yet. Enter an optional label and click Take Snapshot.",
                    Foreground = Brush("#8C8678"), FontSize = 12, Margin = new Thickness(2, 4, 2, 2)
                });
            } else {
                foreach (var snap in snaps.Take(12)) {
                    snapRows.Children.Add(BuildSnapshotRow(snap));
                }
            }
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
            var container = new StackPanel { Margin = new Thickness(0, 0, 0, 6) };
            var row = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = row,
                CornerRadius = new CornerRadius(3),
                BorderThickness = new Thickness(1)
            };
            AttachRowHover(card,
                isEditing ? "#221A12" : "#15110E",
                isEditing ? "#C8A858" : "#2A221A",
                "#221B15",
                "#A88B4A");
            row.Children.Add(new Border { Width = 4, Background = Brush(prof.BuiltIn ? "#A89A6C" : "#F6D86B"), CornerRadius = new CornerRadius(2, 0, 0, 2) });

            var btns = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 6, 10, 6) };
            DockPanel.SetDock(btns, Dock.Right);
            var captured = prof;
            var applyBtn = new Button { Content = "Apply", Padding = new Thickness(12, 4, 12, 4), FontSize = 12, IsEnabled = ready, BorderBrush = Brush("#C8A858"), Foreground = Brush("#F6D86B") };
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
                FontSize = 12,
                IsEnabled = ready,
                Margin = new Thickness(6, 0, 0, 0),
                BorderBrush = Brush(isEditing ? "#F6D86B" : "#3A3024"),
                Foreground = Brush(isEditing ? "#F6D86B" : "#ECE4D4")
            };
            editBtn.Click += delegate {
                ForgeAudio.Play(ForgeSound.Tab);
                editingProfileId = isEditing ? null : captured.Id;
                RefreshTools();
            };
            btns.Children.Add(editBtn);

            var exportBtn = new Button { Content = "Export", Padding = new Thickness(8, 4, 8, 4), FontSize = 12, Margin = new Thickness(6, 0, 0, 0) };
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
                FontSize = 12,
                IsEnabled = ready,
                Margin = new Thickness(6, 0, 0, 0),
                Foreground = Brush("#D48A78"),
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

            var text = new StackPanel { Margin = new Thickness(12, 7, 10, 7) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock { Text = prof.Name, Foreground = Brush("#F5EFE3"), FontWeight = FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center });
            string pillText = prof.BuiltIn ? "PRESET" : (!string.IsNullOrEmpty(prof.OverridesBuiltInId) ? "EDITED" : "CUSTOM");
            head.Children.Add(Pill(pillText, prof.BuiltIn ? "#A89A6C" : "#F6D86B", "#1C1712", prof.BuiltIn ? "Built-in preset" : "Saved profile"));
            text.Children.Add(head);
            text.Children.Add(new TextBlock { Text = prof.Description ?? "", Foreground = Brush("#A8A093"), FontSize = 12, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            row.Children.Add(text);
            container.Children.Add(card);

            if (isEditing && ready) {
                var edCard = new Border {
                    Background = Brush("#1C150F"),
                    BorderBrush = Brush("#8E723C"),
                    BorderThickness = new Thickness(1, 0, 1, 1),
                    CornerRadius = new CornerRadius(0, 0, 4, 4),
                    Padding = new Thickness(14, 10, 14, 10),
                    Margin = new Thickness(8, 0, 8, 0)
                };
                var edStack = new StackPanel();
                var nameRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
                nameRow.Children.Add(new TextBlock { Text = "Name:", Width = 86, Foreground = Brush("#C8A858"), FontSize = 12, VerticalAlignment = VerticalAlignment.Center });
                var nameBox = new TextBox { Text = captured.Name ?? "", MaxLength = 48, Padding = new Thickness(7, 4, 7, 4), FontSize = 13 };
                nameRow.Children.Add(nameBox);
                edStack.Children.Add(nameRow);

                var descRow = new DockPanel { Margin = new Thickness(0, 0, 0, 8) };
                descRow.Children.Add(new TextBlock { Text = "Description:", Width = 86, Foreground = Brush("#C8A858"), FontSize = 12, VerticalAlignment = VerticalAlignment.Center });
                var descBox = new TextBox { Text = captured.Description ?? "", MaxLength = 240, Padding = new Thickness(7, 4, 7, 4), FontSize = 12.5 };
                descRow.Children.Add(descBox);
                edStack.Children.Add(descRow);

                var foot = new DockPanel();
                var footBtns = new StackPanel { Orientation = Orientation.Horizontal };
                DockPanel.SetDock(footBtns, Dock.Right);
                var recaptureChk = new CheckBox {
                    Content = "Overwrite with my current active mods & INI settings",
                    Foreground = Brush("#D4CCC0"),
                    FontSize = 12,
                    VerticalAlignment = VerticalAlignment.Center
                };
                var cancelEd = new Button { Content = "Cancel", Padding = new Thickness(10, 4, 10, 4), FontSize = 12, Margin = new Thickness(0, 0, 6, 0) };
                cancelEd.Click += delegate {
                    editingProfileId = null;
                    RefreshTools();
                };
                var saveEd = new Button {
                    Content = "Save changes",
                    Padding = new Thickness(12, 4, 12, 4),
                    FontSize = 12,
                    BorderBrush = Brush("#F6D86B"),
                    Foreground = Brush("#F6D86B"),
                    Background = Brush("#2D2112"),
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
            var row = new DockPanel { Background = Brush("#161212"), Margin = new Thickness(0, 0, 0, 4), LastChildFill = true };
            string color = item.Severity == HealthSeverity.Error ? "#F26D5A" : item.Severity == HealthSeverity.Warn ? "#F2A93B" : "#7CB369";
            string badge = item.Severity == HealthSeverity.Error ? "ISSUE" : item.Severity == HealthSeverity.Warn ? "WARN" : "OK";
            row.Children.Add(new Border { Width = 4, Background = Brush(color) });
            var text = new StackPanel { Margin = new Thickness(10, 5, 10, 5) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock { Text = item.Title, Foreground = Brush("#ECE8DE"), FontSize = 13, FontWeight = FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center });
            head.Children.Add(Pill(badge, color, "#1C1814", item.Detail));
            text.Children.Add(head);
            text.Children.Add(new TextBlock { Text = item.Detail, Foreground = Brush("#A8A295"), FontSize = 12, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 1, 0, 0) });
            row.Children.Add(text);
            return row;
        }

        FrameworkElement BuildSnapshotRow(SaveSnapshot snap) {
            var row = new DockPanel { Background = Brush("#161212"), Margin = new Thickness(0, 0, 0, 4), LastChildFill = true };
            row.Children.Add(new Border { Width = 4, Background = Brush("#A89A6C") });
            var captured = snap;
            var restoreBtn = new Button { Content = "Restore", Padding = new Thickness(10, 4, 10, 4), FontSize = 12, Margin = new Thickness(8, 6, 10, 6), VerticalAlignment = VerticalAlignment.Center };
            DockPanel.SetDock(restoreBtn, Dock.Right);
            restoreBtn.Click += delegate {
                Run(delegate {
                    var res = SaveSnapshotStore.Restore(captured);
                    ActivityLog.Record(library != null ? library.Root : null, "SNAPSHOT_RESTORE", res.Message);
                    RefreshTools();
                    Say(res.Message);
                });
            };
            row.Children.Add(restoreBtn);
            var text = new StackPanel { Margin = new Thickness(10, 6, 8, 6) };
            text.Children.Add(new TextBlock { Text = snap.Label, Foreground = Brush("#ECE8DE"), FontWeight = FontWeights.SemiBold, FontSize = 13 });
            text.Children.Add(new TextBlock {
                Text = snap.CreatedUtc + " UTC  ·  " + snap.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(snap.TotalBytes),
                Foreground = Brush("#A8A295"), FontSize = 12, Margin = new Thickness(0, 1, 0, 0)
            });
            row.Children.Add(text);
            return row;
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
            ReportIssueOrCrash(null);
        }

        void ReportCrash() {
            var crash = pendingCrash;
            ReportIssueOrCrash(crash);
            CrashGuard.ClearPendingCrash(settingsPath);
            ShowCrashBanner(null, false);
        }

        void ReportIssueOrCrash(CrashRecord crash) {
            bool isCrash = crash != null;
            string issueTitle = isCrash
                ? "[Nioh 3 Mod Forge] Crash: " + (crash.ExceptionType ?? "Unhandled Exception").Split('.').Last()
                : "[Nioh 3 Mod Forge] Mod / Launcher Issue";

            if (!prefs.ShareDiagnosticData) {
                string blankBody = isCrash
                    ? "### Crash Summary\n*(Diagnostic data sharing is Off — paste details or enable Share Diagnostic Data in Tools -> Forge Preferences to auto-attach scrubbed crash logs.)*\n"
                    : "### Issue Description\n*(Diagnostic data sharing is Off — no local logs or mod files were collected.)*\n";
                try { Clipboard.SetText(blankBody); } catch { }
                string blankUrl = "https://github.com/AhmxdNYC/Nioh-3-Engine/issues/new?title="
                    + Uri.EscapeDataString(issueTitle) + "&body=" + Uri.EscapeDataString(blankBody);
                try { Process.Start(new ProcessStartInfo(blankUrl) { UseShellExecute = true }); } catch { }
                Say("Diagnostic data sharing is Off — opened a blank issue report with no local logs attached.");
                return;
            }

            string zipPath = null;
            string md;
            if (library != null) {
                ActivityLog.Record(library.Root, isCrash ? "REPORT_CRASH" : "REPORT_ISSUE", "Building scrubbed report + support bundle");
                var res = DiagnosticsBundle.CreateSupportZip(library.Root, library, keybindStore, null);
                zipPath = res.ZipPath;
                md = DiagnosticsBundle.BuildIssueMarkdown(library.Root, library, keybindStore, Path.GetFileName(zipPath));
            } else {
                md = "### Environment\n- **OS:** " + Environment.OSVersion + "\n- **Game Folder:** Not connected yet\n";
            }
            if (isCrash) {
                md += "\n### Mod Forge Crash Report (" + crash.TimestampUtc + " UTC)\n"
                    + "- **Active Tab:** " + (crash.ActiveTab ?? "unknown") + "\n"
                    + "- **Exception:** `" + crash.ExceptionType + ": " + crash.Message + "`\n"
                    + "```\n" + (crash.StackTrace ?? "") + "\n```\n";
            }
            try { Clipboard.SetText(md); } catch { }
            string bodyArg = Uri.EscapeDataString(md.Length > 1800 ? md.Substring(0, 1800) + "\n..." : md);
            string url = "https://github.com/AhmxdNYC/Nioh-3-Engine/issues/new?title="
                + Uri.EscapeDataString(issueTitle) + "&body=" + bodyArg;
            try { Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); } catch { }
            if (!string.IsNullOrEmpty(zipPath)) {
                try { Process.Start("explorer.exe", "/select,\"" + zipPath + "\""); } catch { }
                Say("Scrubbed report copied, Support Zip revealed (" + Path.GetFileName(zipPath) + "), and GitHub issue page opened.");
            } else {
                Say("Scrubbed crash report copied and GitHub issue page opened.");
            }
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
                Background = Brush("#120F0D"),
                Foreground = Brush("#F4EFE6")
            };
            bool start = false;
            string noteText = "";
            var stack = new StackPanel { Margin = new Thickness(18) };
            stack.Children.Add(new TextBlock {
                Text = "Emergency Boot / Freeze Capture (30s)",
                FontSize = 15.5, FontWeight = FontWeights.Bold, Foreground = Brush("#F6D86B")
            });
            stack.Children.Add(new TextBlock {
                Text = "Launches Nioh 3 (or attaches if already frozen), monitors for 30 seconds (stopping early on crash or Fatal Error popup), scrubs your Windows username, saves a local backup, and auto-uploads a diagnostic report.",
                FontSize = 12, Foreground = Brush("#B8B0A0"), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 6, 0, 10)
            });
            stack.Children.Add(new TextBlock { Text = "Optional short note (what happened?):", FontSize = 12, Foreground = Brush("#D8CEBC"), Margin = new Thickness(0, 0, 0, 4) });
            var noteBox = new TextBox {
                Text = "", MaxLength = 300, Padding = new Thickness(8, 6, 8, 6), FontSize = 12.5,
                Background = Brush("#1B1612"), Foreground = Brush("#F7F1E5"), BorderBrush = Brush("#4A3B28"), CaretBrush = Brush("#F6D86B")
            };
            stack.Children.Add(noteBox);
            var btns = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 14, 0, 0) };
            var cancelB = new Button { Content = "Cancel", Padding = new Thickness(12, 6, 12, 6), FontSize = 12.5, Margin = new Thickness(0, 0, 8, 0) };
            cancelB.Click += delegate { dlg.Close(); };
            var goB = new Button {
                Content = "Launch & Capture (30s)", Padding = new Thickness(14, 6, 14, 6), FontSize = 12.5, FontWeight = FontWeights.SemiBold,
                Background = Brush("#2B1612"), BorderBrush = Brush("#C85B3C"), Foreground = Brush("#F6D86B")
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
                        try { Process.Start(new ProcessStartInfo("steam://rungameid/3681010") { UseShellExecute = true }); } catch { }
                        for (int w = 0; w < 45; w++) {
                            var ps = Process.GetProcessesByName("Nioh3");
                            if (ps.Length > 0) { pid = ps[0].Id; break; }
                            System.Threading.Thread.Sleep(1000);
                        }
                        launchState = pid > 0 ? ("launched via Steam (PID " + pid + ")") : "Nioh3.exe did not start within 45s";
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
                    ActivityLog.Record(capRoot, "EMERGENCY_CAPTURE_DONE", (uploaded ? "UPLOADED " : "LOCAL_ONLY ") + Path.GetFileName(payload.LocalReportPath));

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

        void CreateSaveSnapshot() {
            var box = Find<TextBox>("SnapshotLabelBox");
            var res = SaveSnapshotStore.Create(box.Text);
            ActivityLog.Record(library != null ? library.Root : null, "SNAPSHOT_CREATE", res.Message);
            box.Clear();
            RefreshTools();
            Say(res.Message);
        }
    }
}
