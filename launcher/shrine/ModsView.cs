using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using System.Globalization;
using Microsoft.Win32;

namespace Shrine {
    public sealed partial class Desktop {
        string modsFilterMode = "all";
        readonly HashSet<string> expandedPacks = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        CompatReport currentCompat = new CompatReport();
        Dictionary<string, List<SkinOverlapInfo>> currentSkinOverlaps = new Dictionary<string, List<SkinOverlapInfo>>(StringComparer.OrdinalIgnoreCase);

        public int DisableOutdatedMods() {
            if (library == null) return 0;
            var mods = library.Read();
            var compat = ModCompat.InspectAll(library.Root, mods);
            int disabled = 0;
            foreach (var bad in compat.EnabledOutdated) {
                var target = mods.FirstOrDefault(m => m.Name.Equals(bad.ModName, StringComparison.OrdinalIgnoreCase) && m.Enabled && !m.Conflict);
                if (target != null) {
                    library.Toggle(target);
                    disabled++;
                }
            }
            if (disabled > 0) {
                ForgeAudio.Play(ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, "COMPAT_DISABLE_OUTDATED", "disabled=" + disabled);
                Refresh();
                RefreshTools();
                Say("Disabled " + disabled + " outdated mod" + (disabled == 1 ? "" : "s") + " for DLC2 safety.");
            }
            return disabled;
        }

        public int RemoveDuplicateLoaders() {
            if (library == null) return 0;
            string kept;
            var parked = ModCompat.FixDuplicateLoaders(library.Root, out kept);
            if (parked.Count > 0) {
                ForgeAudio.Play(ForgeSound.ToggleOff);
                Refresh();
                RefreshTools();
                Say("Safely parked extra ASI loader (" + string.Join(", ", parked.ToArray()) + " -> *.shrine-off); kept " + kept + " active.");
            }
            return parked.Count;
        }

        public void SetModsFilter(string mode) {
            modsFilterMode = string.IsNullOrEmpty(mode) ? "all" : mode.ToLowerInvariant();
            ForgeAudio.Play(ForgeSound.Tab);
            SyncModsFilterButtons();
            Run(Refresh);
        }

        void SyncModsFilterButtons() {
            StyleFilterBtn(Find<Button>("ModsFilterAll"), modsFilterMode == "all");
            StyleFilterBtn(Find<Button>("ModsFilterOn"), modsFilterMode == "on");
            StyleFilterBtn(Find<Button>("ModsFilterOff"), modsFilterMode == "off");
        }

        void StyleFilterBtn(Button btn, bool active) {
            if (btn == null) return;
            btn.BorderBrush = Brush(active ? "#C8A858" : "#342B22");
            btn.Foreground = Brush(active ? "#F6D86B" : "#9A9182");
            btn.Background = Brush(active ? "#2A2013" : "#15110F");
            btn.FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal;
        }

        public void SetName(string file, string custom) {
            names.Set(file, custom);
            Refresh();
        }

        public void SetModIcon(string file, string icon) {
            modIcons.Set(file, icon);
            Refresh();
        }

        Popup activeIconPopup;

        void OpenIconPicker(Mod item, FrameworkElement anchor) {
            if (library == null || item == null) return;
            if (activeIconPopup != null) { activeIconPopup.IsOpen = false; activeIconPopup = null; }

            var popup = new Popup {
                PlacementTarget = anchor,
                Placement = PlacementMode.Bottom,
                StaysOpen = false,
                AllowsTransparency = true,
                PopupAnimation = PopupAnimation.Fade
            };
            activeIconPopup = popup;

            var outer = new Border {
                Background = Brush("#15110E"),
                BorderBrush = Brush("#C8A858"),
                BorderThickness = new Thickness(1.2),
                CornerRadius = new CornerRadius(5),
                Padding = new Thickness(12, 10, 12, 10),
                Width = 376,
                MaxHeight = 380
            };
            var rootStack = new StackPanel();
            var head = new DockPanel { Margin = new Thickness(0, 0, 0, 8) };
            var clearBtn = new Button {
                Content = "Clear",
                Padding = new Thickness(9, 3, 9, 3),
                FontSize = 11.5,
                Foreground = Brush("#D48A78"),
                ToolTip = "Remove custom icon from this mod"
            };
            DockPanel.SetDock(clearBtn, Dock.Right);
            clearBtn.Click += delegate {
                popup.IsOpen = false;
                Run(delegate {
                    modIcons.Set(item.Name, "");
                    ForgeAudio.Play(ForgeSound.ToggleOff);
                    Refresh();
                    Say("Cleared icon for " + names.Shown(item.Name, item.DisplayName) + ".");
                });
            };
            head.Children.Add(clearBtn);
            head.Children.Add(new TextBlock {
                Text = "Choose icon · " + names.Shown(item.Name, item.DisplayName),
                Foreground = Brush("#F6D86B"),
                FontWeight = FontWeights.SemiBold,
                FontSize = 12.5,
                TextTrimming = TextTrimming.CharacterEllipsis,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(0, 0, 8, 0)
            });
            rootStack.Children.Add(head);

            var scroll = new ScrollViewer {
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                MaxHeight = 266
            };
            var groupsPanel = new StackPanel();
            string currentIcon = modIcons.Get(item.Name);
            foreach (var grp in ModIcons.Library) {
                groupsPanel.Children.Add(new TextBlock {
                    Text = grp.Title.ToUpperInvariant(),
                    Foreground = Brush("#A89A6C"),
                    FontSize = 10.5,
                    FontWeight = FontWeights.SemiBold,
                    Margin = new Thickness(2, groupsPanel.Children.Count == 0 ? 0 : 8, 2, 4)
                });
                var grid = new WrapPanel { Orientation = Orientation.Horizontal };
                foreach (string glyph in grp.Icons) {
                    string chosen = glyph;
                    bool isSel = string.Equals(currentIcon, chosen, StringComparison.Ordinal);
                    var btn = new Button {
                        Content = new TextBlock {
                            Text = chosen,
                            FontFamily = new FontFamily("Segoe UI Emoji, Segoe UI Symbol, Segoe UI"),
                            FontSize = 17,
                            HorizontalAlignment = HorizontalAlignment.Center,
                            VerticalAlignment = VerticalAlignment.Center
                        },
                        Width = 38, Height = 34,
                        Padding = new Thickness(0),
                        Margin = new Thickness(0, 0, 4, 4),
                        Background = Brush(isSel ? "#352613" : "#1C1612"),
                        BorderBrush = Brush(isSel ? "#F6D86B" : "#342B22")
                    };
                    btn.Click += delegate {
                        popup.IsOpen = false;
                        Run(delegate {
                            modIcons.Set(item.Name, chosen);
                            ForgeAudio.Play(ForgeSound.Tab);
                            Refresh();
                            Say("Updated icon for " + names.Shown(item.Name, item.DisplayName) + ".");
                        });
                    };
                    grid.Children.Add(btn);
                }
                groupsPanel.Children.Add(grid);
            }
            scroll.Content = groupsPanel;
            rootStack.Children.Add(scroll);

            // Custom emoji input (paste any emoji with Win + .)
            var customRow = new DockPanel { Margin = new Thickness(0, 8, 0, 0) };
            var applyCustom = new Button {
                Content = "Use",
                Padding = new Thickness(10, 4, 10, 4),
                FontSize = 12,
                Margin = new Thickness(6, 0, 0, 0),
                BorderBrush = Brush("#C8A858"),
                Foreground = Brush("#F6D86B")
            };
            DockPanel.SetDock(applyCustom, Dock.Right);
            var customBox = new TextBox {
                Text = currentIcon,
                MaxLength = 12,
                Padding = new Thickness(7, 4, 7, 4),
                FontFamily = new FontFamily("Segoe UI Emoji, Segoe UI"),
                FontSize = 13,
                ToolTip = "Paste any emoji (press Win + . on Windows)"
            };
            Action commitCustom = delegate {
                popup.IsOpen = false;
                Run(delegate {
                    modIcons.Set(item.Name, customBox.Text);
                    ForgeAudio.Play(ForgeSound.Tab);
                    Refresh();
                });
            };
            applyCustom.Click += delegate { commitCustom(); };
            customBox.KeyDown += delegate(object s, KeyEventArgs e) {
                if (e.Key == Key.Enter) { e.Handled = true; commitCustom(); }
                if (e.Key == Key.Escape) { e.Handled = true; popup.IsOpen = false; }
            };
            customRow.Children.Add(new TextBlock {
                Text = "Custom (Win+.):",
                Foreground = Brush("#9A9182"),
                FontSize = 11.5,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(0, 0, 8, 0)
            });
            customRow.Children.Add(applyCustom);
            customRow.Children.Add(customBox);
            rootStack.Children.Add(customRow);

            outer.Child = rootStack;
            popup.Child = outer;
            popup.IsOpen = true;
        }

        void EditCategory(bool open) {
            Find<Button>("NewCategory").Visibility = open ? Visibility.Collapsed : Visibility.Visible;
            Find<StackPanel>("CategoryEditor").Visibility = open ? Visibility.Visible : Visibility.Collapsed;
            var field = Find<TextBox>("CategoryName");
            field.Clear();
            if (open) field.Focus();
        }

        void AddCategory() {
            string title = Find<TextBox>("CategoryName").Text.Trim();
            Arrangement.Add(library, title);
            EditCategory(false);
            Refresh();
            Say("Drag a mod onto " + title + " to add it.");
        }

        public void Drop(IDataObject data) {
            if (data.GetDataPresent(DataFormats.FileDrop)) Import((string[])data.GetData(DataFormats.FileDrop));
        }


        DispatcherTimer importNoticeTimer;
        DateTime importNoticeStartedUtc;
        double importNoticeRemainingSec;
        bool importNoticeHoverWired;

        void DismissImportNoticeNow() {
            if (importNoticeTimer != null) {
                importNoticeTimer.Stop();
                importNoticeTimer = null;
            }
            var scale = Find<ScaleTransform>("ImportNoticeScale");
            if (scale != null) scale.BeginAnimation(ScaleTransform.ScaleXProperty, null);
            var banner = Find<Border>("ImportNotice");
            if (banner != null) banner.Visibility = Visibility.Collapsed;
        }

        void StartImportNoticeCountdown(double seconds, string accentHex) {
            if (importNoticeTimer != null) {
                importNoticeTimer.Stop();
                importNoticeTimer = null;
            }
            importNoticeRemainingSec = Math.Max(0.2, seconds);
            importNoticeStartedUtc = DateTime.UtcNow;

            var bar = Find<Border>("ImportNoticeProgress");
            if (bar != null) bar.Background = Brush(accentHex);
            var scale = Find<ScaleTransform>("ImportNoticeScale");
            if (scale != null) {
                scale.BeginAnimation(ScaleTransform.ScaleXProperty, null);
                double fromFrac = Math.Max(0.0, Math.Min(1.0, importNoticeRemainingSec / 8.0));
                scale.ScaleX = fromFrac;
                if (!ForgeAudio.HeadlessSilent) {
                    var anim = new System.Windows.Media.Animation.DoubleAnimation(fromFrac, 0.0, TimeSpan.FromSeconds(importNoticeRemainingSec)) {
                        FillBehavior = System.Windows.Media.Animation.FillBehavior.HoldEnd
                    };
                    scale.BeginAnimation(ScaleTransform.ScaleXProperty, anim);
                }
            }
            if (!ForgeAudio.HeadlessSilent) {
                importNoticeTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(importNoticeRemainingSec) };
                importNoticeTimer.Tick += delegate { DismissImportNoticeNow(); };
                importNoticeTimer.Start();
            }
        }

        void ShowImportNotice(string title, string accentHex, List<string> details) {
            var banner = Find<Border>("ImportNotice");
            var body = Find<StackPanel>("ImportNoticeBody");
            if (!importNoticeHoverWired && banner != null) {
                importNoticeHoverWired = true;
                banner.MouseEnter += delegate {
                    if (importNoticeTimer == null || !importNoticeTimer.IsEnabled) return;
                    double elapsed = (DateTime.UtcNow - importNoticeStartedUtc).TotalSeconds;
                    importNoticeRemainingSec = Math.Max(0.5, importNoticeRemainingSec - elapsed);
                    importNoticeTimer.Stop();
                    var sc = Find<ScaleTransform>("ImportNoticeScale");
                    if (sc != null) {
                        double cur = sc.ScaleX;
                        sc.BeginAnimation(ScaleTransform.ScaleXProperty, null);
                        sc.ScaleX = cur;
                    }
                };
                banner.MouseLeave += delegate {
                    if (banner.Visibility != Visibility.Visible) return;
                    string curAccent = "#F6D86B";
                    var bar = Find<Border>("ImportNoticeProgress");
                    var scb = bar != null ? bar.Background as SolidColorBrush : null;
                    if (scb != null) curAccent = scb.Color.ToString();
                    StartImportNoticeCountdown(importNoticeRemainingSec, curAccent);
                };
            }
            body.Children.Clear();
            banner.BorderBrush = Brush(accentHex);
            banner.Background = Brush(accentHex == "#F2A93B" ? "#24190F" : accentHex == "#7CB369" ? "#131C14" : "#1F1A10");
            body.Children.Add(new TextBlock {
                Text = title,
                Foreground = Brush(accentHex),
                FontWeight = FontWeights.SemiBold,
                FontSize = 14,
                TextWrapping = TextWrapping.Wrap
            });
            foreach (string line in details) {
                body.Children.Add(new TextBlock {
                    Text = "• " + line,
                    Foreground = Brush("#ECE8DE"),
                    FontSize = 12,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(4, 3, 0, 0)
                });
            }
            banner.Visibility = Visibility.Visible;
            StartImportNoticeCountdown(8.0, accentHex);
        }

        void Import(string[] paths) {
            if (library == null) { Say("Choose the game folder before importing mods."); return; }
            int ok = 0;
            bool anyAutoFix = false;
            var errors = new List<string>();
            var files = new List<string>();
            var noticeLines = new List<string>();
            var addedNames = new List<string>();
            string skillNote = null;
            var handledDirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string path in paths) {
                string dropName = Path.GetFileName(path.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
                try {
                    if (File.Exists(path) && path.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
                        && handledDirs.Contains(Path.GetDirectoryName(Path.GetFullPath(path)) ?? ""))
                        continue;
                    if (RdbSkins.IsYumiaInjectorTool(path)) {
                        noticeLines.Add(dropName + " — You don't need yumia_mod_insert_into_rdb.exe! Mod Forge patches Nioh 3's RDB natively & reversibly. Just drop the outfit .zip/.rar/.7z or folder here.");
                        anyAutoFix = true;
                        continue;
                    }
                    if (library.LooksLikeSkinPack(path)) {
                        var skinRes = library.ImportSkinPack(path);
                        skillNote = skinRes.Message;
                        anyAutoFix = true;
                        if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                        noticeLines.Add(skinRes.DisplayName + " (Outfit / Skin — added to Skins, starts Off): " + skinRes.Message);
                        ActivityLog.Record(library.Root, "SKIN_IMPORT", skinRes.Slug + " kind=" + skinRes.Kind + " assets=" + skinRes.AssetCount);
                        ok++;
                        continue;
                    }
                    if (library.LooksLikeSkillPack(path)) {
                        if (!prefs.AutoFixLoader) {
                            errors.Add(dropName + " — Auto-fix ASI / dinput8 is Off (turn it On to auto-configure Skill Mod loader DLLs).");
                            continue;
                        }
                        skillNote = library.ImportSkillPack(path);
                        anyAutoFix = true;
                        noticeLines.Add(dropName + " (Skill Mod pack — auto-configured): " + skillNote);
                        ActivityLog.Record(library.Root, "MOD_IMPORT", "SkillPack: " + dropName + " -> " + skillNote);
                        ok++;
                        continue;
                    }
                    if (library.LooksLikeProxyModPack(path)) {
                        if (!prefs.AutoFixLoader) {
                            errors.Add(dropName + " — Auto-fix ASI / dinput8 is Off (standalone dinput8.dll left untouched; turn Auto-fix On to convert to .asi).");
                            continue;
                        }
                        skillNote = library.ImportProxyModPack(path);
                        anyAutoFix = true;
                        if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                        noticeLines.Add(dropName + " (standalone dinput8.dll proxy — auto-fixed to avoid overwriting your ASI loader): " + skillNote);
                        ActivityLog.Record(library.Root, "MOD_IMPORT", "ProxyPack: " + dropName + " -> " + skillNote);
                        ok++;
                        continue;
                    }
                    if (library.LooksLikeGraphicsOverlayPack(path)) {
                        skillNote = library.ImportGraphicsOverlayPack(path, prefs.AutoFixLoader);
                        anyAutoFix = true;
                        if (File.Exists(path)) handledDirs.Add(Path.GetDirectoryName(Path.GetFullPath(path)) ?? "");
                        noticeLines.Add(dropName + " (Graphics overlay — configured for coexistence): " + skillNote);
                        ActivityLog.Record(library.Root, "OVERLAY_IMPORT", dropName + " -> " + skillNote);
                        ok++;
                        continue;
                    }
                    if (library.LooksLikePluginPack(path)) {
                        skillNote = library.ImportPluginPack(path);
                        anyAutoFix = true;
                        noticeLines.Add(dropName + " (Plugin pack — auto-routed to plugins\\): " + skillNote);
                        ActivityLog.Record(library.Root, "MOD_IMPORT", "PluginPack: " + dropName + " -> " + skillNote);
                        ok++;
                        continue;
                    }
                    if (library.LooksLikeMultiModPack(path)) {
                        skillNote = library.ImportModPack(path);
                        anyAutoFix = true;
                        noticeLines.Add(dropName + " (Mod Pack — grouped as a collapsible pack): " + skillNote);
                        ActivityLog.Record(library.Root, "MOD_IMPORT", "ModPack: " + dropName + " -> " + skillNote);
                        ok++;
                        continue;
                    }
                    files.AddRange(Library.Expand(path));
                }
                catch (Exception error) { errors.Add(dropName + " — " + error.Message); }
            }
            foreach (string path in files) {
                try {
                    string added = library.Import(path);
                    addedNames.Add(added);
                    ActivityLog.Record(library.Root, "MOD_IMPORT", added);
                    ok++;
                }
                catch (Exception error) { errors.Add(Path.GetFileName(path) + " — " + error.Message); }
            }
            if (addedNames.Count > 0) {
                noticeLines.Add("Added " + addedNames.Count + " ASI mod" + (addedNames.Count == 1 ? "" : "s")
                    + " (starts Off — click Off → On below to enable): " + string.Join(", ", addedNames.ToArray()));
            }
            foreach (string err in errors) {
                noticeLines.Add("Skipped: " + err);
            }
            Run(Refresh);

            string summary = ok + (ok == 1 ? " mod brought in, off until you turn it on." : " mods brought in, off until you turn them on.");
            if (skillNote != null && files.Count == 0 && errors.Count == 0) summary = skillNote;
            Say(errors.Count == 0 ? summary : summary + " " + errors.Count + " skipped. " + errors[0]);
            if (errors.Count > 0) status.ToolTip = string.Join(Environment.NewLine, errors);

            if (noticeLines.Count > 0) {
                string heading;
                string accent;
                if (ok == 0 && errors.Count > 0) {
                    heading = "Could not import dropped item";
                    accent = "#F2A93B";
                    ForgeAudio.Play(ForgeSound.Warn);
                } else if (anyAutoFix && errors.Count == 0) {
                    heading = "Auto-fixed for coexistence & imported (starts Off)";
                    accent = "#F2D25A";
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                } else if (errors.Count > 0) {
                    heading = "Imported with " + errors.Count + " skipped item" + (errors.Count == 1 ? "" : "s");
                    accent = "#F2A93B";
                    ForgeAudio.Play(ForgeSound.Warn);
                } else {
                    heading = "Imported cleanly (starts Off — toggle On when ready)";
                    accent = "#7CB369";
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                }
                ShowImportNotice(heading, accent, noticeLines);
            }
        }

        public void ToggleAllMods() {
            if (library == null) return;
            var mods = library.Read().Where(m => !m.Conflict).ToList();
            if (mods.Count == 0) {
                Say("No mods to toggle.");
                return;
            }
            bool anyEnabled = mods.Any(m => m.Enabled);
            int changed = 0;
            foreach (var m in mods) {
                if (anyEnabled && m.Enabled) {
                    library.Toggle(m);
                    changed++;
                } else if (!anyEnabled && !m.Enabled) {
                    library.Toggle(m);
                    changed++;
                }
            }
            ForgeAudio.Play(anyEnabled ? ForgeSound.ToggleOff : ForgeSound.ToggleOn);
            ActivityLog.Record(library.Root, "TOGGLE_ALL_MODS", (anyEnabled ? "ALL_OFF" : "ALL_ON") + " count=" + changed);
            Refresh();
            RefreshTools();
            Say(anyEnabled
                ? "Disabled " + changed + (changed == 1 ? " mod." : " mods.")
                : "Enabled " + changed + (changed == 1 ? " mod." : " mods."));
        }

        void Refresh() {
            bool ready = library != null;
            foreach (var name in new[] { "Browse", "Play", "Refresh", "NewCategory" }) Find<Button>(name).IsEnabled = ready;
            Find<TextBlock>("Folder").Text = ready ? library.Root : "No folder yet";
            rows.Children.Clear();
            warnings.Children.Clear();
            warningCount = 0;
            fixNote = null;
            var mods = ready ? library.Read() : new List<Mod>();
            currentCompat = ready ? ModCompat.InspectAll(library.Root, mods) : new CompatReport();
            currentSkinOverlaps = ready ? RdbSkins.DetectOverlaps(RdbSkins.ReadAll(library.Root)) : new Dictionary<string, List<SkinOverlapInfo>>(StringComparer.OrdinalIgnoreCase);
            if (ready) {
                if (prefs.AutoFixLoader) {
                    FixReport fix = ClashReport.Apply(library.Root);
                    if (fix != null) {
                        fixNote = fix.Text;
                        if (fix.Held) {
                            warningCount++;
                            warnings.Children.Add(Seal("Loader settings left unchanged", fix.Text));
                        }
                    }
                }
                if (currentCompat.EnabledOutdated.Count > 0) {
                    warningCount++;
                    string badNames = string.Join(", ", currentCompat.EnabledOutdated.Select(x => names.Shown(x.ModName)).ToArray());
                    string msg = badNames + " uses pre-DLC2 memory offsets and will crash or hang on Nioh 3 DLC2. Disable until updated.";
                    warnings.Children.Add(ActionSeal(
                        "Outdated mod" + (currentCompat.EnabledOutdated.Count == 1 ? "" : "s") + " incompatible with DLC2",
                        msg,
                        "Disable Outdated",
                        "#E85A3F", "#2B120E", "#FFD6CC", "#4A1710",
                        delegate { Run(delegate { DisableOutdatedMods(); }); }));
                }
                if (currentCompat.DuplicateLoaders.Count > 0) {
                    warningCount++;
                    string dupList = string.Join(", ", currentCompat.AllUalLoaders.ToArray());
                    string extraList = string.Join(", ", currentCompat.DuplicateLoaders.ToArray());
                    warnings.Children.Add(ActionSeal(
                        "Duplicate ASI loader detected (" + dupList + ")",
                        "Multiple Ultimate ASI Loaders can load every .asi twice and cause freezes or crashes. Click to safely park " + extraList + " and keep " + currentCompat.PrimaryLoader + ".",
                        "Remove Extra Loader",
                        "#F2A93B", "#24190E", "#F6D86B", "#3D2610",
                        delegate { Run(delegate { RemoveDuplicateLoaders(); }); }));
                }
                foreach (Clash clash in ClashReport.Read(library.Root)) {
                    // Suppress duplicate passive two-loader banner when the 1-click Duplicate ASI Loader banner above is already shown
                    if (currentCompat.DuplicateLoaders.Count > 0
                        && clash.Why != null
                        && clash.Why.IndexOf("Two ASI loaders", StringComparison.OrdinalIgnoreCase) >= 0) {
                        continue;
                    }
                    warningCount++;
                    string detail = !string.IsNullOrWhiteSpace(clash.Why)
                        ? clash.Why
                        : (prefs.AutoFixLoader ? "Both are in the folder." : "Both are in the folder (Auto-fix ASI / dinput8 is Off).");
                    warnings.Children.Add(Seal(clash.Left + " and " + clash.Right, detail));
                }
            }
            foreach (Mod mod in mods.Where(item => item.Conflict)) {
                warningCount++;
                warnings.Children.Add(Seal(ClashTitle(mod), "Both copies are in the folder. Turn one off, or launch anyway."));
            }
            string query = Find<TextBox>("SearchBox").Text;
            bool searching = !string.IsNullOrWhiteSpace(query);
            bool filtering = modsFilterMode != "all";
            Func<Mod, bool> passesFilter = m =>
                modsFilterMode == "on" ? (m.Enabled && !m.Conflict)
                : modsFilterMode == "off" ? (!m.Enabled && !m.Conflict)
                : true;
            int hits = mods.Count(mod => names.Matches(mod.Name, query, mod.DisplayName) && passesFilter(mod));
            int activeMods = mods.Count(m => m.Enabled && !m.Conflict);
            Find<TextBlock>("Count").Text = (searching || filtering)
                ? hits + " of " + mods.Count + " mods"
                : activeMods + " active · " + mods.Count + (mods.Count == 1 ? " mod" : " mods");
            var play = Find<Button>("Play");
            play.Content = warningCount > 0 ? "Launch anyway" : "Launch Nioh 3";
            play.IsEnabled = ready;
            var toggleAllBtn = Find<Button>("ToggleAllModsBtn");
            if (toggleAllBtn != null) {
                var toggleable = mods.Where(m => !m.Conflict).ToList();
                bool anyOn = toggleable.Any(m => m.Enabled);
                toggleAllBtn.IsEnabled = ready && toggleable.Count > 0;
                toggleAllBtn.Content = anyOn ? "Disable all mods" : "Enable all mods";
                toggleAllBtn.BorderBrush = Brush(anyOn ? "#3A3024" : "#8E753F");
                toggleAllBtn.Foreground = Brush(anyOn ? "#F0EAE0" : "#F6D86B");
                toggleAllBtn.ToolTip = anyOn
                    ? "Turn off all " + activeMods + " enabled mods in one click"
                    : "Turn on all " + toggleable.Count + " mods in one click";
            }
            if (mods.Count == 0) {
                rows.Children.Add(new TextBlock {
                    Text = ready ? "Nothing here yet. Drop a mod above." : "Choose the game folder.",
                    Margin = new Thickness(0, 8, 0, 0),
                    Foreground = Brush("#C4BEB0"),
                    TextWrapping = TextWrapping.Wrap
                });
            }
            if (!ready) return;
            // Keep keybinds in sync BEFORE rendering mod cards so conflict/key chips are live!
            if (keybindStore != null && settingsStore != null) {
                try { keybindStore.Reload(library, settingsStore); } catch { }
                UpdateKeybindTabBadge();
            }
            if ((searching || filtering) && hits == 0 && mods.Count > 0)
                rows.Children.Add(new TextBlock {
                    Text = searching
                        ? "No mods match \"" + query.Trim() + "\". Press Esc to clear the search."
                        : "No " + (modsFilterMode == "on" ? "active" : "disabled") + " mods found.",
                    Margin = new Thickness(0, 8, 0, 0), Foreground = Brush("#C4BEB0"), TextWrapping = TextWrapping.Wrap
                });
            // Built-in In-Game Mod Menu feature strip (clearly presented as a native Mod Forge + Engine capability, not a standalone mod)
            bool hasEngineFix = mods.Any(m =>
                string.Equals(m.ModuleKey, "EngineFix", StringComparison.OrdinalIgnoreCase)
                || string.Equals(m.Name, "Nioh3EngineFix.asi", StringComparison.OrdinalIgnoreCase));
            if (hasEngineFix && !searching && !filtering) {
                rows.Children.Add(BuildInGameMenuFeatureBanner());
            }
            var byFile = mods.ToDictionary(mod => mod.Name, StringComparer.OrdinalIgnoreCase);
            List<Category> groups;
            try { groups = Arrangement.Read(library.Root, byFile.Keys.OrderBy(name => name, StringComparer.OrdinalIgnoreCase)); }
            catch (Exception error) {
                Say("Could not read library layout. " + error.Message);
                foreach (var mod in mods.Where(item => names.Matches(item.Name, query, item.DisplayName) && passesFilter(item))) rows.Children.Add(ModRow(mod, null));
                return;
            }
            foreach (var group in groups) {
                var files = group.Mods.Where(byFile.ContainsKey).ToList();
                if (searching || filtering) {
                    files = files.Where(file => names.Matches(file, query, byFile[file].DisplayName) && passesFilter(byFile[file])).ToList();
                    if (files.Count == 0) continue;
                }
                int groupActive = files.Count(f => byFile[f].Enabled && !byFile[f].Conflict);
                var headingWrap = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(12, 7, 12, 7), VerticalAlignment = VerticalAlignment.Center };
                headingWrap.Children.Add(new TextBlock {
                    Text = "◆", Foreground = Brush("#D84A32"), FontSize = 10,
                    Margin = new Thickness(0, 0, 9, 0), VerticalAlignment = VerticalAlignment.Center
                });
                headingWrap.Children.Add(new TextBlock {
                    Text = group.Name, Foreground = Brush("#F2E5C8"), FontWeight = FontWeights.Bold, FontSize = 13.5,
                    TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center
                });
                var heading = new DockPanel { ToolTip = "Drop a mod here to organize it into " + group.Name };
                heading.Background = new LinearGradientBrush(
                    (Color)ColorConverter.ConvertFromString("#221511"),
                    (Color)ColorConverter.ConvertFromString("#130F0D"),
                    0.0);
                var hint = new TextBlock {
                    Text = files.Count == 0 ? "Drop mods here" : (groupActive + " active / " + files.Count),
                    Foreground = Brush(files.Count == 0 ? "#857B6D" : "#D4B254"), FontSize = 11.5, FontWeight = FontWeights.SemiBold,
                    VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0, 12, 0)
                };
                DockPanel.SetDock(hint, Dock.Right);
                heading.Children.Add(hint);
                heading.Children.Add(headingWrap);
                var headBorder = new Border {
                    Child = heading,
                    BorderBrush = Brush("#3E2C1E"),
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(3),
                    Margin = new Thickness(0, rows.Children.Count == 0 ? 2 : 10, 0, 6)
                };
                rows.Children.Add(DropTarget(headBorder, group.Name, null));
                // Group mods that belong to a Mod Pack (2+ mods sharing a PackId) into a single collapsible Mod Pack card
                var packCounts = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
                foreach (var file in files) {
                    string pid = byFile[file].PackId;
                    if (string.IsNullOrEmpty(pid)) continue;
                    int cur;
                    packCounts[pid] = packCounts.TryGetValue(pid, out cur) ? (cur + 1) : 1;
                }
                var emittedPacks = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var file in files) {
                    var item = byFile[file];
                    if (!string.IsNullOrEmpty(item.PackId) && packCounts.ContainsKey(item.PackId) && packCounts[item.PackId] >= 2) {
                        if (!emittedPacks.Add(item.PackId)) continue;
                        var members = files.Where(f => string.Equals(byFile[f].PackId, item.PackId, StringComparison.OrdinalIgnoreCase))
                            .Select(f => byFile[f]).ToList();
                        rows.Children.Add(ModPackCard(item.PackId, item.PackName ?? item.PackId, members, group.Name, searching || filtering));
                    } else {
                        rows.Children.Add(ModRow(item, group.Name));
                    }
                }
            }
            if (activeTab == "keybinds") RefreshKeybinds();
        }

        FrameworkElement BuildInGameMenuFeatureBanner() {
            string kbKey = "F10";
            string padKey = "Start \u00d73";
            if (keybindStore != null && keybindStore.Entries != null) {
                var menuKb = keybindStore.Entries.FirstOrDefault(e =>
                    e != null && e.IsActive && !string.IsNullOrWhiteSpace(e.DisplayKey)
                    && e.Label != null && e.Label.IndexOf("menu", StringComparison.OrdinalIgnoreCase) >= 0
                    && e.Label.IndexOf("gamepad", StringComparison.OrdinalIgnoreCase) < 0
                    && e.ModDisplayName != null && e.ModDisplayName.IndexOf("Engine Fix", StringComparison.OrdinalIgnoreCase) >= 0);
                if (menuKb != null) kbKey = menuKb.DisplayKey;
                var menuPad = keybindStore.Entries.FirstOrDefault(e =>
                    e != null && e.IsActive && !string.IsNullOrWhiteSpace(e.DisplayKey)
                    && e.Label != null && e.Label.IndexOf("gamepad", StringComparison.OrdinalIgnoreCase) >= 0
                    && e.Label.IndexOf("menu", StringComparison.OrdinalIgnoreCase) >= 0
                    && e.ModDisplayName != null && e.ModDisplayName.IndexOf("Engine Fix", StringComparison.OrdinalIgnoreCase) >= 0);
                if (menuPad != null) {
                    padKey = menuPad.DisplayKey.Equals("Start", StringComparison.OrdinalIgnoreCase)
                        ? "Start \u00d73"
                        : menuPad.DisplayKey;
                }
            }
            string hotkeyLabel = kbKey + " · " + padKey;

            var dock = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = dock,
                Margin = new Thickness(0, 0, 0, 10),
                CornerRadius = new CornerRadius(5),
                BorderThickness = new Thickness(1),
                Background = Brush("#16120D"),
                BorderBrush = Brush("#5E4822")
            };
            dock.Children.Add(new Border {
                Width = 4,
                Background = Brush("#E3B94F"),
                CornerRadius = new CornerRadius(4, 0, 0, 4)
            });

            var rightActions = new StackPanel {
                Orientation = Orientation.Horizontal,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(8, 8, 12, 8)
            };
            DockPanel.SetDock(rightActions, Dock.Right);

            var menuSetBtn = new Button {
                Content = "Menu Settings",
                Padding = new Thickness(10, 5, 10, 5),
                Margin = new Thickness(0, 0, 6, 0),
                FontSize = 11.5,
                Background = Brush("#221B12"),
                BorderBrush = Brush("#6B5328"),
                Foreground = Brush("#F6D86B"),
                ToolTip = "Configure the in-game mod menu overlay (style, font size, auto-tabs)"
            };
            menuSetBtn.Click += delegate {
                ForgeAudio.Play(ForgeSound.Tab);
                if (settingsStore != null && settingsStore.Categories != null) {
                    var menuCat = settingsStore.Categories.FirstOrDefault(c =>
                        (c.Name != null && c.Name.IndexOf("Menu", StringComparison.OrdinalIgnoreCase) >= 0)
                        || (c.Id != null && c.Id.IndexOf("menu", StringComparison.OrdinalIgnoreCase) >= 0))
                        ?? settingsStore.Categories.FirstOrDefault(c => c.Group != null && c.Group.IndexOf("Engine", StringComparison.OrdinalIgnoreCase) >= 0);
                    if (menuCat != null) SelectCategory(menuCat.Id);
                }
                SwitchTab("settings");
            };
            rightActions.Children.Add(menuSetBtn);

            var hotkeyBtn = new Button {
                Content = "Hotkey",
                Padding = new Thickness(9, 5, 9, 5),
                FontSize = 11.5,
                Background = Brush("#181410"),
                BorderBrush = Brush("#3F3424"),
                Foreground = Brush("#D8CEBD"),
                ToolTip = "Change the keybind used to open the in-game mod menu"
            };
            hotkeyBtn.Click += delegate {
                ForgeAudio.Play(ForgeSound.Tab);
                SwitchTab("keybinds");
            };
            rightActions.Children.Add(hotkeyBtn);
            dock.Children.Add(rightActions);

            var body = new StackPanel { Margin = new Thickness(12, 9, 8, 9), VerticalAlignment = VerticalAlignment.Center };
            var head = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            head.Children.Add(new TextBlock {
                Text = "\u2726 In-Game Mod Menu",
                Foreground = Brush("#F8E6B2"),
                FontWeight = FontWeights.Bold,
                FontSize = 13.5,
                VerticalAlignment = VerticalAlignment.Center
            });
            var builtInPill = Pill("BUILT-IN FEATURE", "#1A1309", "#E3B94F",
                "Core Mod Forge & Nioh 3 Engine feature — always available in-game without installing a separate menu mod");
            builtInPill.BorderBrush = Brush("#F6D86B");
            head.Children.Add(builtInPill);
            var keyPill = Pill("OPEN IN-GAME: " + hotkeyLabel, "#F6D86B", "#261E11",
                "Press " + hotkeyLabel + " while playing Nioh 3 to open the live overlay");
            keyPill.BorderBrush = Brush("#7A5E2B");
            head.Children.Add(keyPill);
            body.Children.Add(head);

            body.Children.Add(new TextBlock {
                Text = "Runs live inside Nioh 3 — press " + kbKey + " or tap " + padKey + " on controller. Automatically inherits every installed mod's settings & tabs in-game.",
                Foreground = Brush("#C2B8A6"),
                FontSize = 11.8,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 3, 0, 0)
            });
            dock.Children.Add(body);
            return card;
        }

        FrameworkElement ModPackCard(string packId, string packName, List<Mod> members, string category, bool forceExpand, bool isSubPack = false) {
            int total = members.Count;
            int active = members.Count(m => m.Enabled && !m.Conflict);
            bool anyOn = active > 0;
            bool allOn = active == total && total > 0;
            bool anyConflict = members.Any(m => m.Conflict);
            bool anyKbConflict = members.Any(m => m.Enabled && KeybindsForMod(m).Any(k => k.ConflictGroup > 0));
            bool anyDisarmed = library != null && members.Any(m => m.Enabled && !m.Conflict && library.ReadDisarmedAtStart(m) != null);
            bool anyOutdated = currentCompat != null && members.Any(m => {
                var c = currentCompat.ForMod(m.Name);
                return m.Enabled && !m.Conflict && c != null && c.Kind == ModCompatKind.OutdatedKnownBroken;
            });
            bool anyPrePatch = currentCompat != null && members.Any(m => {
                var c = currentCompat.ForMod(m.Name);
                return m.Enabled && !m.Conflict && c != null && c.Kind == ModCompatKind.BuiltBeforeGamePatch;
            });
            bool isExpanded = forceExpand || expandedPacks.Contains(packId);

            var outerStack = new StackPanel { Margin = new Thickness(0, 0, 0, 6) };
            var headerRow = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = headerRow,
                CornerRadius = new CornerRadius(4),
                BorderThickness = new Thickness(1)
            };
            AttachRowHover(card,
                anyConflict ? "#22160F" : anyOn ? "#1D1611" : "#120F0D",
                anyConflict ? "#D48428" : allOn ? "#5A4426" : anyOn ? "#473520" : "#251F19",
                anyConflict ? "#2C1C12" : "#261E17",
                anyConflict ? "#F2A93B" : "#D4B254");

            string barHex = anyConflict ? "#F2A93B" : allOn ? "#F6D86B" : anyOn ? "#D49B3B" : "#362E26";
            headerRow.Children.Add(new Border { Width = 4, Background = Brush(barHex), CornerRadius = new CornerRadius(3, 0, 0, 3) });

            // Expand/collapse chevron
            var chevron = new TextBlock {
                Text = isExpanded ? "▾" : "▸",
                Foreground = Brush("#D4B254"),
                FontSize = 14,
                FontWeight = FontWeights.Bold,
                Width = 22,
                TextAlignment = TextAlignment.Center,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(8, 0, 2, 0),
                Cursor = Cursors.Hand
            };
            headerRow.Children.Add(chevron);

            // Pack emblem
            string packEmoji = packId == "pack:engine-fix" ? "⚡"
                : packId == "pack:side-mods" ? "⚔"
                : packId == "subpack:qol" ? "✨"
                : packId == "subpack:hud" ? "📊"
                : packId == "subpack:combat" ? "⚔"
                : "📦";
            var emblem = new Border {
                Width = 34, Height = 34,
                CornerRadius = new CornerRadius(5),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(2, 8, 0, 8),
                VerticalAlignment = VerticalAlignment.Center,
                Background = Brush(anyOn ? "#261E14" : "#181410"),
                BorderBrush = Brush(anyOn ? "#7A5E2C" : "#342C24"),
                Child = new TextBlock {
                    Text = packEmoji,
                    FontFamily = new FontFamily("Segoe UI Emoji, Segoe UI"),
                    FontSize = 16,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center
                }
            };
            headerRow.Children.Add(emblem);

            // Right-side Edit (for custom packs) + master pack toggle button
            var rightWrap = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0, 12, 0) };
            DockPanel.SetDock(rightWrap, Dock.Right);
            if (library != null && library.IsCustomPack(packName)) {
                var editPackBtn = new Button {
                    Content = "Edit",
                    Padding = new Thickness(9, 6, 9, 6),
                    FontSize = 11.5,
                    Margin = new Thickness(0, 0, 6, 0),
                    Background = Brush("#1A1511"),
                    BorderBrush = Brush("#3E3226"),
                    Foreground = Brush("#C4B79C"),
                    ToolTip = "Edit, rename, or ungroup this custom Mod Pack"
                };
                string capEditName = packName;
                editPackBtn.Click += delegate(object sender, RoutedEventArgs e) {
                    e.Handled = true;
                    OpenModPackDialog(capEditName);
                };
                rightWrap.Children.Add(editPackBtn);
            }
            var masterBtn = new Button {
                Content = allOn ? "On" : anyOn ? ("On (" + active + "/" + total + ")") : "Off",
                MinWidth = 76,
                Padding = new Thickness(12, 6, 12, 6),
                FontWeight = FontWeights.SemiBold,
                FontSize = 12.5,
                Background = Brush(allOn ? "#2B2214" : anyOn ? "#251C12" : "#181411"),
                BorderBrush = Brush(allOn ? "#D4B254" : anyOn ? "#A87E36" : "#3E342A"),
                Foreground = Brush(anyOn ? "#F6D86B" : "#9E9587"),
                ToolTip = anyOn ? "Click to turn all modules in this pack Off" : "Click to turn all modules in this pack On"
            };
            var capMembers = members;
            string capPackName = packName;
            bool targetNext = !anyOn;
            masterBtn.Click += delegate(object sender, RoutedEventArgs e) {
                e.Handled = true;
                Run(delegate {
                    int changed = library.TogglePack(capMembers, targetNext);
                    if (capMembers.Any(m => m.IsFeature) && settingsStore != null) {
                        try { settingsStore.Reload(); } catch { }
                    }
                    ForgeAudio.Play(targetNext ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                    ActivityLog.Record(library.Root, "PACK_TOGGLE", capPackName + " -> " + (targetNext ? "ON" : "OFF") + " (" + changed + ")");
                    Refresh();
                    Say(capPackName + " turned " + (targetNext ? "On" : "Off") + " (" + changed + " module" + (changed == 1 ? "" : "s") + ").");
                });
            };
            rightWrap.Children.Add(masterBtn);
            headerRow.Children.Add(rightWrap);

            // Center title, pills & summary subtitle
            var body = new StackPanel { Margin = new Thickness(12, 9, 8, 9), VerticalAlignment = VerticalAlignment.Center, Cursor = Cursors.Hand };
            var titleBar = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            titleBar.Children.Add(new TextBlock {
                Text = packName,
                Foreground = Brush(anyOn ? "#F7F1E5" : "#ADA496"),
                FontWeight = FontWeights.Bold,
                FontSize = 14.5,
                VerticalAlignment = VerticalAlignment.Center
            });
            titleBar.Children.Add(Pill("MOD PACK · " + active + "/" + total + " ON", anyOn ? "#F6D86B" : "#8A8174", anyOn ? "#292012" : "#171310",
                "Click this pack to expand and toggle individual modules"));
            if (anyKbConflict) {
                titleBar.Children.Add(Pill("⚠ KEYBIND CONFLICT", "#F6D86B", "#3D1810",
                    "A module inside this pack has a keybind conflict — open Keybinds to auto-resolve"));
            }
            if (anyDisarmed) {
                titleBar.Children.Add(Pill("⚠ STARTS OFF IN-GAME", "#F6D86B", "#3D240E",
                    "A module inside this pack starts disarmed in-game — expand pack to enable at start"));
            }
            if (anyOutdated) {
                var op = Pill("⚠ OUTDATED FOR DLC2", "#FFD6CC", "#4A1710",
                    "A mod inside this pack is known-incompatible with Nioh 3 DLC2 — expand pack to disable it");
                op.BorderBrush = Brush("#E85A3F");
                titleBar.Children.Add(op);
            } else if (anyPrePatch) {
                var pp = Pill("⚠ PRE-DLC2 BUILD", "#F6D86B", "#33200D",
                    "A mod inside this pack was compiled before Nioh 3's DLC2 patch");
                pp.BorderBrush = Brush("#D48C2C");
                titleBar.Children.Add(pp);
            }
            body.Children.Add(titleBar);

            string subText;
            var subPackGroups = !isSubPack
                ? members.Where(m => !string.IsNullOrEmpty(m.SubPackId))
                    .GroupBy(m => m.SubPackId, StringComparer.OrdinalIgnoreCase)
                    .OrderBy(g => g.Key == "subpack:qol" ? 0 : g.Key == "subpack:hud" ? 1 : g.Key == "subpack:combat" ? 2 : 3)
                    .ThenBy(g => g.First().SubPackName ?? g.Key, StringComparer.OrdinalIgnoreCase)
                    .ToList()
                : null;
            if (subPackGroups != null && subPackGroups.Count > 0) {
                var subLabels = subPackGroups.Select(g => g.First().SubPackName + " (" + g.Count() + ")").ToArray();
                subText = "Sub-packs: " + string.Join(" · ", subLabels);
            } else {
                var previewNames = members.Select(m => names.Shown(m.Name, m.DisplayName)).Take(6).ToList();
                subText = string.Join(" · ", previewNames.ToArray());
                if (members.Count > 6) subText += " +" + (members.Count - 6) + " more";
            }
            subText += isExpanded ? "  (click to collapse)" : "  (click to expand)";
            body.Children.Add(new TextBlock {
                Text = subText,
                Foreground = Brush("#968D7F"),
                FontSize = 11.5,
                TextTrimming = TextTrimming.CharacterEllipsis,
                Margin = new Thickness(0, 3, 0, 0)
            });
            headerRow.Children.Add(body);

            string capPackId = packId;
            MouseButtonEventHandler toggleExpand = delegate(object sender, MouseButtonEventArgs e) {
                e.Handled = true;
                if (expandedPacks.Contains(capPackId)) expandedPacks.Remove(capPackId);
                else expandedPacks.Add(capPackId);
                ForgeAudio.Play(ForgeSound.Tab);
                Run(Refresh);
            };
            body.MouseLeftButtonUp += toggleExpand;
            chevron.MouseLeftButtonUp += toggleExpand;
            emblem.MouseLeftButtonUp += toggleExpand;

            outerStack.Children.Add(card);
            if (isExpanded) {
                var childHost = new Border {
                    Margin = new Thickness(18, 4, 0, 2),
                    Padding = new Thickness(10, 4, 0, 0),
                    BorderBrush = Brush(isSubPack ? "#4E3C24" : "#3E2E1D"),
                    BorderThickness = new Thickness(2, 0, 0, 0)
                };
                var childStack = new StackPanel();
                if (subPackGroups != null && subPackGroups.Count > 0) {
                    foreach (var g in subPackGroups) {
                        var subMembers = g.ToList();
                        childStack.Children.Add(ModPackCard(g.Key, subMembers[0].SubPackName, subMembers, category, forceExpand, true));
                    }
                    foreach (var ungrouped in members.Where(m => string.IsNullOrEmpty(m.SubPackId))) {
                        childStack.Children.Add(ModRow(ungrouped, category));
                    }
                } else {
                    foreach (var child in members) {
                        childStack.Children.Add(ModRow(child, category));
                    }
                }
                childHost.Child = childStack;
                outerStack.Children.Add(childHost);
            }
            return outerStack;
        }

        void OpenModPackDialog(string editPackName) {
            if (library == null) { Say("Choose the game folder first."); return; }
            var allMods = library.Read();
            if (allMods.Count < 2) {
                ForgeAudio.Play(ForgeSound.Warn);
                Say("Install at least 2 mods before creating a Mod Pack.");
                return;
            }
            bool isEdit = !string.IsNullOrWhiteSpace(editPackName);
            ForgeAudio.Play(ForgeSound.Tab);

            var dlg = new Window {
                Title = isEdit ? ("Edit Mod Pack — " + editPackName) : "Create Mod Pack",
                Owner = Window,
                WindowStartupLocation = WindowStartupLocation.CenterOwner,
                Width = 480,
                Height = 520,
                ResizeMode = ResizeMode.NoResize,
                Background = Brush("#120F0D"),
                Foreground = Brush("#F4EFE6")
            };
            var root = new DockPanel { Margin = new Thickness(18) };

            var header = new StackPanel { Margin = new Thickness(0, 0, 0, 12) };
            DockPanel.SetDock(header, Dock.Top);
            header.Children.Add(new TextBlock {
                Text = isEdit ? "Edit Custom Mod Pack" : "Create Custom Mod Pack",
                FontSize = 16,
                FontWeight = FontWeights.Bold,
                Foreground = Brush("#F6D86B")
            });
            header.Children.Add(new TextBlock {
                Text = "Group 2 or more installed mods into one collapsible pack card with a shared On/Off switch.",
                FontSize = 12,
                Foreground = Brush("#A79E8F"),
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 4, 0, 10)
            });
            header.Children.Add(new TextBlock {
                Text = "Pack name",
                FontSize = 12,
                Foreground = Brush("#D4C9B6"),
                Margin = new Thickness(0, 0, 0, 4)
            });
            var nameBox = new TextBox {
                Text = isEdit ? editPackName : "",
                MaxLength = 60,
                Padding = new Thickness(9, 6, 9, 6),
                FontSize = 13,
                Background = Brush("#1B1612"),
                Foreground = Brush("#F7F1E5"),
                BorderBrush = Brush("#4A3B28"),
                CaretBrush = Brush("#F6D86B")
            };
            header.Children.Add(nameBox);
            var errText = new TextBlock {
                Text = "",
                Foreground = Brush("#F2A93B"),
                FontSize = 12,
                Margin = new Thickness(0, 6, 0, 0),
                Visibility = Visibility.Collapsed
            };
            header.Children.Add(errText);
            root.Children.Add(header);

            var footer = new DockPanel { Margin = new Thickness(0, 12, 0, 0) };
            DockPanel.SetDock(footer, Dock.Bottom);
            if (isEdit) {
                var ungroupBtn = new Button {
                    Content = "Ungroup Pack",
                    Padding = new Thickness(12, 6, 12, 6),
                    FontSize = 12,
                    Background = Brush("#2A1410"),
                    BorderBrush = Brush("#7A3326"),
                    Foreground = Brush("#F29B88"),
                    ToolTip = "Remove the pack grouping (no mod files are deleted)"
                };
                DockPanel.SetDock(ungroupBtn, Dock.Left);
                ungroupBtn.Click += delegate {
                    Run(delegate {
                        library.UngroupCustomPack(editPackName);
                        ForgeAudio.Play(ForgeSound.ToggleOff);
                        ActivityLog.Record(library.Root, "PACK_UNGROUP", editPackName);
                        dlg.Close();
                        Refresh();
                        Say("Ungrouped Mod Pack \"" + editPackName + "\" (all mods kept).");
                    });
                };
                footer.Children.Add(ungroupBtn);
            }
            var btnRow = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
            var cancelBtn = new Button { Content = "Cancel", Padding = new Thickness(14, 6, 14, 6), FontSize = 12.5, Margin = new Thickness(0, 0, 8, 0) };
            cancelBtn.Click += delegate { dlg.Close(); };
            var saveBtn = new Button {
                Content = isEdit ? "Save Pack" : "Create Pack",
                Padding = new Thickness(16, 6, 16, 6),
                FontSize = 12.5,
                FontWeight = FontWeights.SemiBold,
                Background = Brush("#2B2214"),
                BorderBrush = Brush("#D4B254"),
                Foreground = Brush("#F6D86B")
            };
            btnRow.Children.Add(cancelBtn);
            btnRow.Children.Add(saveBtn);
            footer.Children.Add(btnRow);
            root.Children.Add(footer);

            var checkMap = new List<Tuple<CheckBox, Mod>>();
            var listStack = new StackPanel { Margin = new Thickness(4) };
            foreach (var m in allMods) {
                bool preChecked = isEdit && string.Equals(m.PackName, editPackName, StringComparison.OrdinalIgnoreCase);
                string label = names.Shown(m.Name, m.DisplayName);
                string meta = label.Equals(m.Name, StringComparison.OrdinalIgnoreCase) ? "" : ("  (" + m.Name + ")");
                if (!string.IsNullOrEmpty(m.PackName) && !preChecked) meta += "  [in: " + m.PackName + "]";
                var cb = new CheckBox {
                    Content = label + meta,
                    IsChecked = preChecked,
                    Foreground = Brush("#ECE6DA"),
                    FontSize = 12.5,
                    Margin = new Thickness(4, 4, 4, 4)
                };
                checkMap.Add(Tuple.Create(cb, m));
                listStack.Children.Add(cb);
            }
            var scroll = new ScrollViewer {
                Content = listStack,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Background = Brush("#171310")
            };
            var listBorder = new Border {
                Child = scroll,
                BorderBrush = Brush("#362B20"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(4)
            };
            root.Children.Add(listBorder);

            saveBtn.Click += delegate {
                string newName = (nameBox.Text ?? "").Trim();
                var selected = checkMap.Where(t => t.Item1.IsChecked == true).Select(t => t.Item2.Name).ToList();
                if (string.IsNullOrWhiteSpace(newName)) {
                    errText.Text = "Enter a pack name.";
                    errText.Visibility = Visibility.Visible;
                    return;
                }
                if (selected.Count < 2) {
                    errText.Text = "Select at least 2 mods for the Mod Pack.";
                    errText.Visibility = Visibility.Visible;
                    return;
                }
                Run(delegate {
                    library.SaveCustomPackExact(isEdit ? editPackName : null, newName, selected);
                    // Keep all pack members in the same category so they collapse together cleanly
                    try {
                        var cats = Arrangement.Read(library.Root, allMods.Select(x => x.Name));
                        var anchorObj = cats.FirstOrDefault(c => c.Mods.Contains(selected[0], StringComparer.OrdinalIgnoreCase));
                        string anchorCat = anchorObj != null ? anchorObj.Name : Arrangement.Ungrouped;
                        foreach (string modName in selected.Skip(1)) {
                            Arrangement.Move(library, modName, anchorCat, null, false);
                        }
                    } catch { }
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                    ActivityLog.Record(library.Root, isEdit ? "PACK_EDIT" : "PACK_CREATE", newName + " (" + selected.Count + " mods)");
                    dlg.Close();
                    Refresh();
                    Say((isEdit ? "Updated" : "Created") + " Mod Pack \"" + newName + "\" with " + selected.Count + " mods.");
                });
            };

            dlg.Content = root;
            nameBox.Focus();
            dlg.ShowDialog();
        }

        SettingCategory FindSettingCategoryObjForMod(Mod item) {
            if (settingsStore == null || item == null) return null;
            if (item.IsFeature) {
                if (!string.IsNullOrEmpty(item.ParentModuleKey) && !string.IsNullOrEmpty(item.FeatureSection)) {
                    string exactId = item.ParentModuleKey + ":" + item.FeatureSection;
                    var exact = settingsStore.Categories.FirstOrDefault(c => c.Id.Equals(exactId, StringComparison.OrdinalIgnoreCase));
                    if (exact != null) return exact;
                }
                if (!string.IsNullOrEmpty(item.ParentModuleKey)) {
                    var byManifest = settingsStore.Categories.FirstOrDefault(c => c.Id.Equals("Manifest:" + item.ParentModuleKey, StringComparison.OrdinalIgnoreCase));
                    if (byManifest != null) return byManifest;
                }
                if (!string.IsNullOrEmpty(item.FeatureIniPath)) {
                    string iniName = Path.GetFileName(item.FeatureIniPath);
                    var byIniFile = settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals(iniName, StringComparison.OrdinalIgnoreCase));
                    if (byIniFile != null) return byIniFile;
                }
                return null;
            }
            string stem = Path.GetFileNameWithoutExtension(item.Name.Replace('/', '\\'));
            string key = item.ModuleKey ?? stem;
            if (string.IsNullOrEmpty(stem)) return null;
            if (item.IsOverlay && !string.IsNullOrEmpty(item.DisplayName)) {
                if (item.DisplayName.Equals("ReShade", StringComparison.OrdinalIgnoreCase))
                    return settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals("ReShade.ini", StringComparison.OrdinalIgnoreCase));
                if (item.DisplayName.Equals("OptiScaler", StringComparison.OrdinalIgnoreCase))
                    return settingsStore.Categories.FirstOrDefault(c => !string.IsNullOrEmpty(c.IniPath) && Path.GetFileName(c.IniPath).Equals("OptiScaler.ini", StringComparison.OrdinalIgnoreCase));
            }
            if (stem.Equals("Nioh3EngineFix", StringComparison.OrdinalIgnoreCase) || key.Equals("EngineFix", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Group == "Engine Fix");
            if (stem.Equals("Nioh3BossRematch", StringComparison.OrdinalIgnoreCase) || key.Equals("BossRematch", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Group == "Boss Rematch");
            if (stem.Equals("Nioh3CamKiProbe", StringComparison.OrdinalIgnoreCase) || key.Equals("CamKi", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Id == "CamKi:Camera");
            if (stem.Equals("Nioh3Training", StringComparison.OrdinalIgnoreCase) || key.Equals("Training", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Group == "Training");
            if (stem.Equals("Nioh3SkillMod", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Id == "SkillMod:SkillMod.yaml");
            var byIni = settingsStore.Categories.FirstOrDefault(c =>
                !string.IsNullOrEmpty(c.IniPath)
                && Path.GetFileNameWithoutExtension(c.IniPath).Equals(stem, StringComparison.OrdinalIgnoreCase));
            if (byIni != null) return byIni;
            return settingsStore.Categories.FirstOrDefault(c =>
                c.Id.Equals("Manifest:" + key, StringComparison.OrdinalIgnoreCase));
        }

        string FindSettingCategoryForMod(Mod item) {
            var cat = FindSettingCategoryObjForMod(item);
            return cat != null ? cat.Id : null;
        }

        string ModFileSizeText(Mod item) {
            if (library == null || item == null || item.IsFeature) return "";
            if (item.IsSkin && item.Bytes > 0) {
                if (item.Bytes >= 1048576) return (item.Bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
                return Math.Max(1, item.Bytes / 1024) + " KB";
            }
            try {
                string rel = item.Name.Replace('/', '\\');
                string onPath = Path.Combine(library.Root, rel);
                string offPath = onPath + Library.Parked;
                string actual = File.Exists(onPath) ? onPath : (File.Exists(offPath) ? offPath : null);
                if (actual == null && item.IsModule && !string.IsNullOrEmpty(item.SourceFile)) {
                    string mp = Path.Combine(library.Root, item.SourceFile.Replace('/', '\\'));
                    if (File.Exists(mp)) actual = mp;
                }
                if (actual == null) return "";
                long bytes = new FileInfo(actual).Length;
                if (bytes >= 1048576) return (bytes / 1048576.0).ToString("0.0", CultureInfo.InvariantCulture) + " MB";
                return Math.Max(1, bytes / 1024) + " KB";
            } catch { return ""; }
        }

        List<KeybindEntry> KeybindsForMod(Mod item) {
            var list = new List<KeybindEntry>();
            if (keybindStore == null || item == null) return list;
            string stem = Path.GetFileNameWithoutExtension(item.Name.Replace('/', '\\'));
            foreach (var e in keybindStore.Entries) {
                if (!e.IsActive) continue;
                bool match = string.Equals(e.ModKey, item.Name, StringComparison.OrdinalIgnoreCase)
                    || (item.IsOverlay && !string.IsNullOrEmpty(item.DisplayName) && string.Equals(e.ModKey, item.DisplayName, StringComparison.OrdinalIgnoreCase))
                    || (!string.IsNullOrEmpty(item.ModuleKey) && string.Equals(e.ModKey, item.ModuleKey, StringComparison.OrdinalIgnoreCase))
                    || (!string.IsNullOrEmpty(stem) && !string.IsNullOrEmpty(e.IniPath)
                        && Path.GetFileNameWithoutExtension(e.IniPath).Equals(stem, StringComparison.OrdinalIgnoreCase));
                if (match) list.Add(e);
            }
            return list;
        }

        FrameworkElement ModRow(Mod item, string category) {
                var row = new DockPanel { LastChildFill = true };
                var card = new Border {
                    Child = row,
                    CornerRadius = new CornerRadius(4),
                    BorderThickness = new Thickness(1),
                    Margin = new Thickness(0, 0, 0, 6)
                };
                ModCompatIssue compatIssue = currentCompat != null ? currentCompat.ForMod(item.Name) : null;
                bool isOutdatedBroken = compatIssue != null && compatIssue.Kind == ModCompatKind.OutdatedKnownBroken;
                bool isOutdatedOn = isOutdatedBroken && item.Enabled && !item.Conflict;
                AttachRowHover(card,
                    isOutdatedOn ? "#26120F" : item.Conflict ? "#22160F" : item.Enabled ? "#1A1410" : "#120F0D",
                    isOutdatedOn ? "#E85A3F" : item.Conflict ? "#D48428" : item.Enabled ? "#443624" : "#251F19",
                    isOutdatedOn ? "#331814" : item.Conflict ? "#2C1C12" : "#241C16",
                    isOutdatedOn ? "#FF7B63" : item.Conflict ? "#F2A93B" : "#C4A252");

                string bar = isOutdatedOn ? "#E85A3F" : item.Conflict ? "#F2A93B" : item.Enabled ? "#F6D86B" : "#362E26";
                row.Children.Add(new Border { Width = 4, Background = Brush(bar), CornerRadius = new CornerRadius(3, 0, 0, 3) });
                if (category != null) {
                    row.Children.Add(new TextBlock {
                        Text = "\u283f", Foreground = Brush("#7D7366"), Cursor = Cursors.SizeAll,
                        Margin = new Thickness(9, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center,
                        ToolTip = "Drag to move or reorder this mod"
                    });
                    row.Tag = item.Name;
                    row.MouseLeftButtonDown += delegate(object sender, MouseButtonEventArgs e) {
                        pressedRow = row;
                        pressPoint = e.GetPosition(Window);
                    };
                }

                // Clickable Mod Icon Medallion (opens big curated emoji/icon library)
                string pickedIcon = modIcons.Get(item.Name);
                bool hasIcon = !string.IsNullOrEmpty(pickedIcon);
                var emblem = new Border {
                    Width = 36, Height = 36,
                    CornerRadius = new CornerRadius(5),
                    BorderThickness = new Thickness(1),
                    Margin = new Thickness(10, 8, 0, 8),
                    VerticalAlignment = VerticalAlignment.Center,
                    Cursor = Cursors.Hand,
                    ToolTip = hasIcon
                        ? "Click to change or clear icon"
                        : "Click to choose an icon from the emoji library"
                };
                string emNormBg = hasIcon ? "#201712" : (item.Enabled ? "#191410" : "#14110F");
                string emNormBd = item.Conflict ? "#F2A93B" : hasIcon ? "#9A7A3A" : (item.Enabled ? "#463928" : "#2D261F");
                AttachRowHover(emblem, emNormBg, emNormBd, "#2D2116", "#F6D86B");
                emblem.Child = new TextBlock {
                    Text = hasIcon ? pickedIcon : "\u25C7",
                    FontFamily = hasIcon
                        ? new FontFamily("Segoe UI Emoji, Segoe UI Symbol, Segoe UI")
                        : new FontFamily("Segoe UI"),
                    Foreground = Brush(hasIcon ? "#F5EFE3" : (item.Enabled ? "#8C7A54" : "#595248")),
                    FontSize = hasIcon ? 18 : 14,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center
                };
                emblem.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                    e.Handled = true;
                    OpenIconPicker(item, emblem);
                };
                row.Children.Add(emblem);

                var actions = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 8, 12, 8) };
                DockPanel.SetDock(actions, Dock.Right);

                SettingCategory settingCat = FindSettingCategoryObjForMod(item);
                if (settingCat != null) {
                    string targetCat = settingCat.Id;
                    var gearBtn = new Button {
                        Content = "\u2699",
                        Width = 36,
                        Padding = new Thickness(0, 5, 0, 5),
                        Margin = new Thickness(0, 0, 7, 0),
                        FontSize = 14,
                        Foreground = Brush("#D8B658"),
                        ToolTip = "Open settings for " + names.Shown(item.Name, item.DisplayName) + " (" + settingCat.IniDisplay + ")"
                    };
                    gearBtn.Click += delegate {
                        ForgeAudio.Play(ForgeSound.Tab);
                        SelectCategory(targetCat);
                        SwitchTab("settings");
                    };
                    actions.Children.Add(gearBtn);
                }

                if (!item.IsFeature) {
                    var delBtn = new Button {
                        Content = "\u2715",
                        Width = 34,
                        Padding = new Thickness(0, 5, 0, 5),
                        Margin = new Thickness(0, 0, 7, 0),
                        FontSize = 12.5,
                        Foreground = Brush("#C27D70"),
                        BorderBrush = Brush("#3E2520"),
                        Background = Brush("#1A110F"),
                        ToolTip = "Delete " + names.Shown(item.Name, item.DisplayName) + "..."
                    };
                    delBtn.Click += delegate { ConfirmAndDeleteMod(item); };
                    actions.Children.Add(delBtn);
                }

                string label = item.Conflict ? "Conflict" : item.Enabled ? "On" : "Off";
                var button = new Button {
                    Content = label,
                    Width = 86,
                    Padding = new Thickness(10, 5, 10, 5),
                    IsEnabled = !item.Conflict,
                    Background = Brush(item.Enabled ? "#2D2112" : "#15110F"),
                    BorderBrush = Brush(item.Conflict ? "#F2A93B" : item.Enabled ? "#D4B254" : "#342B22"),
                    Foreground = Brush(item.Conflict ? "#F2A93B" : item.Enabled ? "#F6D86B" : "#9A9182"),
                    FontWeight = item.Enabled ? FontWeights.Bold : FontWeights.Normal
                };
                button.Click += delegate {
                    if (item.Conflict) return;
                    Run(delegate {
                        bool now = library.Toggle(item);
                        ForgeAudio.Play(now ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                        ActivityLog.Record(library.Root, item.IsFeature ? "FEATURE_TOGGLE" : "MOD_TOGGLE", item.Name + " -> " + (now ? "ON" : "OFF"));
                        if (item.IsFeature && settingsStore != null) {
                            try { settingsStore.Reload(); } catch { }
                        }
                        Refresh();
                        bool liveNow = item.IsFeature && item.FeatureLive && LiveBridge.IsGameRunning();
                        Say(names.Shown(item.Name, item.DisplayName) + (now
                            ? (liveNow ? " enabled — applied live in-game." : " enabled — ready for launch.")
                            : (liveNow ? " disabled — applied live in-game." : " disabled.")));
                    });
                };
                actions.Children.Add(button);
                row.Children.Add(actions);

                var text = new StackPanel { Margin = new Thickness(12, 8, 4, 8), VerticalAlignment = VerticalAlignment.Center };
                string shown = names.Shown(item.Name, item.DisplayName);
                var titleBar = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
                var title = new TextBlock {
                    Text = shown,
                    Foreground = Brush(item.Enabled ? "#F7F1E5" : "#ADA496"),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = 14.5,
                    Cursor = Cursors.Hand,
                    VerticalAlignment = VerticalAlignment.Center,
                    ToolTip = "Click to rename this mod"
                };
                title.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                    e.Handled = true;
                    BeginRename(item, titleBar, title);
                };
                titleBar.Children.Add(title);

                // Type badge
                string typeLabel = item.IsFeature ? "BUILT-IN" : item.IsSkin ? "SKIN" : item.IsOverlay ? "OVERLAY" : item.IsModule ? "MODULE" : item.Name.StartsWith("plugins/", StringComparison.OrdinalIgnoreCase) ? "PLUGIN" : "ASI";
                string typeColor = item.IsFeature ? (item.Enabled ? "#76D4BE" : "#5F8A80")
                    : item.IsSkin ? (item.Enabled ? "#E8A4D8" : "#8F6F88")
                    : (item.Enabled ? "#B89B5E" : "#776F63");
                titleBar.Children.Add(Pill(typeLabel, typeColor, "#15110E",
                    item.IsFeature ? ("Built-in feature inside " + (item.ParentModuleKey ?? "EngineFix") + (item.FeatureLive ? " · supports live hot-reload" : "")) : ("Mod format: " + typeLabel)));
                if (item.IsFeature && item.Enabled && !item.ParentEnabled) {
                    var parPill = Pill("⚠ NEEDS " + (item.ParentModuleKey ?? "HOST").ToUpperInvariant() + " ON", "#F6D86B", "#33200D",
                        "This built-in feature runs inside " + (item.ParentModuleName ?? item.ParentModuleKey) + " — enable the host module for it to take effect.");
                    parPill.BorderBrush = Brush("#D48C2C");
                    titleBar.Children.Add(parPill);
                }
                // Skin slot overlap badge if two enabled outfits modify the same game model/texture hash
                List<SkinOverlapInfo> skinOvs;
                if (item.IsSkin && item.Enabled && currentSkinOverlaps != null && currentSkinOverlaps.TryGetValue(item.Name, out skinOvs) && skinOvs.Count > 0) {
                    string firstOther = skinOvs[0].OtherName;
                    string tip = string.Join("; ", skinOvs.Select(o => "Shares " + o.SharedAssets + " asset(s) with " + o.OtherName).ToArray())
                        + " — both modify the same outfit slot; toggle one Off if pieces clip.";
                    var ovPill = Pill("⚠ OVERLAPS " + firstOther.ToUpperInvariant(), "#F6D86B", "#33200D", tip);
                    ovPill.BorderBrush = Brush("#D48C2C");
                    titleBar.Children.Add(ovPill);
                }

                // Config / Settings pill (clickable -> opens Settings for this mod)
                if (settingCat != null) {
                    int setCount = settingCat.Items.Count;
                    string capCatId = settingCat.Id;
                    var cfgPill = Pill(Path.GetFileName(settingCat.IniPath) + " · " + setCount, "#D4B254", "#1E1710",
                        "Click to edit " + setCount + " settings in " + settingCat.IniDisplay);
                    cfgPill.Cursor = Cursors.Hand;
                    cfgPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                        e.Handled = true;
                        ForgeAudio.Play(ForgeSound.Tab);
                        SelectCategory(capCatId);
                        SwitchTab("settings");
                    };
                    titleBar.Children.Add(cfgPill);
                }

                // Keybind / Conflict pill (clickable -> opens Keybinds!)
                var modKeys = KeybindsForMod(item);
                if (modKeys.Count > 0) {
                    var clashEntry = modKeys.FirstOrDefault(k => k.ConflictGroup > 0);
                    if (clashEntry != null) {
                        var kbPill = Pill("⚠ " + clashEntry.DisplayKey + " CONFLICT", "#F6D86B", "#3D1810",
                            "Keybind conflict with " + string.Join(", ", clashEntry.ConflictsWith.ToArray()) + " — click to resolve in Keybinds");
                        kbPill.BorderBrush = Brush("#F2A93B");
                        kbPill.Cursor = Cursors.Hand;
                        kbPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                            e.Handled = true;
                            ForgeAudio.Play(ForgeSound.Tab);
                            SwitchTab("keybinds");
                        };
                        titleBar.Children.Add(kbPill);
                    } else {
                        string previewKeys = string.Join(", ", modKeys.Take(2).Select(k => k.DisplayKey).Distinct().ToArray());
                        if (modKeys.Count > 2) previewKeys += " +" + (modKeys.Count - 2);
                        var kbPill = Pill("KEY: " + previewKeys, "#C8B894", "#1B1612",
                            "Active shortcuts — click to edit in Keybinds");
                        kbPill.Cursor = Cursors.Hand;
                        kbPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                            e.Handled = true;
                            ForgeAudio.Play(ForgeSound.Tab);
                            SwitchTab("keybinds");
                        };
                        titleBar.Children.Add(kbPill);
                    }
                }
                // Disarmed-at-start warning pill (e.g. Cancel Mod's cancel.ini ships with enabled_at_start=0)
                Library.DisarmedAtStartInfo disarmed = (item.Enabled && !item.Conflict && library != null)
                    ? library.ReadDisarmedAtStart(item) : null;
                if (disarmed != null) {
                    var capDisarmed = disarmed;
                    var disarmPill = Pill("⚠ STARTS OFF IN-GAME", "#F6D86B", "#3D240E",
                        capDisarmed.IniName + " has enabled_at_start=0 — stays off in-game until you press " + capDisarmed.HotkeyLabel + ". Click to set enabled_at_start=1.");
                    disarmPill.BorderBrush = Brush("#F2A93B");
                    disarmPill.Cursor = Cursors.Hand;
                    disarmPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                        e.Handled = true;
                        Run(delegate {
                            Library.EnableModAtStart(library.Root, capDisarmed.IniPath, capDisarmed.Section);
                            ForgeAudio.Play(ForgeSound.ToggleOn);
                            ActivityLog.Record(library.Root, "ENABLE_AT_START", capDisarmed.IniName + " -> enabled_at_start=1");
                            Refresh();
                            Say("Set enabled_at_start=1 in " + capDisarmed.IniName + " — it will now start active in-game.");
                        });
                    };
                    titleBar.Children.Add(disarmPill);
                }
                // DLC2+ mod compatibility badges (Tier 1 known-broken & Tier 2 pre-patch build)
                if (compatIssue != null) {
                    if (compatIssue.Kind == ModCompatKind.OutdatedKnownBroken) {
                        var outPill = Pill(compatIssue.Badge, "#FFD6CC", "#4A1710",
                            compatIssue.Detail + (item.Enabled ? " Click to disable now." : ""));
                        outPill.BorderBrush = Brush("#E85A3F");
                        if (item.Enabled && !item.Conflict) {
                            outPill.Cursor = Cursors.Hand;
                            var capMod = item;
                            outPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                                e.Handled = true;
                                Run(delegate {
                                    library.Toggle(capMod);
                                    ForgeAudio.Play(ForgeSound.ToggleOff);
                                    ActivityLog.Record(library.Root, "COMPAT_DISABLE_OUTDATED", capMod.Name);
                                    Refresh();
                                    RefreshTools();
                                    Say("Disabled outdated mod " + names.Shown(capMod.Name, capMod.DisplayName) + " for DLC2 safety.");
                                });
                            };
                        }
                        titleBar.Children.Add(outPill);
                    } else if (compatIssue.Kind == ModCompatKind.BuiltBeforeGamePatch) {
                        var prePill = Pill(compatIssue.Badge, "#F6D86B", "#33200D", compatIssue.Detail);
                        prePill.BorderBrush = Brush("#D48C2C");
                        titleBar.Children.Add(prePill);
                    }
                }
                text.Children.Add(titleBar);

                // Clean metadata subtitle (real filename as its own TextBlock + file size + status)
                bool showRealName = names.HasCustom(item.Name)
                    || !string.Equals(shown, item.Name, StringComparison.OrdinalIgnoreCase);
                string sizeStr = ModFileSizeText(item);
                if (item.Conflict) {
                    if (showRealName) {
                        text.Children.Add(new TextBlock {
                            Text = item.Name,
                            Foreground = Brush("#8F8678"),
                            FontSize = 11.5,
                            Margin = new Thickness(0, 2, 0, 0)
                        });
                    }
                    text.Children.Add(new TextBlock {
                        Text = ClashTitle(item),
                        Foreground = Brush("#F2A93B"),
                        FontSize = 12,
                        Margin = new Thickness(0, 3, 0, 0)
                    });
                } else {
                    if (!string.IsNullOrWhiteSpace(item.Description)) {
                        text.Children.Add(new TextBlock {
                            Text = item.Description,
                            Foreground = Brush("#BEB5A5"),
                            FontSize = 11.8,
                            TextWrapping = TextWrapping.Wrap,
                            Margin = new Thickness(0, 2, 0, 0)
                        });
                    }
                    var subRow = new WrapPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 2, 0, 0) };
                    string metaLeft = item.IsFeature
                        ? ((item.ParentModuleKey ?? "EngineFix") + " · [" + item.FeatureSection + "] " + item.FeatureKey)
                        : (showRealName ? item.Name : "");
                    if (!string.IsNullOrEmpty(metaLeft)) {
                        subRow.Children.Add(new TextBlock {
                            Text = metaLeft,
                            Foreground = Brush("#9A9182"),
                            FontSize = 11.5
                        });
                    }
                    var tailParts = new List<string>();
                    if (!string.IsNullOrEmpty(sizeStr)) tailParts.Add(sizeStr);
                    if (item.IsSkin && !string.IsNullOrWhiteSpace(item.SkinMeta)) tailParts.Add(item.SkinMeta);
                    if (item.IsFeature) {
                        tailParts.Add(item.Enabled
                            ? (item.FeatureLive ? "Active · Applies live in-game" : "Active · Ready for launch")
                            : "Off · Click On to enable");
                    } else {
                        tailParts.Add(item.Enabled ? "Active · Ready for launch" : "Off · Click On to enable");
                    }
                    subRow.Children.Add(new TextBlock {
                        Text = (!string.IsNullOrEmpty(metaLeft) ? "  ·  " : "") + string.Join("  ·  ", tailParts.ToArray()),
                        Foreground = Brush("#7E766A"),
                        FontSize = 11.5
                    });
                    text.Children.Add(subRow);
                    if (disarmed != null) {
                        text.Children.Add(new TextBlock {
                            Text = "Starts disarmed in-game (" + disarmed.IniName + ": enabled_at_start=0) — press " + disarmed.HotkeyLabel + " in-game or click the warning pill to enable at start.",
                            Foreground = Brush("#F2A93B"),
                            FontSize = 11.5,
                            TextWrapping = TextWrapping.Wrap,
                            Margin = new Thickness(0, 3, 0, 0)
                        });
                    }
                    if (isOutdatedOn) {
                        text.Children.Add(new TextBlock {
                            Text = compatIssue.ShortReason + " — click the red badge or Off to disable until updated for DLC2.",
                            Foreground = Brush("#FF8C73"),
                            FontSize = 11.5,
                            TextWrapping = TextWrapping.Wrap,
                            Margin = new Thickness(0, 3, 0, 0)
                        });
                    }
                }
                row.Children.Add(text);
                return category == null ? (FrameworkElement)card : DropTarget(card, category, item.Name);
        }

        void ConfirmAndDeleteMod(Mod item) {
            if (library == null || item == null) return;
            if (LiveBridge.IsGameRunning()) {
                ForgeAudio.Play(ForgeSound.Warn);
                Say("Close Nioh 3 before deleting mod files.");
                return;
            }
            ForgeAudio.Play(ForgeSound.Warn);
            string shown = names.Shown(item.Name, item.DisplayName);
            string cfgPath = library.CompanionConfigPath(item);

            bool confirmed = false;
            bool deleteCfg = false;

            var dlg = new Window {
                Title = "Delete Mod — Nioh 3 Mod Forge",
                Owner = Window,
                Width = 450,
                SizeToContent = SizeToContent.Height,
                WindowStartupLocation = WindowStartupLocation.CenterOwner,
                ResizeMode = ResizeMode.NoResize,
                Background = Brush("#14100E"),
                Foreground = Brush("#F4EFE6")
            };

            var stack = new StackPanel { Margin = new Thickness(20) };
            stack.Children.Add(new TextBlock {
                Text = "DELETE MOD",
                Foreground = Brush("#E27D6A"),
                FontSize = 11,
                FontWeight = FontWeights.Bold,
                Margin = new Thickness(0, 0, 0, 6)
            });
            stack.Children.Add(new TextBlock {
                Text = "Permanently remove \"" + shown + "\" from your Nioh 3 folder?",
                Foreground = Brush("#F7F1E5"),
                FontSize = 14.5,
                FontWeight = FontWeights.SemiBold,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 6)
            });
            stack.Children.Add(new TextBlock {
                Text = "File: " + item.Name + (item.Enabled ? " (currently On)" : " (currently Off)")
                    + (item.IsModule ? " — removes the module subfolder." : " — cannot be undone without re-importing the mod."),
                Foreground = Brush("#ADA496"),
                FontSize = 12,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 12)
            });

            CheckBox cfgBox = null;
            if (!string.IsNullOrEmpty(cfgPath)) {
                cfgBox = new CheckBox {
                    Content = "Also delete companion config file (" + Path.GetFileName(cfgPath) + ")",
                    IsChecked = false,
                    Foreground = Brush("#D8CFC0"),
                    FontSize = 12,
                    Margin = new Thickness(0, 0, 0, 14)
                };
                stack.Children.Add(cfgBox);
            }

            var btnRow = new StackPanel {
                Orientation = Orientation.Horizontal,
                HorizontalAlignment = HorizontalAlignment.Right
            };
            var cancelBtn = new Button {
                Content = "Cancel",
                IsCancel = true,
                Padding = new Thickness(14, 7, 14, 7),
                Margin = new Thickness(0, 0, 8, 0),
                Background = Brush("#221C17"),
                Foreground = Brush("#E6DFD2"),
                BorderBrush = Brush("#4A3E30"),
                Cursor = Cursors.Hand
            };
            cancelBtn.Click += delegate { dlg.Close(); };

            var okBtn = new Button {
                Content = "Delete Mod",
                Padding = new Thickness(14, 7, 14, 7),
                Background = Brush("#7A231D"),
                Foreground = Brush("#FFF5F2"),
                BorderBrush = Brush("#D45B4D"),
                FontWeight = FontWeights.Bold,
                Cursor = Cursors.Hand
            };
            okBtn.Click += delegate {
                confirmed = true;
                deleteCfg = cfgBox != null && cfgBox.IsChecked == true;
                dlg.Close();
            };

            btnRow.Children.Add(cancelBtn);
            btnRow.Children.Add(okBtn);
            stack.Children.Add(btnRow);
            dlg.Content = stack;
            dlg.ShowDialog();

            if (!confirmed) return;

            Run(delegate {
                var removed = library.Delete(item, deleteCfg);
                try { names.Set(item.Name, ""); } catch { }
                try { if (modIcons != null) modIcons.Set(item.Name, ""); } catch { }
                ForgeAudio.Play(ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, "MOD_DELETE", item.Name + " removed=" + string.Join(",", removed.ToArray()));
                Refresh();
                RefreshTools();
                Say("Deleted " + shown + " (" + string.Join(", ", removed.ToArray()) + ").");
            });
        }

        internal void DragMod(string file, Action<DataObject> send) {
            draggingFile = file;
            try { send(new DataObject(DragFormat, file)); }
            finally { draggingFile = null; }
        }

        internal DataObject DragData(string file) {
            draggingFile = file;
            return new DataObject(DragFormat, file);
        }

        bool IsRowDrag(DragEventArgs e) {
            return draggingFile != null && e.Data.GetDataPresent(DragFormat, false);
        }

        Border DropTarget(FrameworkElement content, string category, string anchor) {
            var target = new Border {
                Child = content, Background = Brushes.Transparent, BorderBrush = Brushes.Transparent,
                BorderThickness = new Thickness(0, 1, 0, 1), Tag = anchor ?? category
            };
            DragEventHandler hover = delegate(object sender, DragEventArgs e) {
                if (!IsRowDrag(e)) return;
                bool below = anchor != null && e.GetPosition(target).Y >= target.ActualHeight / 2;
                target.BorderThickness = new Thickness(0, below ? 0 : 2, 0, below ? 2 : 0);
                target.BorderBrush = Brush("#F2D25A");
                e.Effects = DragDropEffects.Move;
                e.Handled = true;
            };
            target.DragEnter += hover;
            target.DragOver += hover;
            target.DragLeave += delegate { target.BorderBrush = Brushes.Transparent; };
            target.Drop += delegate(object sender, DragEventArgs e) {
                if (!IsRowDrag(e)) return;
                target.BorderBrush = Brushes.Transparent;
                string file = draggingFile;
                bool below = e.GetPosition(target).Y >= target.ActualHeight / 2;
                e.Handled = true;
                e.Effects = DragDropEffects.None;
                Run(delegate {
                    Arrangement.Move(library, file, category, anchor, below);
                    Refresh();
                    Say(names.Shown(file) + " moved to " + category + ".");
                    e.Effects = DragDropEffects.Move;
                });
            };
            return target;
        }

        static string ClashTitle(Mod mod) {
            if (!string.IsNullOrEmpty(mod.SourceFile) && !string.IsNullOrEmpty(mod.ClashWith)
                && !mod.SourceFile.Equals(mod.ClashWith, StringComparison.OrdinalIgnoreCase))
                return mod.SourceFile + " and " + mod.ClashWith;
            return mod.Name + " is a link";
        }

        FrameworkElement Seal(string title, string why) {
            var row = new DockPanel { Background = Brush("#1C1814"), Margin = new Thickness(0, 0, 0, 6), LastChildFill = true };
            row.Children.Add(new Border { Width = 4, Background = Brush("#F2D25A") });
            var text = new StackPanel { Margin = new Thickness(12, 8, 12, 8) };
            text.Children.Add(new TextBlock { Text = title, Foreground = Brush("#ECE8DE") });
            text.Children.Add(new TextBlock { Text = why, Foreground = Brush("#F2D25A"), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            row.Children.Add(text);
            return row;
        }

        FrameworkElement ActionSeal(string title, string why, string actionLabel, string accentHex, string bgHex, string btnFgHex, string btnBgHex, Action onClick) {
            var row = new DockPanel { Background = Brush(bgHex), LastChildFill = true };
            row.Children.Add(new Border { Width = 4, Background = Brush(accentHex) });
            var actionBtn = new Button {
                Content = actionLabel,
                Padding = new Thickness(12, 5, 12, 5),
                FontSize = 12,
                FontWeight = FontWeights.SemiBold,
                Foreground = Brush(btnFgHex),
                Background = Brush(btnBgHex),
                BorderBrush = Brush(accentHex),
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(10, 8, 12, 8)
            };
            DockPanel.SetDock(actionBtn, Dock.Right);
            actionBtn.Click += delegate { if (onClick != null) onClick(); };
            row.Children.Add(actionBtn);
            var text = new StackPanel { Margin = new Thickness(12, 8, 4, 8), VerticalAlignment = VerticalAlignment.Center };
            text.Children.Add(new TextBlock { Text = title, Foreground = Brush(btnFgHex), FontWeight = FontWeights.Bold, FontSize = 12.5 });
            text.Children.Add(new TextBlock { Text = why, Foreground = Brush("#EFE6D5"), FontSize = 11.5, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0) });
            row.Children.Add(text);
            return new Border {
                Child = row,
                BorderBrush = Brush(accentHex),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(3),
                Margin = new Thickness(0, 0, 0, 6)
            };
        }

        void BeginRename(Mod item, Panel container, TextBlock title) {
            Panel host = (title != null ? title.Parent as Panel : null) ?? container;
            if (host == null || title == null) return;
            int index = host.Children.IndexOf(title);
            if (index < 0) return;
            var box = new TextBox {
                Text = names.HasCustom(item.Name) ? names.Shown(item.Name) : "",
                FontSize = 14,
                Padding = new Thickness(6, 3, 6, 3),
                MinWidth = 240,
                VerticalAlignment = VerticalAlignment.Center
            };
            host.Children.RemoveAt(index);
            host.Children.Insert(index, box);
            bool done = false;
            Action finish = delegate {
                if (done) return;
                done = true;
                names.Set(item.Name, box.Text);
                Refresh();
            };
            box.LostFocus += delegate { finish(); };
            box.KeyDown += delegate(object sender, KeyEventArgs e) {
                if (e.Key == Key.Enter) { e.Handled = true; finish(); }
                if (e.Key == Key.Escape) { e.Handled = true; done = true; Refresh(); }
            };
            box.Loaded += delegate { box.Focus(); box.SelectAll(); };
        }
    }
}
