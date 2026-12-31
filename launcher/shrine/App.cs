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
        readonly DispatcherTimer liveTimer;
        const string DragFormat = "Shrine.LibraryMod";
        DragUnit dragging;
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
        public bool LaunchWithGame { get { return prefs.LaunchWithGame && (library == null || LaunchGuard.ReadGameLaunchSetting(library.Root, true)); } }
        public bool ShareDiagnosticData { get { return ShareChoice.On(ConnectedRoot); } }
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
                LaunchGuard.SetGameLaunchSetting(library.Root, enabled);
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_LAUNCH_WITH_GAME", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Launch with Nioh 3 is On — launching Nioh 3 will automatically check for mod & Mod Forge updates."
                : "Launch with Nioh 3 is Off — launching Nioh 3 will not open Mod Forge or check for updates.");
        }

        public void SetShareDiagnosticData(bool enabled) {
            if (!ShareChoice.Set(ConnectedRoot, enabled)) { Say("Not changed: the settings file of the Reports tool is not there or could not be written."); return; }
            SyncPrefButtons();
            ForgeAudio.Play(enabled ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "PREF_DATA_SHARING", enabled ? "ON" : "OFF");
            Say(enabled
                ? "Share data is On, here and in the game: crashes report themselves."
                : "Share data is Off, here and in the game: nothing is sent by itself.");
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
                    btn.Width = 50;
                    btn.Height = 26;
                    btn.Padding = new Thickness(0);
                    btn.VerticalAlignment = VerticalAlignment.Center;
                    return;
                }
            }
            btn.Background = Brush(on ? Theme.OkBg : Theme.Panel);
            btn.BorderBrush = Brush(on ? Theme.OkEdge : Theme.EdgeSoft);
            btn.Foreground = Brush(on ? Theme.OkText : Theme.TextDim);
        }

        void SyncPrefButtons() {
            var autoBtn = Find<Button>("AutoFixToggleBtn");
            if (autoBtn != null) {
                autoBtn.Content = prefs.AutoFixLoader ? "Auto-fix ASI / dinput8: On" : "Auto-fix ASI / dinput8: Off";
                autoBtn.Foreground = Brush(prefs.AutoFixLoader ? Theme.Text : Theme.TextMuted);
            }
            var toolsAuto = Find<Button>("ToolsAutoFixBtn");
            if (toolsAuto != null) { toolsAuto.Content = prefs.AutoFixLoader ? "On" : "Off"; StyleToggleButton(toolsAuto, prefs.AutoFixLoader); }
            var sndBtn = Find<Button>("SoundToggleBtn");
            if (sndBtn != null) {
                sndBtn.Content = prefs.SoundEnabled ? "Sound: On" : "Sound: Off";
                sndBtn.Foreground = Brush(prefs.SoundEnabled ? Theme.Text : Theme.TextDim);
            }
            var toolsSnd = Find<Button>("ToolsSoundBtn");
            if (toolsSnd != null) { toolsSnd.Content = prefs.SoundEnabled ? "On" : "Off"; StyleToggleButton(toolsSnd, prefs.SoundEnabled); }
            var toolsLaunch = Find<Button>("ToolsLaunchWithGameBtn");
            if (toolsLaunch != null) { toolsLaunch.Content = LaunchWithGame ? "On" : "Off"; StyleToggleButton(toolsLaunch, LaunchWithGame); }
            var toolsUpd = Find<Button>("ToolsAutoUpdateBtn");
            if (toolsUpd != null) { toolsUpd.Content = prefs.AutoUpdateOnStartup ? "On" : "Off"; StyleToggleButton(toolsUpd, prefs.AutoUpdateOnStartup); }
            var toolsShare = Find<Button>("ToolsDataSharingBtn");
            if (toolsShare != null) { toolsShare.Content = ShareDiagnosticData ? "On" : "Off"; StyleToggleButton(toolsShare, ShareDiagnosticData); }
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
                int captionBgr = Theme.PanelDeepBgr;
                int textBgr = Theme.TextBgr;
                int borderBgr = Theme.EdgeFaintBgr;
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
                // The window's colors, sizes and corners are names (@name@) that Theme fills in from theme.json.
                using (var reader = new StreamReader(stream, System.Text.Encoding.UTF8))
                    Window = (Window)XamlReader.Load(new MemoryStream(System.Text.Encoding.UTF8.GetBytes(Theme.Fill(reader.ReadToEnd()))));
            }
            Window.SourceInitialized += delegate { ApplyDarkTitleBar(Window); };
            try {
                using (var iconStream = typeof(Desktop).Assembly.GetManifestResourceStream("Shrine.shrine.ico")) {
                    var ms = new MemoryStream();
                    iconStream.CopyTo(ms);
                    ms.Position = 0;
                    // The .ico has its own 16, 24, 32 ... pictures: Windows takes the sharp small one for the title bar.
                    var dec = new IconBitmapDecoder(ms, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
                    Window.Icon = dec.Frames.OrderByDescending(f => f.PixelWidth).First();
                }
            } catch { }
            // The dialogs are separate windows: give them the same hover note style.
            if (Application.Current != null) Application.Current.Resources[typeof(ToolTip)] = Window.Resources[typeof(ToolTip)];
            Find<Image>("HeaderLogo").Source = Window.Icon;
            using (var art = typeof(Desktop).Assembly.GetManifestResourceStream("Shrine.sidebar-art.jpg")) {
                if (art != null) Find<Image>("SidebarArt").Source = BitmapFrame.Create(art, BitmapCreateOptions.None, BitmapCacheOption.OnLoad);
            }
            rows = Find<StackPanel>("Rows");
            warnings = Find<StackPanel>("Warnings");
            status = Find<TextBlock>("Status");
            WireWindowFrame();
            WireMoreMenu();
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
                DragMod((DragUnit)source.Tag, data => DragDrop.DoDragDrop(source, data, DragDropEffects.Move));
            };
            Find<Button>("NewModPack").Click += delegate { OpenModPackDialog(null); };
            Find<Button>("NewCategory").Click += delegate { EditCategory(true); };
            Find<Button>("CancelCategory").Click += delegate { EditCategory(false); };
            Find<Button>("SaveCategory").Click += delegate { Run(AddCategory); };
            Find<TextBox>("CategoryName").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Enter) { e.Handled = true; Run(AddCategory); }
                if (e.Key == Key.Escape) { e.Handled = true; EditCategory(false); }
            };
            Find<Button>("Choose").Click += delegate { ChooseGameFolder(); };
            Find<TextBox>("SearchBox").TextChanged += delegate {
                Find<TextBlock>("SearchHint").Visibility = Find<TextBox>("SearchBox").Text.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
                closedInView.Clear();
                if (activeTab != "mods") SwitchTab("mods");
                Run(Refresh);
            };
            Find<TextBox>("SearchBox").KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Escape) { e.Handled = true; Find<TextBox>("SearchBox").Text = ""; }
            };
            Find<Button>("Refresh").Click += delegate { Run(delegate { Refresh(); Say("Library refreshed."); }); };
            Find<Button>("DismissImportNotice").Click += delegate {
                DismissImportNoticeNow();
            };
            Find<Button>("Browse").Click += delegate { BrowseForMods(); };
            Find<Button>("InstallMod").Click += delegate { BrowseForMods(); };
            Find<Grid>("DropArea").MouseLeftButtonUp += delegate { if (library != null) BrowseForMods(); };
            Find<Button>("SourceBtn").Click += delegate {
                Process.Start(new ProcessStartInfo("https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge") { UseShellExecute = true });
            };
            Find<Button>("OpenGameFolder").Click += delegate {
                if (library != null && Directory.Exists(library.Root))
                    Process.Start("explorer.exe", "\"" + library.Root + "\"");
            };
            Find<Button>("MenuChip").Click += delegate { OpenMenuSettings(); };
            Find<Button>("TabMods").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("mods"); };
            Find<Button>("TabSettings").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("settings"); };
            Find<Button>("TabKeybinds").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("keybinds"); };
            Find<Button>("NavKeybinds").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("keybinds"); };
            Find<Button>("ModsFilterAll").Click += delegate { SetModsFilter("all"); };
            Find<Button>("ModsFilterOn").Click += delegate { SetModsFilter("on"); };
            Find<Button>("ModsFilterOff").Click += delegate { SetModsFilter("off"); };
            Find<Button>("ModsFilterAttention").Click += delegate { SetModsFilter("attention"); };
            Find<Button>("CategoriesToggle").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); ShowCategories(!categoriesOpen); };
            Find<Button>("ExpandAll").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SetAllGroupsOpen(!shownGroups.All(GroupOpen)); };
            Find<Button>("KeybindCaptureCancel").Click += delegate {
                capturingKeybind = null;
                ForgeAudio.Play(ForgeSound.ToggleOff);
                RefreshKeybinds();
                Say("Hotkey change cancelled.");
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
            if (launchBtn != null) launchBtn.Click += delegate { SetLaunchWithGame(!LaunchWithGame); };
            Find<Button>("ToolsAutoUpdateBtn").Click += delegate { SetAutoUpdateOnStartup(!prefs.AutoUpdateOnStartup); };
            Find<Button>("ToolsDataSharingBtn").Click += delegate { SetShareDiagnosticData(!ShareDiagnosticData); };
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
            liveTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
            liveTimer.Tick += delegate { LookForGame(); };
            Window.StateChanged += delegate {
                if (Window.WindowState == WindowState.Minimized) {
                    liveTimer.Stop();
                } else {
                    UpdateLiveBadge();
                    if (!liveTimer.IsEnabled) liveTimer.Start();
                }
            };
            Window.Activated += delegate {
                UpdateLiveBadge();
                RefreshIfChangedWhileAway();
            };
            Window.Deactivated += delegate {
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
                    if (gameButton.State == GameButtonState.Running) { StopGame(); return; }
                    bool vanilla = VanillaLaunch.IsVanillaMode(library != null ? library.Root : null);
                    if (LaunchGameConfigured("LAUNCH_GAME", vanilla ? "Launch (Vanilla mode active)" : "Launch (Modded)")) {
                        ForgeAudio.Play(ForgeSound.Launch);
                        hiddenNotices.Clear();  // "Not now" lasts until this launch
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
                    path = EngineLayout.FindGame(path) ?? EngineLayout.FindGame(AppDomain.CurrentDomain.BaseDirectory);
                    if (path == null)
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


        // Files held over the window: the whole page says "Release to install".
        void SetDropZoneHighlight(bool active) {
            Find<Border>("DropOverlay").Visibility = active ? Visibility.Visible : Visibility.Collapsed;
        }

        void ChooseGameFolder() {
            var dlg = new System.Windows.Forms.FolderBrowserDialog {
                Description = "Choose the folder containing Nioh3.exe",
                ShowNewFolderButton = false
            };
            using (dlg) if (dlg.ShowDialog() == System.Windows.Forms.DialogResult.OK)
                Run(delegate { Select(dlg.SelectedPath, true); });
        }

        void BrowseForMods() {
            var dlg = new OpenFileDialog {
                Multiselect = true,
                Filter = "Mods, Outfits & " + TrialFile.Shown + " (*.asi, *.dll, *.addon64, *.zip, *.rar, *.7z, *.txt)|*.asi;*.dll;*.addon;*.addon64;*.zip;*.rar;*.7z;*.json;*.fdata;*.txt|All files|*.*"
            };
            if (dlg.ShowDialog(Window) != true) return;
            SwitchTab("mods");  // the import result shows there
            Import(dlg.FileNames);
        }

        // Our own title bar buttons. A maximized window hangs a few pixels over the screen edge: pull the content back in.
        void WireWindowFrame() {
            Find<Button>("WinMin").Click += delegate { Window.WindowState = WindowState.Minimized; };
            Find<Button>("WinMax").Click += delegate { Window.WindowState = Window.WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized; };
            Find<Button>("WinClose").Click += delegate { Window.Close(); };
            Window.StateChanged += delegate {
                bool max = Window.WindowState == WindowState.Maximized;
                Find<Grid>("Shell").Margin = new Thickness(max ? 7 : 0);
                Find<System.Windows.Shapes.Path>("WinMaxIcon").Data = Geometry.Parse(max ? "M0.5,3.5 H10.5 V13.5 H0.5 Z M3.5,3.5 V0.5 H13.5 V10.5 H10.5" : "M0.5,0.5 H13.5 V13.5 H0.5 Z");
                Find<Button>("WinMax").ToolTip = max ? "Restore" : "Maximize";
            };
        }

        void WireMoreMenu() {
            var popup = Find<Popup>("MorePopup");
            var more = Find<Button>("MoreBtn");
            popup.PlacementTarget = more;
            DateTime closed = DateTime.MinValue;
            popup.Closed += delegate { closed = DateTime.UtcNow; };
            // A click on More while the menu is open already closed it; do not open it again.
            more.Click += delegate { if ((DateTime.UtcNow - closed).TotalMilliseconds > 250) popup.IsOpen = true; };
            Find<StackPanel>("MoreItems").AddHandler(ButtonBase.ClickEvent, new RoutedEventHandler(delegate(object sender, RoutedEventArgs e) {
                var button = e.OriginalSource as Button;
                if (button != null && button.Name != "AutoFixToggleBtn" && button.Name != "SoundToggleBtn") popup.IsOpen = false;
            }));
            foreach (string page in new[] { "Settings", "Keybinds", "Saves", "Folders", "Tools" }) {
                string tab = page.ToLowerInvariant();
                Find<Button>("More" + page).Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab(tab); };
            }
            Find<Button>("MoreNewCategory").Click += delegate { StartNewCategory(); };
            Window.PreviewKeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key != Key.F || Keyboard.Modifiers != ModifierKeys.Control || capturingKeybind != null) return;
                e.Handled = true;
                var box = Find<TextBox>(activeTab == "settings" ? "SettingsSearchBox" : activeTab == "keybinds" ? "KeybindsSearchBox" : "SearchBox");
                box.Focus();
                box.SelectAll();
            };
        }

        public void Select(string path, bool persist) {
            var candidate = new Library(EngineLayout.FindGame(path) ?? path);  // picking Nioh3Engine\ means the game above it
            LegacyAsiRepair.Run(candidate.Root);
            RdbSkins.OpenFolder(candidate.Root);
            candidate.Read();
            names.Bind(candidate.Root);
            modIcons.Bind(candidate.Root);
            if (persist) {
                Directory.CreateDirectory(Path.GetDirectoryName(settingsPath));
                string temp = settingsPath + "." + Guid.NewGuid().ToString("N");
                try {
                    File.WriteAllText(temp, candidate.Root);
                    AtomicIo.PutInPlace(temp, settingsPath);
                } finally {
                    if (File.Exists(temp)) File.Delete(temp);
                }
            }
            library = candidate;
            LaunchGuard.WriteForgePath(candidate.Root, typeof(Desktop).Assembly.Location);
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
            string note = string.Join(" ", new[] { fixNote, RdbSkins.TakeRefreshNote() }.Where(t => !string.IsNullOrEmpty(t)).ToArray());
            Say(note.Length == 0 ? "Ready — changes save automatically to disk." : note);
        }

        public void SwitchTab(string tab) {
            capturingKeybind = null;
            string next = "mods";
            if (string.Equals(tab, "settings", StringComparison.OrdinalIgnoreCase)) next = "settings";
            else if (string.Equals(tab, "keybinds", StringComparison.OrdinalIgnoreCase) || string.Equals(tab, "hotkeys", StringComparison.OrdinalIgnoreCase)) next = "keybinds";
            else if (string.Equals(tab, "saves", StringComparison.OrdinalIgnoreCase)) next = "saves";
            else if (string.Equals(tab, "folders", StringComparison.OrdinalIgnoreCase)) next = "folders";
            else if (string.Equals(tab, "tools", StringComparison.OrdinalIgnoreCase)) next = "tools";
            activeTab = next;

            bool isMods = activeTab == "mods";
            bool isSettings = activeTab == "settings";
            bool isKeybinds = activeTab == "keybinds";
            bool isSaves = activeTab == "saves";
            bool isFolders = activeTab == "folders";
            bool isTools = activeTab == "tools";

            Find<Grid>("ModsView").Visibility = isMods ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("SettingsView").Visibility = isSettings ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("KeybindsView").Visibility = isKeybinds ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("SavesView").Visibility = isSaves ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("ToolsView").Visibility = isTools ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("FoldersView").Visibility = isFolders ? Visibility.Visible : Visibility.Collapsed;

            Find<StackPanel>("ModsNav").Visibility = isMods ? Visibility.Visible : Visibility.Collapsed;
            Find<StackPanel>("PagesNav").Visibility = isMods ? Visibility.Collapsed : Visibility.Visible;
            Find<Grid>("SettingsSearch").Visibility = isSettings ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("KeybindsSearch").Visibility = isKeybinds ? Visibility.Visible : Visibility.Collapsed;
            Find<Grid>("ModsSearch").Visibility = isSettings || isKeybinds ? Visibility.Collapsed : Visibility.Visible;
            var pageTitle = Find<TextBlock>("PageTitle");
            pageTitle.Visibility = isMods ? Visibility.Collapsed : Visibility.Visible;
            pageTitle.Text = isKeybinds ? "Hotkeys" : char.ToUpperInvariant(activeTab[0]) + activeTab.Substring(1);

            StyleTabButton(Find<Button>("TabMods"), isMods);
            StyleTabButton(Find<Button>("TabSettings"), isSettings);
            StyleTabButton(Find<Button>("TabKeybinds"), isKeybinds);
            StyleTabButton(Find<Button>("TabSaves"), isSaves);
            StyleTabButton(Find<Button>("TabTools"), isTools);
            StyleTabButton(Find<Button>("TabFolders"), isFolders);

            UpdateLiveBadge();
            if (isSettings && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); RefreshSettings(); });
                // The shortcut conflict count can wait until the page is on screen.
                Window.Dispatcher.BeginInvoke(DispatcherPriority.Background, new Action(delegate { Run(SyncKeybinds); }));
            } else if (isKeybinds && keybindStore != null && library != null && settingsStore != null) {
                Run(delegate { settingsStore.Reload(); keybindStore.Reload(library, settingsStore); RefreshKeybinds(); });
            } else if (isSaves) {
                Run(RefreshSaves);
            } else if (isFolders) {
                Run(RefreshFolders);
            } else if (isTools) {
                Run(RefreshTools);
            } else if (isMods && library != null && WarningState() != drawnState) {
                Run(Refresh);  // a hotkey or setting changed on another page: its warning may be gone
            }
        }

        // Audit M14: the game (in-game menu, Mods page) writes the same inis. When Forge gets focus back and any ini it shows
        // changed while it was in the background, re-read the open view so it never acts on stale values.
        long awaySignature;

        public long DiskSignature() {
            if (library == null) return 0;
            var paths = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            paths.Add(EngineLayout.At(library.Root, Library.EngineIni));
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
            btn.Tag = active ? "on" : null;
        }


        string lastConnectedRoot;
        int lastLiveBadgeState = -1;

        // Header: every game version we support, the player's own one lit.
        void ShowGameVersions(string root) {
            var bar = Find<StackPanel>("GameVersions");
            bar.Children.Clear();
            uint mine, size;
            if (string.IsNullOrEmpty(root) || !DiagnosticsBundle.TryReadPeHeader(EngineLayout.At(root, "Nioh3.exe"), out mine, out size)) mine = 0;
            bar.Visibility = string.IsNullOrEmpty(root) ? Visibility.Collapsed : Visibility.Visible;
            bar.Children.Add(new TextBlock { Text = "Supported game versions", Foreground = Brush(Theme.TextDim), FontSize = Theme.FontSmall, Margin = new Thickness(0, 0, 0, 5) });
            foreach (var v in GameBuilds.Supported) bar.Children.Add(VersionChip(v.Value, v.Key == mine, "Mod Forge and its mods support Nioh 3 " + v.Value));
            if (mine != 0 && !GameBuilds.IsKnown(mine)) bar.Children.Add(VersionChip(GameBuilds.Short(mine), true, GameBuilds.UnknownNote));
            var footer = Find<TextBlock>("FooterVersion");
            string build = mine == 0 ? "" : GameBuilds.Short(mine);
            footer.Text = string.IsNullOrEmpty(root) ? "No game folder yet" : mine == 0 ? "Installed version: unknown"
                : "Installed version: " + build + (build.StartsWith("DLC2 ") ? "  (game: " + build.Substring(5) + ")" : "");
            footer.ToolTip = mine == 0 ? null : GameBuilds.IsKnown(mine) ? "Your game version is supported" : GameBuilds.UnknownNote;
        }
        Border VersionChip(string version, bool mine, string tip) {
            // Green = all good. Gold is for tags and buttons. A version we don't know yet stays plain, without the check mark.
            bool known = mine && GameBuilds.Supported.Any(v => v.Value == version);
            var chip = Pill((known ? "\u2713 " : "") + version + (mine ? "  \u00B7  your game" : ""), known ? Theme.OkText : mine ? Theme.Text : Theme.TextDim, known ? Theme.OkBg : Theme.Panel, tip);
            if (known) chip.BorderBrush = Brush(Theme.OkEdge);
            chip.Margin = new Thickness(0, 0, 0, 4);
            chip.HorizontalAlignment = HorizontalAlignment.Left;
            return chip;
        }

        public void UpdateLiveBadge() { UpdateLiveBadge(DateTime.UtcNow); }

        internal void UpdateLiveBadge(DateTime now) {
            string curRoot = library != null ? library.Root : null;
            if (!string.Equals(curRoot, lastConnectedRoot, StringComparison.OrdinalIgnoreCase)) {
                lastConnectedRoot = curRoot;
                ShowGameVersions(curRoot);
                var folderDot = Find<Border>("GameFolderDot");
                var folderLabel = Find<TextBlock>("GameFolderLabel");
                if (library == null) {
                    folderDot.Visibility = Visibility.Visible;
                    folderDot.Background = Brush(Theme.Warn);
                    folderLabel.Text = "No Nioh 3 folder selected — click Choose folder";
                    folderLabel.Foreground = Brush(Theme.Warn);
                    folderLabel.ToolTip = "Click Choose folder and select the folder containing Nioh3.exe";
                } else {
                    folderDot.Visibility = Visibility.Collapsed;
                    folderLabel.Text = library.Root;
                    folderLabel.Foreground = Brush(Theme.TextWhy);
                    folderLabel.ToolTip = "Connected to " + library.Root + " (click to open in Explorer)";
                }
            }

            bool running = LiveBridge.SeesGame();
            ShowGame(running, IsLive(running), now);
        }

        static bool IsLive(bool running) { return running && (LiveBridge.GameRunningOverride != null || LiveBridge.IsLiveEventListening()); }

        // The timer: listing the running programs takes a few milliseconds, so it is done beside the window.
        bool lookBusy;
        void LookForGame() {
            if (lookBusy) return;
            lookBusy = true;
            gameWork(delegate {
                bool running = false, live = false;
                try { running = LiveBridge.SeesGame(); live = IsLive(running); } catch { }
                OnWindow(delegate { lookBusy = false; ShowGame(running, live, DateTime.UtcNow); });
            });
        }

        void ShowGame(bool running, bool liveHook, DateTime now) {
            gameButton.Saw(running, now);
            DrawPlay();
            int state = liveHook ? 2 : (running ? 1 : 0);
            if (state == lastLiveBadgeState) return;
            lastLiveBadgeState = state;

            Find<Border>("LiveDot").Background = Brush(liveHook ? Theme.Ok : running ? Theme.Warn : Theme.TextFaint);
            var text = Find<TextBlock>("LiveBadgeText");
            text.Text = liveHook
                ? "Nioh 3 running · Live"
                : running ? "Nioh 3 running · Next launch" : "";
            text.Foreground = Brush(liveHook ? Theme.Text : running ? Theme.TextMuted : Theme.TextDim);
            Find<Border>("LiveBadge").Visibility = running ? Visibility.Visible : Visibility.Collapsed;  // only worth a badge while the game runs
            Find<Border>("LiveBadge").ToolTip = liveHook ? "Changes apply right away" : "Changes apply the next time you launch the game";
            Find<Border>("LiveBadge").BorderBrush = Brush(liveHook ? Theme.OkEdge : Theme.EdgeFaint);
        }


        // Every "look at this" tag: a quiet tag with an amber dot.
        Border WarnPill(string text, string tip) {
            var line = new StackPanel { Orientation = Orientation.Horizontal };
            line.Children.Add(new Border { Width = 6, Height = 6, CornerRadius = new CornerRadius(Theme.RadiusDot), Background = Brush(Theme.Warn),
                Margin = new Thickness(0, 1, 6, 0), VerticalAlignment = VerticalAlignment.Center });
            line.Children.Add(new TextBlock { Text = text, Foreground = Brush(Theme.TextSoft), FontSize = Theme.FontTiny, FontWeight = FontWeights.Medium });
            return new Border { Child = line, Background = Brush(Theme.EdgeFaint), CornerRadius = new CornerRadius(Theme.RadiusMenu), Padding = new Thickness(8, 2, 9, 2),
                Margin = new Thickness(8, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center, ToolTip = tip };
        }

        // The round "!" at the left of a notice.
        Border WarnIcon() {
            return new Border { Width = 28, Height = 28, CornerRadius = new CornerRadius(Theme.RadiusRound), Background = Brush(Theme.WarnBgIcon), Margin = new Thickness(0, 0, 12, 0),
                VerticalAlignment = VerticalAlignment.Center,
                Child = new TextBlock { Text = "!", Foreground = Brush(Theme.AccentLight), FontSize = Theme.FontFooter, FontWeight = FontWeights.Bold,
                    HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center } };
        }

        Border NoticeCard(UIElement child) {
            return new Border { Child = child, Background = Brush(Theme.Panel), BorderBrush = Brush(Theme.Edge), BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusPanel), Padding = new Thickness(14, 11, 14, 11), Margin = new Thickness(0, 0, 0, 6) };
        }

        StackPanel NoticeText(string title, string why) {
            var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
            text.Children.Add(new TextBlock { Text = title, Foreground = Brush(Theme.Text), FontWeight = FontWeights.SemiBold, FontSize = Theme.FontButton, TextWrapping = TextWrapping.Wrap });
            text.Children.Add(new TextBlock { Text = why, Foreground = Brush(Theme.TextWhy), FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            return text;
        }

        // Our own yes/no question, in place of the plain Windows message box. Enter = no change (Cancel).
        // yesLabel null: nothing to answer, one button. picture: only draws the card into this file.
        bool AskYesNo(string title, string text, string yesLabel, string noLabel = "Cancel", Window over = null, string picture = null) {
            bool yes = false;
            var body = new StackPanel();
            var head = new DockPanel { Margin = new Thickness(0, 0, 0, 10) };
            head.Children.Add(WarnIcon());
            head.Children.Add(new TextBlock { Text = title, Foreground = Brush(Theme.Text), FontSize = Theme.FontInput, FontWeight = FontWeights.SemiBold,
                TextWrapping = TextWrapping.Wrap, VerticalAlignment = VerticalAlignment.Center });
            body.Children.Add(head);
            body.Children.Add(new TextBlock { Text = text, Foreground = Brush(Theme.TextBody), FontSize = Theme.FontButton, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(40, 0, 0, 18) });
            var dlg = new Window {
                Title = title, Owner = picture != null ? null : over ?? Window, Width = 460, SizeToContent = SizeToContent.Height, WindowStartupLocation = WindowStartupLocation.CenterOwner,
                WindowStyle = WindowStyle.None, AllowsTransparency = true, Background = Brushes.Transparent, ShowInTaskbar = false, ResizeMode = ResizeMode.NoResize,
                FontFamily = Window.FontFamily, UseLayoutRounding = true
            };
            var row = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
            var no = new Button { Content = noLabel, IsCancel = true, IsDefault = true, Style = (Style)Window.Resources[typeof(Button)], Padding = new Thickness(16, 7, 16, 7) };
            var ok = new Button { Content = yesLabel, Style = (Style)Window.Resources["ForgePrimaryButton"], Padding = new Thickness(16, 7, 16, 7), FontSize = Theme.FontButton, Margin = new Thickness(8, 0, 0, 0) };
            no.Click += delegate { dlg.Close(); };
            ok.Click += delegate { yes = true; dlg.Close(); };
            row.Children.Add(no);
            if (yesLabel != null) row.Children.Add(ok);
            body.Children.Add(row);
            var card = new Border { Child = body, Background = Brush(Theme.Panel), BorderBrush = Brush(Theme.Edge), BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusDialog), Padding = new Thickness(20) };
            card.MouseLeftButtonDown += delegate(object sender, MouseButtonEventArgs e) { if (e.ButtonState == MouseButtonState.Pressed) dlg.DragMove(); };
            if (picture != null) {
                System.Windows.Documents.TextElement.SetFontFamily(card, Window.FontFamily);
                card.Width = 460;
                card.Measure(new Size(460, double.PositiveInfinity));
                card.Arrange(new Rect(card.DesiredSize));
                card.UpdateLayout();
                var bitmap = new RenderTargetBitmap((int)(card.ActualWidth * 2), (int)(card.ActualHeight * 2), 192, 192, PixelFormats.Pbgra32);
                bitmap.Render(card);
                var encoder = new PngBitmapEncoder();
                encoder.Frames.Add(BitmapFrame.Create(bitmap));
                using (var stream = File.Create(picture)) encoder.Save(stream);
                return false;
            }
            dlg.Content = card;
            dlg.ShowDialog();
            return yes;
        }

        Border Pill(string text, string fg, string bg, string tip) {
            return new Border {
                Background = Brush(bg),
                BorderBrush = Brush(Theme.EdgeSoft),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusChip),
                Padding = new Thickness(6, 1, 6, 1),
                Margin = new Thickness(8, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center,
                ToolTip = tip,
                Child = new TextBlock { Text = text, Foreground = Brush(fg), FontSize = Theme.FontTiny, FontWeight = FontWeights.Medium }
            };
        }

        Border Keycap(string text, string tip = null) {
            return new Border {
                Background = Brush(Theme.PanelRaised),
                BorderBrush = Brush(Theme.Edge),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusChip),
                Padding = new Thickness(6, 2, 6, 2),
                Margin = new Thickness(6, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center,
                ToolTip = tip,
                Child = new TextBlock {
                    Text = text,
                    Foreground = Brush(Theme.Text),
                    FontFamily = new FontFamily("Consolas"),
                    FontSize = Theme.FontSmall,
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
