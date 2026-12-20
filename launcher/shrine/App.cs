using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using System.Globalization;
using Microsoft.Win32;

namespace Shrine {
    public sealed partial class Desktop {
        public readonly Window Window;
        Library library;
        SettingsStore settingsStore;
        KeybindStore keybindStore;
        readonly Names names = new Names(null);
        readonly ModIcons modIcons = new ModIcons();
        readonly string settingsPath;
        readonly TextBlock status;
        readonly StackPanel rows;
        readonly StackPanel warnings;
        readonly Border zone;
        readonly DispatcherTimer liveTimer;
        const string DragFormat = "Shrine.LibraryMod";
        string draggingFile;
        DockPanel pressedRow;
        Point pressPoint;
        int warningCount;
        string fixNote;
        string activeTab = "mods";
        string selectedCategoryId;
        bool showExperimental;
        bool showDisabledKeybinds;
        KeybindEntry capturingKeybind;
        readonly ForgePrefs prefs;

        public string ActiveTab { get { return activeTab; } }
        public string ConnectedRoot { get { return library != null ? library.Root : null; } }
        public SettingsStore Settings { get { return settingsStore; } }
        public KeybindStore Keybinds { get { return keybindStore; } }
        public bool AutoFixLoader { get { return prefs.AutoFixLoader; } }
        public bool SoundEnabled { get { return prefs.SoundEnabled; } }
        public bool AutoUpdateOnStartup { get { return prefs.AutoUpdateOnStartup; } }
        public bool LaunchWithGame { get { return prefs.LaunchWithGame; } }
        public bool ShareDiagnosticData { get { return prefs.ShareDiagnosticData; } }
        CrashRecord pendingCrash;

        public T Find<T>(string name) where T : class { return Window.FindName(name) as T; }

        static readonly Dictionary<string, SolidColorBrush> BrushCache = new Dictionary<string, SolidColorBrush>(StringComparer.OrdinalIgnoreCase);

        static SolidColorBrush Brush(string hex) {
            SolidColorBrush cached;
            if (BrushCache.TryGetValue(hex, out cached)) return cached;
            var b = (SolidColorBrush)new BrushConverter().ConvertFromString(hex);
            if (b.CanFreeze) b.Freeze();
            BrushCache[hex] = b;
            return b;
        }

        static void AttachRowHover(Border card, string normalBg, string normalBorder, string hoverBg, string hoverBorder) {
            card.Background = Brush(normalBg);
            card.BorderBrush = Brush(normalBorder);
            card.MouseEnter += delegate {
                card.Background = Brush(hoverBg);
                card.BorderBrush = Brush(hoverBorder);
            };
            card.MouseLeave += delegate {
                card.Background = Brush(normalBg);
                card.BorderBrush = Brush(normalBorder);
            };
        }

        public void SetAutoFixLoader(bool enabled) {
            prefs.AutoFixLoader = enabled;
            prefs.Save(settingsPath);
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_AUTOFIX", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Auto-fix ASI / dinput8 is On — proxy mods & loader clashes are handled automatically."
                : "Auto-fix ASI / dinput8 is Off — loader DLLs and dinput8.dll will not be modified automatically.");
        }

        public void SetSoundEnabled(bool enabled) {
            prefs.SoundEnabled = enabled;
            ForgeAudio.Enabled = enabled;
            prefs.Save(settingsPath);
            SyncPrefButtons();
            if (enabled) ForgeAudio.Play(ForgeSound.ToggleOn);
            Say(enabled ? "UI sound effects enabled." : "UI sound effects muted.");
        }

        public void SetAutoUpdateOnStartup(bool enabled) {
            prefs.AutoUpdateOnStartup = enabled;
            prefs.Save(settingsPath);
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_AUTOUPDATE", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Auto-update on startup is On — Mod Forge will check & apply new releases automatically."
                : "Auto-update on startup is Off — use Check updates in the header whenever you want to update.");
        }

        public void SetLaunchWithGame(bool enabled) {
            prefs.LaunchWithGame = enabled;
            prefs.Save(settingsPath);
            if (library != null)
                LaunchGuard.SyncGameLaunchSetting(library.Root, enabled, typeof(Desktop).Assembly.Location);
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_LAUNCH_WITH_GAME", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Launch with Nioh 3 is On — launching Nioh 3 will automatically check for mod & Mod Forge updates."
                : "Launch with Nioh 3 is Off — launching Nioh 3 will not open Mod Forge or check for updates.");
        }

        public void SetShareDiagnosticData(bool enabled) {
            prefs.ShareDiagnosticData = enabled;
            prefs.Save(settingsPath);
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_DATA_SHARING", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Diagnostic data sharing is On — bug & crash reports will include username-scrubbed logs and Support Zip."
                : "Diagnostic data sharing is Off — bug & crash reports will open blank with no local files attached.");
        }

        public void HandleCaughtCrash(Exception ex) {
            if (ex == null) return;
            var rec = CrashGuard.RecordCrash(settingsPath, library != null ? library.Root : null, activeTab, ex);
            ShowCrashBanner(rec, false);
            ForgeAudio.Play(ForgeSound.Warn);
            Say("Caught unexpected error (" + ex.GetType().Name + ") — crash log saved safely.");
        }

        public void ShowCrashBanner(CrashRecord rec, bool recoveredFromPrevious) {
            pendingCrash = rec;
            var banner = Find<Border>("CrashBanner");
            if (banner == null) return;
            if (rec == null) {
                banner.Visibility = Visibility.Collapsed;
                return;
            }
            Find<TextBlock>("CrashBannerTitle").Text = recoveredFromPrevious
                ? "Mod Forge recovered from a crash (" + rec.TimestampUtc + " UTC)"
                : "Mod Forge caught an error — crash report saved";
            string shortType = string.IsNullOrEmpty(rec.ExceptionType) ? "Error" : rec.ExceptionType.Split('.').Last();
            string logBase = string.IsNullOrEmpty(rec.CrashLogPath) ? "" : (" · Saved to " + Path.GetFileName(rec.CrashLogPath));
            Find<TextBlock>("CrashBannerDetail").Text = shortType + ": " + (rec.Message ?? "") + logBase;
            banner.Visibility = Visibility.Visible;
        }

        void StyleToggleButton(Button btn, bool on) {
            if (btn == null) return;
            string txt = btn.Content as string;
            if (txt == "On" || txt == "Off") {
                var swStyle = Window.TryFindResource("ForgeSwitchButton") as Style;
                if (swStyle != null) {
                    btn.Style = swStyle;
                    btn.Width = 44;
                    btn.Height = 22;
                    btn.Padding = new Thickness(0);
                    btn.VerticalAlignment = VerticalAlignment.Center;
                    return;
                }
            }
            btn.Background = Brush(on ? "#18241E" : "#1C1A18");
            btn.BorderBrush = Brush(on ? "#2D4A3B" : "#302D28");
            btn.Foreground = Brush(on ? "#8AD9B0" : "#8A847A");
        }

        void SyncPrefButtons() {
            var autoBtn = Find<Button>("AutoFixToggleBtn");
            if (autoBtn != null) {
                autoBtn.Content = prefs.AutoFixLoader ? "Auto-fix ASI / dinput8: On" : "Auto-fix ASI / dinput8: Off";
                autoBtn.Background = Brush(prefs.AutoFixLoader ? "#24221F" : "#1C1A18");
                autoBtn.BorderBrush = Brush(prefs.AutoFixLoader ? "#38342E" : "#2D2A25");
                autoBtn.Foreground = Brush(prefs.AutoFixLoader ? "#EFE9DE" : "#8A847A");
            }
            var toolsAuto = Find<Button>("ToolsAutoFixBtn");
            if (toolsAuto != null) { toolsAuto.Content = prefs.AutoFixLoader ? "On" : "Off"; StyleToggleButton(toolsAuto, prefs.AutoFixLoader); }
            var sndBtn = Find<Button>("SoundToggleBtn");
            if (sndBtn != null) {
                sndBtn.Content = prefs.SoundEnabled ? "Sound: On" : "Sound: Off";
                sndBtn.BorderBrush = Brush("#302D28");
                sndBtn.Foreground = Brush(prefs.SoundEnabled ? "#EFE9DE" : "#8A847A");
            }
            var toolsSnd = Find<Button>("ToolsSoundBtn");
            if (toolsSnd != null) { toolsSnd.Content = prefs.SoundEnabled ? "On" : "Off"; StyleToggleButton(toolsSnd, prefs.SoundEnabled); }
            var toolsLaunch = Find<Button>("ToolsLaunchWithGameBtn");
            if (toolsLaunch != null) { toolsLaunch.Content = prefs.LaunchWithGame ? "On" : "Off"; StyleToggleButton(toolsLaunch, prefs.LaunchWithGame); }
            var toolsUpd = Find<Button>("ToolsAutoUpdateBtn");
            if (toolsUpd != null) { toolsUpd.Content = prefs.AutoUpdateOnStartup ? "On" : "Off"; StyleToggleButton(toolsUpd, prefs.AutoUpdateOnStartup); }
            var toolsShare = Find<Button>("ToolsDataSharingBtn");
            if (toolsShare != null) { toolsShare.Content = prefs.ShareDiagnosticData ? "On" : "Off"; StyleToggleButton(toolsShare, prefs.ShareDiagnosticData); }
        }

        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);

        static void ApplyDarkTitleBar(Window window) {
            try {
                IntPtr hwnd = new WindowInteropHelper(window).Handle;
                if (hwnd == IntPtr.Zero) return;
                int on = 1;
                // DWMWA_USE_IMMERSIVE_DARK_MODE (20 on Win10 2004+/Win11, 19 on older Win10)
                if (DwmSetWindowAttribute(hwnd, 20, ref on, sizeof(int)) != 0)
                    DwmSetWindowAttribute(hwnd, 19, ref on, sizeof(int));
                // Win11 exact caption/text/border colors (COLORREF is 0x00BBGGRR)
                int captionBgr = 0x000F1112; // #12110F
                int textBgr = 0x00DEE9EF;    // #EFE9DE
                int borderBgr = 0x0023272A;  // #2A2723
                DwmSetWindowAttribute(hwnd, 35, ref captionBgr, sizeof(int));
                DwmSetWindowAttribute(hwnd, 36, ref textBgr, sizeof(int));
                DwmSetWindowAttribute(hwnd, 34, ref borderBgr, sizeof(int));
            } catch { }
        }

        public Desktop(string settingsFile, string initialRoot, bool discover) {
            settingsPath = settingsFile;
            prefs = ForgePrefs.Load(settingsFile);
            ForgeAudio.Enabled = prefs.SoundEnabled;
            using (var stream = typeof(Desktop).Assembly.GetManifestResourceStream("Shrine.Window.xaml")) {
                if (stream == null) throw new InvalidOperationException("Window.xaml is missing from the build.");
                Window = (Window)XamlReader.Load(stream);
            }
            Window.SourceInitialized += delegate { ApplyDarkTitleBar(Window); };
            try {
                using (var pngStream = typeof(Desktop).Assembly.GetManifestResourceStream("Shrine.icon.png")) {
                    if (pngStream != null) {
                        var ms = new MemoryStream();
                        pngStream.CopyTo(ms);
                        ms.Position = 0;
                        Window.Icon = BitmapFrame.Create(ms, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
                    }
                }
                if (Window.Icon == null) {
                    using (var iconStream = typeof(Desktop).Assembly.GetManifestResourceStream("Shrine.shrine.ico")) {
                        if (iconStream != null) {
                            var ms = new MemoryStream();
                            iconStream.CopyTo(ms);
                            ms.Position = 0;
                            var dec = new IconBitmapDecoder(ms, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
                            Window.Icon = dec.Frames.OrderByDescending(f => f.PixelWidth).FirstOrDefault();
                        }
                    }
                }
            } catch { }
            rows = Find<StackPanel>("Rows");
            warnings = Find<StackPanel>("Warnings");
            status = Find<TextBlock>("Status");
            zone = Find<Border>("DropZone");
            Window.PreviewMouseLeftButtonDown += delegate { pressedRow = null; };
            Window.PreviewMouseLeftButtonUp += delegate { pressedRow = null; };
            Window.PreviewMouseMove += delegate(object sender, MouseEventArgs e) {
                if (e.LeftButton != MouseButtonState.Pressed) pressedRow = null;
                if (pressedRow == null) return;
                Vector delta = e.GetPosition(Window) - pressPoint;
                if (Math.Abs(delta.X) < SystemParameters.MinimumHorizontalDragDistance &&
                    Math.Abs(delta.Y) < SystemParameters.MinimumVerticalDragDistance) return;
                var source = pressedRow;
                pressedRow = null;
                DragMod((string)source.Tag, data => DragDrop.DoDragDrop(source, data, DragDropEffects.Move));
            };
            Find<Button>("NewModPack").Click += delegate { OpenModPackDialog(null); };
            Find<Button>("NewCategory").Click += delegate { EditCategory(true); };
            Find<Button>("CancelCategory").Click += delegate { EditCategory(false); };
            Find<Button>("SaveCategory").Click += delegate { Run(AddCategory); };
            Find<TextBox>("CategoryName").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Enter) { e.Handled = true; Run(AddCategory); }
                if (e.Key == Key.Escape) { e.Handled = true; EditCategory(false); }
            };
            Find<Button>("Choose").Click += delegate {
                var dlg = new System.Windows.Forms.FolderBrowserDialog {
                    Description = "Choose the folder containing Nioh3.exe",
                    ShowNewFolderButton = false
                };
                using (dlg) if (dlg.ShowDialog() == System.Windows.Forms.DialogResult.OK)
                    Run(delegate { Select(dlg.SelectedPath, true); });
            };
            Find<TextBox>("SearchBox").TextChanged += delegate {
                Find<TextBlock>("SearchHint").Visibility = Find<TextBox>("SearchBox").Text.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
                Run(Refresh);
            };
            Find<TextBox>("SearchBox").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Escape) { e.Handled = true; Find<TextBox>("SearchBox").Text = ""; }
            };
            Find<Button>("Refresh").Click += delegate { Run(delegate { Refresh(); Say("Library refreshed."); }); };
            Find<Button>("DismissImportNotice").Click += delegate {
                DismissImportNoticeNow();
            };
            Find<Button>("Browse").Click += delegate {
                var dlg = new OpenFileDialog {
                    Multiselect = true,
                    Filter = "Mods & Outfits (*.asi, *.zip, *.rar, *.7z)|*.asi;*.zip;*.rar;*.7z;*.json;*.fdata|All files|*.*"
                };
                if (dlg.ShowDialog(Window) == true) Import(dlg.FileNames);
            };
            Find<TextBlock>("DetailsToggle").MouseLeftButtonUp += delegate { ToggleDetails(); };
            Find<TextBlock>("Source").MouseLeftButtonUp += delegate {
                Process.Start(new ProcessStartInfo("https://github.com/AhmxdNYC/Nioh-3-Engine") { UseShellExecute = true });
            };
            Find<StackPanel>("GameFolderStatus").MouseLeftButtonUp += delegate {
                if (library != null && Directory.Exists(library.Root))
                    Process.Start("explorer.exe", "\"" + library.Root + "\"");
            };
            Find<Button>("TabMods").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("mods"); };
            Find<Button>("TabSettings").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("settings"); };
            Find<Button>("TabKeybinds").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("keybinds"); };
            Find<Button>("ModsFilterAll").Click += delegate { SetModsFilter("all"); };
            Find<Button>("ModsFilterOn").Click += delegate { SetModsFilter("on"); };
            Find<Button>("ModsFilterOff").Click += delegate { SetModsFilter("off"); };
            Find<Button>("KeybindCaptureCancel").Click += delegate {
                capturingKeybind = null;
                ForgeAudio.Play(ForgeSound.ToggleOff);
                RefreshKeybinds();
                Say("Keybind change cancelled.");
            };
            Find<Button>("KeybindCaptureUnbind").Click += delegate {
                var target = capturingKeybind;
                capturingKeybind = null;
                if (target == null) { RefreshKeybinds(); return; }
                Run(delegate {
                    var res = keybindStore.RebindKeyboard(target, 0, false, false, false);
                    ForgeAudio.Play(ForgeSound.ToggleOff);
                    ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_CHANGE", target.Id + " -> Off");
                    RefreshKeybinds();
                    UpdateLiveBadge();
                    Say(res.Message);
                });
            };
            Find<Button>("AutoFixToggleBtn").Click += delegate { SetAutoFixLoader(!prefs.AutoFixLoader); };
            Find<Button>("SoundToggleBtn").Click += delegate { SetSoundEnabled(!prefs.SoundEnabled); };
            Find<Button>("ToolsAutoFixBtn").Click += delegate { SetAutoFixLoader(!prefs.AutoFixLoader); };
            Find<Button>("ToolsSoundBtn").Click += delegate { SetSoundEnabled(!prefs.SoundEnabled); };
            var launchBtn = Find<Button>("ToolsLaunchWithGameBtn");
            if (launchBtn != null) launchBtn.Click += delegate { SetLaunchWithGame(!prefs.LaunchWithGame); };
            Find<Button>("ToolsAutoUpdateBtn").Click += delegate { SetAutoUpdateOnStartup(!prefs.AutoUpdateOnStartup); };
            Find<Button>("ToolsDataSharingBtn").Click += delegate { SetShareDiagnosticData(!prefs.ShareDiagnosticData); };
            Find<Button>("CrashReportBtn").Click += delegate { Run(ReportCrash); };
            Find<Button>("CrashDismissBtn").Click += delegate {
                CrashGuard.ClearPendingCrash(settingsPath);
                ShowCrashBanner(null, false);
            };
            SyncPrefButtons();
            Find<TextBox>("KeybindsSearchBox").TextChanged += delegate {
                Find<TextBlock>("KeybindsSearchHint").Visibility = Find<TextBox>("KeybindsSearchBox").Text.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
                Run(RefreshKeybinds);
            };
            Find<TextBox>("KeybindsSearchBox").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Escape) { e.Handled = true; Find<TextBox>("KeybindsSearchBox").Text = ""; }
            };
            Find<Button>("ShowDisabledKeybinds").Click += delegate {
                SetShowDisabledKeybinds(!showDisabledKeybinds);
            };
            Find<Button>("ResetAllKeybinds").Click += delegate {
                Run(ResetAllKeybinds);
            };
            Find<Button>("AutoResolveKeybinds").Click += delegate {
                Run(AutoResolveKeybinds);
            };
            WireSavesTab();
            WireToolsAndUpdates();
            WireLaunchWith();
            WireLaunchWatch();
            Window.PreviewKeyDown += HandleKeybindCapture;
            Find<TextBox>("SettingsSearchBox").TextChanged += delegate {
                Find<TextBlock>("SettingsSearchHint").Visibility = Find<TextBox>("SettingsSearchBox").Text.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
                Run(RefreshSettings);
            };
            Find<TextBox>("SettingsSearchBox").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Escape) { e.Handled = true; Find<TextBox>("SettingsSearchBox").Text = ""; }
            };
            Find<Button>("ShowExperimental").Click += delegate {
                SetShowExperimental(!showExperimental);
            };
            Find<Button>("ResetSection").Click += delegate {
                Run(ResetCurrentSection);
            };
            liveTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(5) };
            liveTimer.Tick += delegate { UpdateLiveBadge(true); };
            Window.StateChanged += delegate {
                if (Window.WindowState == WindowState.Minimized) {
                    liveTimer.Stop();
                } else {
                    UpdateLiveBadge(false);
                    if (!liveTimer.IsEnabled) liveTimer.Start();
                }
            };
            Window.Activated += delegate {
                liveTimer.Interval = TimeSpan.FromSeconds(5);
                UpdateLiveBadge(false);
                RefreshIfChangedWhileAway();
            };
            Window.Deactivated += delegate {
                liveTimer.Interval = TimeSpan.FromSeconds(10);
                MarkAway();
            };
            Window.Closed += delegate {
                liveTimer.Stop();
                DismissImportNoticeNow();
            };
            if (!ForgeAudio.HeadlessSilent) liveTimer.Start();
            Window.PreviewDragOver += delegate(object sender, DragEventArgs e) {
                if (IsRowDrag(e)) {
                    var scroll = Find<ScrollViewer>("LibraryScroll");
                    Point point = e.GetPosition(scroll);
                    if (point.X >= 0 && point.X <= scroll.ActualWidth && point.Y >= 0 && point.Y <= scroll.ActualHeight) {
                        if (point.Y < 24) scroll.LineUp();
                        else if (point.Y > scroll.ActualHeight - 24) scroll.LineDown();
                    }
                    return;
                }
                bool ok = library != null && e.Data.GetDataPresent(DataFormats.FileDrop);
                e.Effects = ok ? DragDropEffects.Copy : DragDropEffects.None;
                SetDropZoneHighlight(ok);
                e.Handled = true;
            };
            Window.PreviewDragLeave += delegate { SetDropZoneHighlight(false); };
            Window.Drop += delegate(object sender, DragEventArgs e) {
                SetDropZoneHighlight(false);
                Drop(e.Data);
                e.Handled = true;
            };
            Window.DragOver += delegate(object sender, DragEventArgs e) {
                if (IsRowDrag(e)) {
                    e.Effects = DragDropEffects.None;
                    e.Handled = true;
                }
            };
            Find<Button>("ToggleAllModsBtn").Click += delegate { Run(ToggleAllMods); };
            Find<Button>("Play").Click += delegate {
                Run(delegate {
                    bool vanilla = VanillaLaunch.IsVanillaMode(library != null ? library.Root : null);
                    if (LaunchGameConfigured("LAUNCH_GAME", vanilla ? "Launch (Vanilla mode active)" : "Launch (Modded)")) {
                        ForgeAudio.Play(ForgeSound.Launch);
                        Say(LaunchWith.Method == LaunchMethod.Steam ? "Launch requested through Steam."
                            : "Launch requested with " + GameLauncher.Plan(LaunchWith, library != null ? library.Root : null).Description + ".");
                    }
                });
            };
            Refresh();
            if (!string.IsNullOrEmpty(initialRoot)) {
                Run(delegate { Select(initialRoot, false); });
            } else if (discover) {
                Run(delegate {
                    string path = null;
                    if (File.Exists(settingsFile)) path = File.ReadAllText(settingsFile).Trim();
                    if (string.IsNullOrEmpty(path))
                        path = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam", "steamapps", "common", "Nioh3");
                    if (File.Exists(Path.Combine(path, "Nioh3.exe"))) Select(path, false);
                });
            }
            var prevCrash = CrashGuard.LoadPendingCrash(settingsFile);
            if (prevCrash != null) ShowCrashBanner(prevCrash, true);
            if (!ForgeAudio.HeadlessSilent && prefs.AutoUpdateOnStartup) {
                StartAsyncUpdateCheck(false);
            }
        }


        bool dropZoneHighlighted;

        void SetDropZoneHighlight(bool active) {
            if (active == dropZoneHighlighted) return;
            dropZoneHighlighted = active;
            zone.Background = Brush(active ? "#24201A" : "#191715");
            var dash = Find<System.Windows.Shapes.Rectangle>("DropZoneDash");
            if (dash != null) {
                dash.Stroke = Brush(active ? "#D4A553" : "#34302B");
                dash.StrokeThickness = active ? 1.5 : 1.0;
            }
            var iconBox = Find<Border>("DropIconBox");
            if (iconBox != null) {
                iconBox.Background = Brush(active ? "#2C261D" : "#24221F");
                iconBox.BorderBrush = Brush(active ? "#D4A553" : "#302D28");
            }
            var title = Find<TextBlock>("DropZoneTitle");
            if (title != null) {
                title.Text = active ? "Release to import into Nioh 3" : "Drop mods, skins, or archives here";
                title.Foreground = Brush(active ? "#D4A553" : "#EFE9DE");
            }
        }

        public void Select(string path, bool persist) {
            var candidate = new Library(path);
            candidate.Read();
            names.Bind(candidate.Root);
            modIcons.Bind(candidate.Root);
            if (persist) {
                Directory.CreateDirectory(Path.GetDirectoryName(settingsPath));
                string temp = settingsPath + "." + Guid.NewGuid().ToString("N");
                try {
                    File.WriteAllText(temp, candidate.Root);
                    if (File.Exists(settingsPath)) File.Replace(temp, settingsPath, null);
                    else File.Move(temp, settingsPath);
                } finally {
                    if (File.Exists(temp)) File.Delete(temp);
                }
            }
            library = candidate;
            connectedPatchLabel = DetectPatchLabel(candidate.Root);
            LaunchGuard.SyncGameLaunchSetting(candidate.Root, prefs.LaunchWithGame, typeof(Desktop).Assembly.Location);
            lastLiveBadgeState = -1;
            lastConnectedRoot = null;
            settingsStore = new SettingsStore(candidate.Root);
            keybindStore = new KeybindStore(candidate.Root);
            try { keybindStore.Reload(library, settingsStore); } catch { }
            if (selectedCategoryId == null && settingsStore.Categories.Count > 0)
                selectedCategoryId = settingsStore.Categories[0].Id;
            EditCategory(false);
            Refresh();
            RefreshSettings();
            RefreshKeybinds();
            RefreshTools();
            UpdateLiveBadge();
            ActivityLog.Record(candidate.Root, "SELECT_FOLDER", "mods=" + candidate.Read().Count + " persist=" + persist);
            Say(string.IsNullOrEmpty(fixNote)
                ? "Ready — changes save automatically to disk."
                : fixNote);
        }

        public void SwitchTab(string tab) {
            capturingKeybind = null;
            string next = "mods";
            if (string.Equals(tab, "settings", StringComparison.OrdinalIgnoreCase)) next = "settings";
            else if (string.Equals(tab, "keybinds", StringComparison.OrdinalIgnoreCase)) next = "keybinds";
            else if (string.Equals(tab, "saves", StringComparison.OrdinalIgnoreCase)) next = "saves";
            else if (string.Equals(tab, "tools", StringComparison.OrdinalIgnoreCase)) next = "tools";
            activeTab = next;

            bool isMods = activeTab == "mods";
            bool isSettings = activeTab == "settings";
            bool isKeybinds = activeTab == "keybinds";
            bool isSaves = activeTab == "saves";
            bool isTools = activeTab == "tools";

            Find<Grid>("ModsView").Visibility = isMods ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("SettingsView").Visibility = isSettings ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("KeybindsView").Visibility = isKeybinds ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("SavesView").Visibility = isSaves ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("ToolsView").Visibility = isTools ? Visibility.Visible : Visibility.Collapsed;

            Brush activeUnderline = (Window.TryFindResource("TabActiveGlowBrush") as Brush) ?? Brush("#F6D86B");
            Find<Border>("TabModsBar").BorderBrush = isMods ? activeUnderline : Brushes.Transparent;
            Find<Border>("TabSettingsBar").BorderBrush = isSettings ? activeUnderline : Brushes.Transparent;
            Find<Border>("TabKeybindsBar").BorderBrush = isKeybinds ? activeUnderline : Brushes.Transparent;
            Find<Border>("TabSavesBar").BorderBrush = isSaves ? activeUnderline : Brushes.Transparent;
            Find<Border>("TabToolsBar").BorderBrush = isTools ? activeUnderline : Brushes.Transparent;

            StyleTabButton(Find<Button>("TabMods"), isMods);
            StyleTabButton(Find<Button>("TabSettings"), isSettings);
            StyleTabButton(Find<Button>("TabKeybinds"), isKeybinds);
            StyleTabButton(Find<Button>("TabSaves"), isSaves);
            StyleTabButton(Find<Button>("TabTools"), isTools);

            UpdateLiveBadge();
            if (isSettings && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); RefreshSettings(); SyncKeybinds(); });
            } else if (isKeybinds && keybindStore != null && library != null && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); keybindStore.Reload(library, settingsStore); RefreshKeybinds(); });
            } else if (isSaves) {
                Run(RefreshSaves);
            } else if (isTools) {
                Run(RefreshTools);
            }
        }

        // Audit M14: the game (in-game menu, Mods page) writes the same inis. When Forge gets focus back and any ini it shows
        // changed while it was in the background, re-read the open view so it never acts on stale values.
        long awaySignature;

        public long DiskSignature() {
            if (library == null) return 0;
            var paths = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            paths.Add(System.IO.Path.Combine(library.Root, Library.EngineIni));
            if (settingsStore != null)
                foreach (var c in settingsStore.Categories)
                    if (!string.IsNullOrEmpty(c.IniPath)) paths.Add(c.IniPath);
            long sig = 17;
            foreach (string p in paths) {
                try {
                    var fi = new System.IO.FileInfo(p);
                    sig = unchecked(sig * 31 + (fi.Exists ? fi.LastWriteTimeUtc.Ticks ^ fi.Length : 0));
                } catch { }
            }
            return sig;
        }

        public void MarkAway() { awaySignature = DiskSignature(); }

        public bool RefreshIfChangedWhileAway() {
            if (library == null || awaySignature == 0) return false;
            long now = DiskSignature();
            if (now == awaySignature) return false;
            awaySignature = now;
            if (activeTab == "mods") {
                Run(Refresh);
            } else if (activeTab == "settings" && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); RefreshSettings(); SyncKeybinds(); });
            } else if (activeTab == "keybinds" && keybindStore != null && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); keybindStore.Reload(library, settingsStore); RefreshKeybinds(); });
            } else {
                return false;
            }
            return true;
        }

        void StyleTabButton(Button btn, bool active) {
            btn.Background = Brushes.Transparent;
            btn.Foreground = Brush(active ? "#EFE9DE" : "#8A847A");
            btn.FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal;
        }


        string connectedPatchLabel = "Nioh 3";
        string lastConnectedRoot;
        int lastLiveBadgeState = -1;
        int livePollTick;

        static string DetectPatchLabel(string root) {
            uint ts, sz;
            if (!string.IsNullOrEmpty(root) && DiagnosticsBundle.TryReadPeHeader(Path.Combine(root, "Nioh3.exe"), out ts, out sz)) {
                return GameBuilds.Badge(ts);
            }
            return "Nioh 3";
        }

        public void UpdateLiveBadge() { UpdateLiveBadge(false); }

        void UpdateLiveBadge(bool fromTimer) {
            string curRoot = library != null ? library.Root : null;
            if (!string.Equals(curRoot, lastConnectedRoot, StringComparison.OrdinalIgnoreCase)) {
                lastConnectedRoot = curRoot;
                var folderDot = Find<Border>("GameFolderDot");
                var folderLabel = Find<TextBlock>("GameFolderLabel");
                if (library == null) {
                    folderDot.Visibility = Visibility.Visible;
                    folderDot.Background = Brush("#E0A44B");
                    folderLabel.Text = "No Nioh 3 folder selected — click Choose folder";
                    folderLabel.Foreground = Brush("#E0A44B");
                    folderLabel.ToolTip = "Click Choose folder and select the folder containing Nioh3.exe";
                } else {
                    folderDot.Visibility = Visibility.Collapsed;
                    folderLabel.Text = connectedPatchLabel + "  ·  " + library.Root;
                    folderLabel.Foreground = Brush("#969086");
                    folderLabel.ToolTip = "Connected to " + library.Root + " (click to open in Explorer)";
                }
            }

            // On timer ticks, avoid Process.GetProcessesByName enumeration on every tick:
            // check fast Win32 kernel event first, and only probe process list every 3rd tick (~15-30s).
            bool fastOnly = fromTimer && (++livePollTick % 3 != 0);
            bool running = LiveBridge.IsGameRunning(fastOnly);
            bool liveHook = running && (LiveBridge.GameRunningOverride != null || LiveBridge.IsLiveEventListening());
            int state = liveHook ? 2 : (running ? 1 : 0);
            if (state == lastLiveBadgeState) return;
            lastLiveBadgeState = state;

            Find<Border>("LiveDot").Background = Brush(liveHook ? "#4CC38A" : running ? "#E0A44B" : "#6E6A63");
            var text = Find<TextBlock>("LiveBadgeText");
            text.Text = liveHook
                ? "Nioh 3 running · Live apply ready"
                : running ? "Nioh 3 running · Edits apply next launch" : "Pre-launch · Edits save to INI";
            text.Foreground = Brush(liveHook ? "#EFE9DE" : running ? "#AAA398" : "#8A847A");
            Find<Border>("LiveBadge").BorderBrush = Brush(liveHook ? "#2D4A3B" : "#2A2723");
        }


        Border Pill(string text, string fg, string bg, string tip) {
            return new Border {
                Background = Brush(bg),
                BorderBrush = Brush("#2D2A25"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(4),
                Padding = new Thickness(6, 1, 6, 1),
                Margin = new Thickness(8, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center,
                ToolTip = tip,
                Child = new TextBlock { Text = text, Foreground = Brush(fg), FontSize = 11, FontWeight = FontWeights.Medium }
            };
        }

        Border Keycap(string text, string tip = null) {
            return new Border {
                Background = Brush("#24221F"),
                BorderBrush = Brush("#3A3630"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(4),
                Padding = new Thickness(6, 2, 6, 2),
                Margin = new Thickness(6, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center,
                ToolTip = tip,
                Child = new TextBlock {
                    Text = text,
                    Foreground = Brush("#EFE9DE"),
                    FontFamily = new FontFamily("Consolas"),
                    FontSize = 11.5,
                    FontWeight = FontWeights.Medium
                }
            };
        }


        public void Capture(string path) {
            Window.WindowStartupLocation = WindowStartupLocation.Manual;
            Window.ShowActivated = false;
            Window.ShowInTaskbar = false;
            Window.Left = -16000;
            Window.Top = 0;
            Window.Show();
            Exception error = null;
            var frame = new DispatcherFrame();
            Window.Dispatcher.BeginInvoke(DispatcherPriority.ContextIdle, new Action(delegate {
                try {
                    Window.UpdateLayout();
                    int w = Math.Max(1, (int)Math.Round(Window.ActualWidth));
                    int h = Math.Max(1, (int)Math.Round(Window.ActualHeight));
                    var bitmap = new RenderTargetBitmap(w, h, 96, 96, PixelFormats.Pbgra32);
                    bitmap.Render(Window);
                    var encoder = new PngBitmapEncoder();
                    encoder.Frames.Add(BitmapFrame.Create(bitmap));
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    using (var stream = File.Create(path)) encoder.Save(stream);
                } catch (Exception ex) {
                    error = ex;
                } finally {
                    frame.Continue = false;
                }
            }));
            Dispatcher.PushFrame(frame);
            Window.Close();
            if (error != null) throw error;
        }

        void ToggleDetails() {
            var body = Find<StackPanel>("DetailsBody");
            bool open = body.Visibility != Visibility.Visible;
            body.Visibility = open ? Visibility.Visible : Visibility.Collapsed;
            Find<TextBlock>("DetailsToggle").Text = open ? "Hide details" : "Details";
        }

        void Say(string message) {
            status.Text = message;
            status.ToolTip = message;
        }

        void Run(Action action) {
            try { action(); }
            catch (Exception error) {
                ActivityLog.Record(library != null ? library.Root : null, "ERROR", error.GetType().Name + ": " + error.Message
                    + (error.TargetSite != null ? " at " + error.TargetSite.DeclaringType + "." + error.TargetSite.Name : ""));
                Say(error.Message);
            }
        }

    }
}
