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

        // Report #304: turning off a mod that others need asks first and names them (they go off with it, so nothing is left on
        // that silently does nothing). Selftest answers through the override.
        public static Func<string, bool> ConfirmDependentsOverride;
        bool ConfirmDependentsOff(IEnumerable<Mod> turningOff, string what) {
            if (library == null) return true;
            List<Mod> deps;
            try { deps = library.DependentsTurnedOffBy(turningOff); } catch { return true; }
            if (deps.Count == 0) return true;
            var going = turningOff.Where(m => m != null && m.IsModule).Select(m => m.ModuleKey).Concat(deps.Select(d => d.ModuleKey)).ToList();
            var all = library.Read();
            Func<string, string> shownKey = k => {
                var m = all.FirstOrDefault(x => x.IsModule && x.ModuleKey.Equals(k, StringComparison.OrdinalIgnoreCase));
                return m != null ? names.Shown(m.Name, m.DisplayName) : (Library.BuiltInModuleName(k) ?? k);
            };
            var why = deps.Select(d => names.Shown(d.Name, d.DisplayName) + " needs "
                + string.Join(" and ", (d.Requires ?? new string[0]).Where(r => going.Contains(r, StringComparer.OrdinalIgnoreCase)).Select(shownKey).ToArray())).ToArray();
            string list = string.Join(", ", deps.Select(d => names.Shown(d.Name, d.DisplayName)).ToArray());
            string text = string.Join("\n", why.Select(w => w + " to work.").ToArray()) + "\n\n"
                + "Turning off " + what + " also turns off " + list + ".\n\nTurn " + (deps.Count == 1 ? "it" : "them") + " off too?";
            ActivityLog.Record(library.Root, "DEPS_CONFIRM", what + " -> " + list);
            if (ConfirmDependentsOverride != null) return ConfirmDependentsOverride(text);
            if (ForgeAudio.HeadlessSilent) return true;
            return AskYesNo("Turn off " + what + "?", text, deps.Count == 1 ? "Turn both off" : "Turn them off");
        }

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
                Say("Turned off " + disabled + " mod" + (disabled == 1 ? "" : "s") + " made for an older game version.");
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
                Background = Brush(Theme.Panel),
                BorderBrush = Brush(Theme.Edge),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusCard),
                Padding = new Thickness(12, 10, 12, 10),
                Width = 376,
                MaxHeight = 380
            };
            var rootStack = new StackPanel();
            var head = new DockPanel { Margin = new Thickness(0, 0, 0, 8) };
            var clearBtn = new Button {
                Content = "Clear",
                Padding = new Thickness(9, 3, 9, 3),
                FontSize = Theme.FontSmall,
                Foreground = Brush(Theme.ErrorText),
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
                Foreground = Brush(Theme.Text),
                FontWeight = FontWeights.SemiBold,
                FontSize = Theme.FontControl,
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
                    Text = grp.Title,
                    Foreground = Brush(Theme.TextDim),
                    FontSize = Theme.FontSmall,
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
                            FontSize = Theme.FontMod,
                            HorizontalAlignment = HorizontalAlignment.Center,
                            VerticalAlignment = VerticalAlignment.Center
                        },
                        Width = 38, Height = 34,
                        Padding = new Thickness(0),
                        Margin = new Thickness(0, 0, 4, 4),
                        Background = Brush(isSel ? Theme.EdgeSoft : Theme.PanelRaised),
                        BorderBrush = Brush(isSel ? Theme.Accent : Theme.EdgeSoft)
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
                FontSize = Theme.FontNote,
                Margin = new Thickness(6, 0, 0, 0),
                BorderBrush = Brush(Theme.EdgeStrong),
                Foreground = Brush(Theme.Text)
            };
            DockPanel.SetDock(applyCustom, Dock.Right);
            var customBox = new TextBox {
                Text = currentIcon,
                MaxLength = 12,
                Padding = new Thickness(7, 4, 7, 4),
                FontFamily = new FontFamily("Segoe UI Emoji, Segoe UI"),
                FontSize = Theme.FontButton,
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
                Foreground = Brush(Theme.TextDim),
                FontSize = Theme.FontSmall,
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

        // Notices hidden with "Not now": back at the next start of Mod Forge or after the next game launch.
        readonly HashSet<string> hiddenNotices = new HashSet<string>(StringComparer.Ordinal);
        void ShowNotice(string title, string why, string actionLabel, Action onClick) {
            string key = title + "|" + why;
            if (hiddenNotices.Contains(key)) return;
            warningCount++;
            warnings.Children.Add(ActionSeal(title, why, actionLabel, onClick,
                delegate { Run(delegate { hiddenNotices.Add(key); Refresh(); Say("Hidden until the next launch."); }); }));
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
                    string curAccent = Theme.Accent;
                    var bar = Find<Border>("ImportNoticeProgress");
                    var scb = bar != null ? bar.Background as SolidColorBrush : null;
                    if (scb != null) curAccent = scb.Color.ToString();
                    StartImportNoticeCountdown(importNoticeRemainingSec, curAccent);
                };
            }
            body.Children.Clear();
            bool isWarn = accentHex == Theme.Warn;
            bool isOk = accentHex == Theme.Ok;
            banner.BorderBrush = Brush(isWarn ? Theme.Edge : isOk ? Theme.OkEdge : Theme.Edge);
            banner.Background = Brush(isWarn ? Theme.Panel : isOk ? Theme.OkBgBanner : Theme.Panel);
            body.Children.Add(new TextBlock {
                Text = title,
                Foreground = Brush(isWarn ? Theme.WarnText : isOk ? Theme.OkText : Theme.Text),
                FontWeight = FontWeights.SemiBold,
                FontSize = Theme.FontLabel,
                TextWrapping = TextWrapping.Wrap
            });
            foreach (string line in details) {
                body.Children.Add(new TextBlock {
                    Text = "• " + line,
                    Foreground = Brush(Theme.TextMuted),
                    FontSize = Theme.FontNote,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(4, 3, 0, 0)
                });
            }
            banner.Visibility = Visibility.Visible;
            StartImportNoticeCountdown(8.0, accentHex);
        }

        void Import(string[] paths) {
            if (library == null) { Say("Choose the game folder before importing mods."); return; }
            // Library.ImportDrop holds the routing (same rules as linux/shrine_lib.py import_paths): every file type is
            // accepted, unknown layouts are mirrored into the game folder, and only safety refusals end up in Errors.
            int outfitsBefore = RdbSkins.ReadAll(library.Root).Count();
            var drop = library.ImportDrop(paths, prefs.AutoFixLoader);
            if (RdbSkins.ReadAll(library.Root).Count() > outfitsBefore) expandedPacks.Add(Library.PackSlug(Library.OutfitPack));  // show the new one
            if (drop.AddedAsi.Count > 0) expandedPacks.Add(Arrangement.Ungrouped);
            int ok = drop.Ok;
            bool anyAutoFix = drop.AnyAutoFix;
            var errors = drop.Errors;
            var noticeLines = new List<string>(drop.Notes);
            var addedNames = drop.AddedAsi;
            string skillNote = drop.LastNote;
            if (addedNames.Count > 0) {
                noticeLines.Add("Added " + addedNames.Count + " ASI mod" + (addedNames.Count == 1 ? "" : "s")
                    + " (starts Off — click Off → On below to enable): " + string.Join(", ", addedNames.ToArray()));
            }
            foreach (string soft in drop.Soft) {
                noticeLines.Add("Note: " + soft);
            }
            foreach (string err in errors) {
                noticeLines.Add("Skipped: " + err);
            }
            Run(Refresh);

            string summary = ok + (ok == 1 ? " mod brought in, off until you turn it on." : " mods brought in, off until you turn them on.");
            if (skillNote != null && addedNames.Count == 0 && errors.Count == 0) summary = skillNote;
            Say(errors.Count == 0 ? summary : summary + " " + errors.Count + " skipped. " + errors[0]);
            if (errors.Count > 0) status.ToolTip = string.Join(Environment.NewLine, errors);

            if (noticeLines.Count > 0) {
                string heading;
                string accent;
                if (ok == 0 && errors.Count > 0) {
                    heading = "Could not import dropped item";
                    accent = Theme.Warn;
                    ForgeAudio.Play(ForgeSound.Warn);
                } else if (anyAutoFix && errors.Count == 0) {
                    heading = "Auto-fixed for coexistence & imported (starts Off)";
                    accent = Theme.Accent;
                    ForgeAudio.Play(ForgeSound.ForgeImport);
                } else if (errors.Count > 0) {
                    heading = "Imported with " + errors.Count + " skipped item" + (errors.Count == 1 ? "" : "s");
                    accent = Theme.Warn;
                    ForgeAudio.Play(ForgeSound.Warn);
                } else {
                    heading = "Imported cleanly (starts Off — toggle On when ready)";
                    accent = Theme.Ok;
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
            // explicit states (a Toggle on a list read before an earlier switch's Requires cascade could flip a mod back)
            foreach (var m in mods)
                if (m.Enabled == anyEnabled && library.SetEnabled(m, !anyEnabled)) changed++;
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
            foreach (var name in new[] { "Browse", "InstallMod", "Play", "Refresh", "NewCategory", "MoreNewCategory", "NewModPack", "OpenGameFolder" }) Find<Button>(name).IsEnabled = ready;
            rows.Children.Clear();
            warnings.Children.Clear();
            warningCount = 0;
            fixNote = null;
            int loaderNotices = 0;  // problems with the loader files, not with one mod
            var mods = ready ? library.Read() : new List<Mod>();
            currentMods = mods;
            string dupNote = null;
            if (ready && prefs.AutoFixLoader && !LiveBridge.IsGameRunning()) {
                // Two Ultimate ASI Loaders (e.g. dinput8.dll + winmm.dll) load every .asi twice: keep dinput8.dll, park the rest.
                try {
                    string kept;
                    var parked = ModCompat.FixDuplicateLoaders(library.Root, out kept);
                    if (parked.Count > 0)
                        dupNote = "Fixed: two ASI loaders. Kept " + kept + ", parked " + string.Join(", ", parked.ToArray())
                            + " as *.shrine-off (rename it back to undo).";
                } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
            currentCompat = ready ? ModCompat.InspectAll(library.Root, mods) : new CompatReport();
            currentSkinOverlaps = ready ? RdbSkins.DetectOverlaps(RdbSkins.ReadAll(library.Root)) : new Dictionary<string, List<SkinOverlapInfo>>(StringComparer.OrdinalIgnoreCase);
            if (ready) {
                if (prefs.AutoFixLoader) {
                    FixReport fix = ClashReport.Apply(library.Root);
                    if (fix != null) {
                        fixNote = fix.Text;
                        if (fix.Held) {
                            warningCount++;
                            loaderNotices++;
                            warnings.Children.Add(Seal("Loader settings left unchanged", fix.Text));
                        }
                    }
                }
                if (dupNote != null) fixNote = string.IsNullOrEmpty(fixNote) ? dupNote : dupNote + " " + fixNote;
                if (currentCompat.EnabledOutdated.Count > 0) {
                    string badNames = string.Join(", ", currentCompat.EnabledOutdated.Select(x => names.Shown(x.ModName)).ToArray());
                    bool one = currentCompat.EnabledOutdated.Count == 1;
                    string msg = badNames + (one ? " was" : " were") + " made for an older game version. Check for an update, or turn " + (one ? "it" : "them") + " off if something acts up.";
                    ShowNotice(
                        (one ? "A mod" : "Some mods") + " may not be compatible with your game version",
                        msg,
                        one ? "Turn it off" : "Turn them off",
                        delegate { Run(delegate { DisableOutdatedMods(); }); });
                }
                if (currentCompat.DuplicateLoaders.Count > 0) {
                    loaderNotices++;
                    string dupList = string.Join(", ", currentCompat.AllUalLoaders.ToArray());
                    string extraList = string.Join(", ", currentCompat.DuplicateLoaders.ToArray());
                    ShowNotice(
                        "Duplicate ASI loader detected (" + dupList + ")",
                        "Multiple Ultimate ASI Loaders can load every .asi twice and cause freezes or crashes. Click to safely park " + extraList + " and keep " + currentCompat.PrimaryLoader + ".",
                        "Remove extra loader",
                        delegate { Run(delegate { RemoveDuplicateLoaders(); }); });
                }
                foreach (Clash clash in ClashReport.Read(library.Root)) {
                    // Suppress duplicate passive two-loader banner when the 1-click Duplicate ASI Loader banner above is already shown
                    if (currentCompat.DuplicateLoaders.Count > 0
                        && clash.Why != null
                        && clash.Why.IndexOf("Two ASI loaders", StringComparison.OrdinalIgnoreCase) >= 0) {
                        continue;
                    }
                    warningCount++;
                    loaderNotices++;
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
            // Keep keybinds in sync before drawing, so conflicts are up to date.
            if (ready && keybindStore != null && settingsStore != null) {
                try { keybindStore.Reload(library, settingsStore); } catch { }
                UpdateKeybindTabBadge();
            }
            drawnState = ready ? WarningState() : null;
            problems = new Dictionary<string, List<Problem>>(StringComparer.OrdinalIgnoreCase);
            foreach (var mod in mods) {
                var found = ProblemsOf(mod);
                if (found.Count > 0) problems[mod.Name] = found;
            }
            string query = Find<TextBox>("SearchBox").Text;
            bool searching = !string.IsNullOrWhiteSpace(query);
            bool filtering = modsFilterMode != "all";
            Func<Mod, bool> passesFilter = m =>
                modsFilterMode == "on" ? (m.Enabled && !m.Conflict)
                : modsFilterMode == "off" ? (!m.Enabled && !m.Conflict)
                : modsFilterMode == "attention" ? problems.ContainsKey(m.Name)
                : true;
            int activeMods = mods.Count(m => m.Enabled && !m.Conflict);
            var play = Find<Button>("Play");
            play.IsEnabled = ready;
            play.ToolTip = warningCount > 0 ? "Launches with your mods. See Needs attention first: " + warningCount + (warningCount == 1 ? " notice there." : " notices there.") : "Launch with your mods";
            var toggleAllBtn = Find<Button>("ToggleAllModsBtn");
            var toggleable = mods.Where(m => !m.Conflict).ToList();
            bool anyOn = toggleable.Any(m => m.Enabled);
            toggleAllBtn.IsEnabled = ready && toggleable.Count > 0;
            toggleAllBtn.Content = anyOn ? "Disable all mods" : "Enable all mods";
            toggleAllBtn.ToolTip = anyOn
                ? "Turn off all " + activeMods + " enabled mods in one click"
                : "Turn on all " + toggleable.Count + " mods in one click";
            Find<TextBlock>("Count").Text = activeMods + " of " + mods.Count + " active";
            Find<Grid>("DropArea").Visibility = ready ? Visibility.Visible : Visibility.Collapsed;
            Find<Button>("ExpandAll").IsEnabled = false;
            if (!ready) {
                SyncModsNav(mods, 0);
                var start = new StackPanel { Margin = new Thickness(6, 40, 0, 0), HorizontalAlignment = HorizontalAlignment.Left };
                start.Children.Add(new TextBlock { Text = "Choose the game folder.", Foreground = Brush(Theme.Text), FontSize = Theme.FontCount, Margin = new Thickness(0, 0, 0, 14) });
                var pick = new Button { Content = "Choose folder", FontSize = Theme.FontFooter, Padding = new Thickness(18, 8, 18, 9), HorizontalAlignment = HorizontalAlignment.Left,
                    ToolTip = "Pick the folder that has Nioh3.exe" };
                pick.Click += delegate { ChooseGameFolder(); };
                start.Children.Add(pick);
                rows.Children.Add(start);
                return;
            }
            if (mods.Count == 0) rows.Children.Add(ListNote("Nothing here yet. Drop a mod below."));
            try { modIcons.AutoPick(mods); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            ShowMenuChip();
            List<Category> groups;
            try { groups = Arrangement.Read(library.Root, mods.OrderBy(mod => mod.Name, StringComparer.OrdinalIgnoreCase)); }
            catch (Exception error) {
                Say("Could not read library layout. " + error.Message);
                SyncModsNav(mods, loaderNotices);
                foreach (var mod in mods.Where(item => names.Matches(item.Name, query, item.DisplayName) && passesFilter(item))) rows.Children.Add(ModRow(mod, null, null, false));
                return;
            }
            RenderMods(mods, groups, query, searching, passesFilter);
            SyncModsNav(mods, loaderNotices);
            var inList = modsCategory == null ? mods : mods.Where(m => groups.First(g => g.Name.Equals(modsCategory, StringComparison.OrdinalIgnoreCase)).Mods.Contains(m.Name, StringComparer.OrdinalIgnoreCase)).ToList();
            int hits = inList.Count(mod => names.Matches(mod.Name, query, mod.DisplayName) && passesFilter(mod));
            Find<TextBlock>("Count").Text = searching || filtering
                ? hits + " of " + inList.Count + " mods"
                : inList.Count(m => m.Enabled && !m.Conflict) + " of " + inList.Count + " active";
            if ((searching || filtering) && hits == 0 && mods.Count > 0)
                rows.Children.Add(ListNote(searching ? "No mods match \"" + query.Trim() + "\". Press Esc to clear the search."
                    : modsFilterMode == "attention" ? (loaderNotices > 0 ? "No single mod needs attention. See the notice above." : "All good. Nothing needs your attention.")
                    : "No " + (modsFilterMode == "on" ? "active" : "disabled") + " mods found."));
            if (activeTab == "keybinds") RefreshKeybinds();
        }

        TextBlock ListNote(string text) {
            return new TextBlock { Text = text, Margin = new Thickness(6, 22, 0, 0), FontSize = Theme.FontInput, Foreground = Brush(Theme.TextCount), TextWrapping = TextWrapping.Wrap };
        }

        // The in-game menu is not a mod with a card: the More menu says which key opens it, when it is installed.
        void ShowMenuChip() {
            var chip = Find<Button>("MenuChip");
            Func<string, KeybindEntry> menuEntry = key => keybindStore == null || keybindStore.Entries == null ? null
                : keybindStore.Entries.FirstOrDefault(e => e != null && e.Id == "EngineFix:Menu." + key);
            chip.Visibility = menuEntry("Key") != null ? Visibility.Visible : Visibility.Collapsed;
            if (chip.Visibility != Visibility.Visible) return;
            string kbKey = "F10";
            string padKey = "Start \u00d73";
            var menuKb = menuEntry("Key");
            if (menuKb.IsActive && !string.IsNullOrWhiteSpace(menuKb.DisplayKey)) kbKey = menuKb.DisplayKey;
            var menuPad = menuEntry("HoldButton");
            if (menuPad != null && menuPad.IsActive && !string.IsNullOrWhiteSpace(menuPad.DisplayKey) && !menuPad.DisplayKey.Equals("Start", StringComparison.OrdinalIgnoreCase)) padKey = menuPad.DisplayKey;
            Find<TextBlock>("MenuChipKey").Text = kbKey + " or " + padKey;
            chip.ToolTip = "Press " + kbKey + " in the game (" + padKey + " on a controller) to change your mods while you play. Click for its settings; change the key in Hotkeys.";
        }

        void OpenMenuSettings() {
            ForgeAudio.Play(ForgeSound.Tab);
            if (settingsStore != null && settingsStore.Categories != null) {
                var menuCat = settingsStore.Categories.FirstOrDefault(c =>
                    (c.Name != null && c.Name.IndexOf("Menu", StringComparison.OrdinalIgnoreCase) >= 0)
                    || (c.Id != null && c.Id.IndexOf("menu", StringComparison.OrdinalIgnoreCase) >= 0))
                    ?? settingsStore.Categories.FirstOrDefault(c => c.Group != null && c.Group.IndexOf("Engine", StringComparison.OrdinalIgnoreCase) >= 0);
                if (menuCat != null) SelectCategory(menuCat.Id);
            }
            SwitchTab("settings");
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
                Background = Brush(Theme.Dialog),
                Foreground = Brush(Theme.Text)
            };
            var root = new DockPanel { Margin = new Thickness(18) };

            var header = new StackPanel { Margin = new Thickness(0, 0, 0, 12) };
            DockPanel.SetDock(header, Dock.Top);
            header.Children.Add(new TextBlock {
                Text = isEdit ? "Edit custom mod pack" : "Create custom mod pack",
                FontSize = Theme.FontInput,
                FontWeight = FontWeights.SemiBold,
                Foreground = Brush(Theme.Text)
            });
            header.Children.Add(new TextBlock {
                Text = "Group 2 or more installed mods into one collapsible pack card with a shared On/Off switch.",
                FontSize = Theme.FontNote,
                Foreground = Brush(Theme.TextDim),
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 4, 0, 10)
            });
            header.Children.Add(new TextBlock {
                Text = "Pack name",
                FontSize = Theme.FontNote,
                Foreground = Brush(Theme.TextMuted),
                Margin = new Thickness(0, 0, 0, 4)
            });
            var nameBox = new TextBox {
                Text = isEdit ? editPackName : "",
                MaxLength = 60,
                Padding = new Thickness(9, 6, 9, 6),
                FontSize = Theme.FontButton,
                Background = Brush(Theme.Panel),
                Foreground = Brush(Theme.Text),
                BorderBrush = Brush(Theme.EdgeSoft),
                CaretBrush = Brush(Theme.Accent)
            };
            header.Children.Add(nameBox);
            var errText = new TextBlock {
                Text = "",
                Foreground = Brush(Theme.WarnText),
                FontSize = Theme.FontNote,
                Margin = new Thickness(0, 6, 0, 0),
                Visibility = Visibility.Collapsed
            };
            header.Children.Add(errText);
            root.Children.Add(header);

            var footer = new DockPanel { Margin = new Thickness(0, 12, 0, 0) };
            DockPanel.SetDock(footer, Dock.Bottom);
            if (isEdit) {
                var ungroupBtn = new Button {
                    Content = "Ungroup pack",
                    Padding = new Thickness(12, 6, 12, 6),
                    FontSize = Theme.FontNote,
                    Background = Brush(Theme.ErrorBg),
                    BorderBrush = Brush(Theme.ErrorEdge),
                    Foreground = Brush(Theme.ErrorText),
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
            var cancelBtn = new Button { Content = "Cancel", Padding = new Thickness(14, 6, 14, 6), FontSize = Theme.FontControl, Margin = new Thickness(0, 0, 8, 0) };
            cancelBtn.Click += delegate { dlg.Close(); };
            var saveBtn = new Button {
                Content = isEdit ? "Save pack" : "Create pack",
                Padding = new Thickness(16, 6, 16, 6),
                FontSize = Theme.FontControl,
                FontWeight = FontWeights.SemiBold,
                Background = Brush(Theme.Text),
                BorderBrush = Brush(Theme.Text),
                Foreground = Brush(Theme.Ink)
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
                    Foreground = Brush(Theme.Text),
                    FontSize = Theme.FontControl,
                    Margin = new Thickness(4, 4, 4, 4)
                };
                checkMap.Add(Tuple.Create(cb, m));
                listStack.Children.Add(cb);
            }
            var scroll = new ScrollViewer {
                Content = listStack,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Background = Brush(Theme.PanelDeep)
            };
            var listBorder = new Border {
                Child = scroll,
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusButton)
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
                        var cats = Arrangement.Read(library.Root, library.Read());
                        var anchorObj = cats.FirstOrDefault(c => c.Mods.Contains(selected[0], StringComparer.OrdinalIgnoreCase));
                        string anchorCat = !isEdit ? Arrangement.DefaultPacks : anchorObj != null ? anchorObj.Name : Arrangement.Ungrouped;
                        foreach (string modName in isEdit ? selected.Skip(1) : selected) {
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
            if (stem.Equals("Nioh3SkillMod", StringComparison.OrdinalIgnoreCase))
                return settingsStore.Categories.FirstOrDefault(c => c.Id == "SkillMod:SkillMod.yaml");
            stem = IniStem(item);
            // Its own pages come before the manifest rows of other mods that share its
            // ini; last, the page of another mod that shows its rows (Streaming's are on Engine Fix's pages).
            Func<string, bool> isIts = ini => !string.IsNullOrEmpty(ini) && Path.GetFileNameWithoutExtension(ini).Equals(stem, StringComparison.OrdinalIgnoreCase);
            return settingsStore.Categories.FirstOrDefault(c => isIts(c.IniPath) && !c.Id.StartsWith("Manifest:", StringComparison.Ordinal))
                ?? settingsStore.Categories.FirstOrDefault(c => c.Id.Equals("Manifest:" + key, StringComparison.OrdinalIgnoreCase))
                ?? settingsStore.Categories.FirstOrDefault(c => isIts(c.IniPath))
                ?? settingsStore.Categories.FirstOrDefault(c => c.Items.Any(it => isIts(it.IniPath)));
        }

        // The name of a mod's settings file, without extension: its DLL's ("Performance/Streaming" -> Nioh3Streaming).
        static string IniStem(Mod item) {
            var m = ModCatalog.ShippedFind(item.ModuleKey);
            return m != null ? m.Stem : Path.GetFileNameWithoutExtension(item.Name.Replace('/', '\\'));
        }

        // The rows of `page` that are this mod's own: all of them, or the few it has on another mod's page.
        static List<SettingItem> OwnRows(SettingCategory page, Mod item) {
            string stem = IniStem(item);
            var own = page.Items.Where(it => !string.IsNullOrEmpty(it.IniPath) && Path.GetFileNameWithoutExtension(it.IniPath).Equals(stem, StringComparison.OrdinalIgnoreCase)).ToList();
            return own.Count > 0 ? own : page.Items;
        }

        internal string FindSettingCategoryForMod(Mod item) {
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
                string onPath = EngineLayout.At(library.Root, rel);
                string offPath = onPath + Library.Parked;
                string actual = File.Exists(onPath) ? onPath : (File.Exists(offPath) ? offPath : null);
                if (actual == null && item.IsModule && !string.IsNullOrEmpty(item.SourceFile)) {
                    string mp = EngineLayout.At(library.Root, item.SourceFile.Replace('/', '\\'));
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

        List<Mod> currentMods = new List<Mod>();  // the list the rows were built from (mod combos read the other mods' state)

        // Small hover text: what a category holds, or what one of our packs does.
        internal static string HelpFor(string name) {
            switch (name) {
                case "pack:engine-fix": return "Makes Nioh 3 run better: fewer stutters, freezes and crashes, faster loading, and up to 120 FPS.";
                case "pack:side-mods": return "Optional extras: boss rematch, training, damage and style meters, weather, camera and more. Turn on only what you want.";
                case Arrangement.DefaultSkins: return "Mods that change how outfits look. Drop in outfit mods as .zip, .rar, .7z or a folder. Addresses are converted for you automatically.";
                case Arrangement.DefaultPacks: return "Several mods grouped into one card, like our Nioh 3 fixes and extras. Click + Mod Pack to make your own.";
                case Arrangement.DefaultOverlays: return "Mods that change the picture. Supports ReShade, OptiScaler and RenoDX (.dll, .addon64).";
                case Arrangement.Ungrouped: return "Everything else. Supports .asi mods and plugins.";
                default: return "Your own category. Drag mods here to sort them.";
            }
        }

        void SetHelp(FrameworkElement on, string text) {
            on.ToolTip = text;
            ToolTipService.SetInitialShowDelay(on, 250);
            ToolTipService.SetShowDuration(on, 20000);
        }

        // An emoji drawn as a shape fitted to one box: as text, each emoji has its own size and offset.
        System.Windows.Shapes.Path GlyphShape(string glyph, double size) {
#pragma warning disable 618
            var shape = new FormattedText(glyph, System.Globalization.CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
                new Typeface("Segoe UI Emoji, Segoe UI Symbol, Segoe UI"), 40, Brush(Theme.White)).BuildGeometry(new Point());
#pragma warning restore 618
            return new System.Windows.Shapes.Path {
                Data = shape, Fill = Brush(Theme.IconEmoji), Stretch = Stretch.Uniform, Width = size, Height = size,
                HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center
            };
        }

        // Everything about one mod, shown under its line: icon, type, keys, file, options and what to look at.
        FrameworkElement ModDetails(Mod item) {
                ModCompatIssue compatIssue = currentCompat != null ? currentCompat.ForMod(item.Name) : null;
                bool compatOn = compatIssue != null && compatIssue.Kind != ModCompatKind.Ok && item.Enabled && !item.Conflict;
                Library.DisarmedAtStartInfo disarmed = item.Enabled && !item.Conflict && library != null ? library.ReadDisarmedAtStart(item) : null;
                string shown = names.Shown(item.Name, item.DisplayName);
                var text = new StackPanel { Margin = new Thickness(NameX, 0, 24, 14) };
                var titleBar = new WrapPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 0, 0, 4) };
                string pickedIcon = modIcons.Get(item.Name);
                var emblem = new Border { Width = 32, Height = 32, CornerRadius = new CornerRadius(Theme.RadiusTag), BorderThickness = new Thickness(1), Cursor = Cursors.Hand,
                    Child = pickedIcon.Length > 0 ? (UIElement)GlyphShape(pickedIcon, 18) : LineIcon("Box", 18, 18, Theme.TextMuted),
                    ToolTip = pickedIcon.Length > 0 ? "Click to change this icon" : "Click to choose an icon" };
                AttachRowHover(emblem, Theme.Toast, Theme.EdgeStrong, Theme.AccentIconBg, Theme.Accent);
                emblem.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; OpenIconPicker(item, emblem); };
                titleBar.Children.Add(emblem);
                string typeLabel = item.IsFeature ? "Built-in" : item.IsSkin ? "Skin" : item.IsOverlay ? "Overlay" : item.IsModule ? "Module" : item.Name.StartsWith("plugins/", StringComparison.OrdinalIgnoreCase) ? "Plugin" : "ASI";
                titleBar.Children.Add(Pill(typeLabel, Theme.TextMuted, Theme.PanelRaised,
                    item.IsFeature ? ("Built-in feature inside " + (item.ParentModuleKey ?? "EngineFix") + (item.FeatureLive ? " · supports live hot-reload" : "")) : ("Mod format: " + typeLabel)));
                var modKeys = KeybindsForMod(item);
                if (modKeys.Count > 0) {
                    string previewKeys = string.Join(", ", modKeys.Take(2).Select(k => k.DisplayKey).Distinct().ToArray());
                    if (modKeys.Count > 2) previewKeys += " +" + (modKeys.Count - 2);
                    var kbPill = Keycap(previewKeys, "Active shortcuts — click to edit in Hotkeys");
                    kbPill.Cursor = Cursors.Hand;
                    kbPill.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; ForgeAudio.Play(ForgeSound.Tab); SwitchTab("keybinds"); };
                    titleBar.Children.Add(kbPill);
                }
                SettingCategory settingCat = FindSettingCategoryObjForMod(item);
                if (settingCat != null) {
                    var own = OwnRows(settingCat, item);
                    var gearBtn = new Button { Content = "Settings (" + own.Count + ")", Padding = new Thickness(10, 3, 10, 4), Margin = new Thickness(8, 0, 0, 0), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center,
                        ToolTip = "Open " + own.Count + " settings for " + shown + " (" + (own.Count > 0 ? own[0].IniDisplay : settingCat.IniDisplay) + ")" };
                    gearBtn.Click += delegate { OpenModSettings(settingCat); };
                    titleBar.Children.Add(gearBtn);
                }
                if (compatIssue != null && !item.Enabled) titleBar.Children.Add(WarnPill(compatIssue.Badge, compatIssue.Detail));
                text.Children.Add(titleBar);

                // Clean metadata subtitle (real filename as its own TextBlock + file size + status)
                bool showRealName = names.HasCustom(item.Name)
                    || !string.Equals(shown, item.Name, StringComparison.OrdinalIgnoreCase);
                string sizeStr = ModFileSizeText(item);
                if (item.Conflict) {
                    if (showRealName) {
                        text.Children.Add(new TextBlock {
                            Text = item.Name,
                            Foreground = Brush(Theme.TextDim),
                            FontSize = Theme.FontSmall,
                            Margin = new Thickness(0, 2, 0, 0)
                        });
                    }
                    text.Children.Add(new TextBlock {
                        Text = ClashTitle(item),
                        Foreground = Brush(Theme.WarnText),
                        FontSize = Theme.FontNote,
                        Margin = new Thickness(0, 3, 0, 0)
                    });
                    text.Children.Add(FixLine("Both copies are in the folder. Keep the one you want and delete the other.", "Show the files", delegate {
                        Process.Start("explorer.exe", "/select,\"" + EngineLayout.At(library.Root, (item.SourceFile ?? item.Name).Replace('/', '\\')) + "\"");
                    }));
                } else {
                    if (!string.IsNullOrWhiteSpace(item.Description)) {
                        text.Children.Add(new TextBlock {
                            Text = item.Description,
                            Foreground = Brush(Theme.TextMuted),
                            FontSize = Theme.FontNote,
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
                            Foreground = Brush(Theme.TextDim),
                            FontSize = Theme.FontSmall
                        });
                    }
                    var tailParts = new List<string>();
                    if (!string.IsNullOrEmpty(sizeStr)) tailParts.Add(sizeStr);
                    if (item.IsSkin && !string.IsNullOrWhiteSpace(item.SkinMeta)) tailParts.Add(item.SkinMeta);
                    if (item.IsFeature && item.Enabled && item.FeatureLive) tailParts.Add("Live in-game");
                    if (tailParts.Count > 0) {
                        subRow.Children.Add(new TextBlock {
                            Text = (!string.IsNullOrEmpty(metaLeft) ? "  ·  " : "") + string.Join("  ·  ", tailParts.ToArray()),
                            Foreground = Brush(Theme.TextDim),
                            FontSize = Theme.FontSmall
                        });
                    }
                    if (subRow.Children.Count > 0) text.Children.Add(subRow);
                    // Mod combos (ModCombos / n3combo_calc.h): a small line per bonus with another mod. Lit when that mod is
                    // installed and on, dim with "(turn on X)" when it is off, no line when it is not installed.
                    foreach (var combo in ModCombos.LinesFor(item, currentMods)) {
                        bool lit = combo.State == ModCombos.State.Lit;
                        text.Children.Add(new TextBlock {
                            Text = "\u2726 " + combo.Shown,
                            Foreground = Brush(lit ? Theme.AccentLight : Theme.TextFaint),
                            FontSize = Theme.FontSmall,
                            TextWrapping = TextWrapping.Wrap,
                            Margin = new Thickness(0, 2, 0, 0),
                            Tag = lit ? "combo:lit" : "combo:dim",
                            ToolTip = lit ? "Both mods are on: this bonus is active."
                                          : "Optional bonus: turn on " + combo.OtherName + " to get it. Both mods also work alone."
                        });
                    }
                    if (item.IsSkin) {
                        var skinRec = RdbSkins.LoadSkin(library.Root, RdbSkins.TryParseSlug(item.Name));
                        // Outfit | Body sub-tabs: the outfit's own info/options, or per-region body part overrides
                        var outfitPane = new StackPanel();
                        if (skinRec != null) text.Children.Add(OutfitSubTabs(item, skinRec, outfitPane));
                        text.Children.Add(outfitPane);
                        string replaces = skinRec != null ? ArmorIndex.Summary(skinRec.AssetHashes) : "";
                        if (replaces.Length > 0) {
                            outfitPane.Children.Add(new TextBlock {
                                Text = replaces + " — equip one of these to see it.",
                                Foreground = Brush(Theme.TextBody), FontSize = Theme.FontSmall, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 0),
                                ToolTip = "Worked out from the outfit's model/texture files. (M) = male, (F) = female appearance."
                            });
                        }
                        // nioh3modmanifest.json features: one dropdown per feature, re-bakes the outfit when changed
                        if (skinRec != null && skinRec.Features.Count > 0) {
                            var optRow = new WrapPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 4, 0, 0) };
                            for (int fi = 0; fi < skinRec.Features.Count; fi++) {
                                var feat = skinRec.Features[fi];
                                int featIndex = fi;
                                optRow.Children.Add(new TextBlock {
                                    Text = (string.IsNullOrWhiteSpace(feat.Name) ? feat.Directory : feat.Name) + " ",
                                    Foreground = Brush(Theme.TextSoft), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center
                                });
                                var combo = new ComboBox { MinWidth = 140, FontSize = Theme.FontNote, Margin = new Thickness(0, 0, 14, 0),
                                    ToolTip = "Outfit option (folder " + feat.Directory + "/<option>). Changing it rebuilds the outfit." };
                                var values = new List<string>();
                                if (feat.Optional) values.Add("");
                                values.AddRange(feat.Options);
                                foreach (var v in values) combo.Items.Add(new ComboBoxItem { Content = v.Length == 0 ? "None" : v.Replace('_', ' '), Tag = v });
                                combo.SelectedIndex = Math.Max(0, values.IndexOf(feat.Choice ?? ""));
                                string slugForCombo = skinRec.Slug;
                                combo.SelectionChanged += delegate {
                                    var sel = combo.SelectedItem as ComboBoxItem;
                                    if (sel == null) return;
                                    string pick = (string)sel.Tag;
                                    Run(delegate {
                                        RdbSkins.SetFeatureChoice(library.Root, slugForCombo, featIndex, pick);
                                        ActivityLog.Record(library.Root, "SKIN_OPTION", slugForCombo + " " + feat.Directory + " -> " + (pick.Length == 0 ? "none" : pick));
                                        Refresh();
                                        Say(names.Shown(item.Name, item.DisplayName) + ": " + feat.Name + " = " + (pick.Length == 0 ? "None" : pick.Replace('_', ' '))
                                            + (item.Enabled ? " — outfit rebuilt." : " — used when you turn it On."));
                                    });
                                };
                                optRow.Children.Add(combo);
                            }
                            outfitPane.Children.Add(optRow);
                        }
                    }
                    if (disarmed != null)
                        text.Children.Add(FixLine("Starts off in-game (" + disarmed.IniName + ": enabled_at_start=0) until you press " + disarmed.HotkeyLabel + ".",
                            "Start it on", delegate { EnableAtStart(disarmed); }));
                    if (compatOn)
                        text.Children.Add(FixLine(compatIssue.ShortReason + ". Check its page for an update.", "Turn it off", delegate { TurnOffOutdated(item); }));
                }
                return text;
        }

        // A warning in a mod's details, with the button that fixes it.
        FrameworkElement FixLine(string text, string label, Action fix) {
            var line = new WrapPanel { Margin = new Thickness(0, 5, 0, 0) };
            line.Children.Add(new TextBlock { Text = text, Foreground = Brush(Theme.WarnText), FontSize = Theme.FontSmall, TextWrapping = TextWrapping.Wrap, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 10, 0) });
            var button = new Button { Content = label, Padding = new Thickness(10, 3, 10, 4), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center };
            button.Click += delegate(object sender, RoutedEventArgs e) { e.Handled = true; Run(fix); };
            line.Children.Add(button);
            return line;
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
                Background = Brush(Theme.Dialog),
                Foreground = Brush(Theme.Text)
            };

            var stack = new StackPanel { Margin = new Thickness(20) };
            stack.Children.Add(new TextBlock {
                Text = "Delete mod",
                Foreground = Brush(Theme.ErrorText),
                FontSize = Theme.FontNote,
                FontWeight = FontWeights.SemiBold,
                Margin = new Thickness(0, 0, 0, 6)
            });
            stack.Children.Add(new TextBlock {
                Text = "Permanently remove \"" + shown + "\" from your Nioh 3 folder?",
                Foreground = Brush(Theme.Text),
                FontSize = Theme.FontPack,
                FontWeight = FontWeights.SemiBold,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 6)
            });
            stack.Children.Add(new TextBlock {
                Text = "File: " + item.Name + (item.Enabled ? " (currently On)" : " (currently Off)")
                    + (item.IsModule ? " — removes the module subfolder." : " — cannot be undone without re-importing the mod."),
                Foreground = Brush(Theme.TextDim),
                FontSize = Theme.FontNote,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 12)
            });

            CheckBox cfgBox = null;
            if (!string.IsNullOrEmpty(cfgPath)) {
                cfgBox = new CheckBox {
                    Content = "Also delete companion config file (" + Path.GetFileName(cfgPath) + ")",
                    IsChecked = false,
                    Foreground = Brush(Theme.TextMuted),
                    FontSize = Theme.FontNote,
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
                Background = Brush(Theme.PanelRaised),
                Foreground = Brush(Theme.Text),
                BorderBrush = Brush(Theme.EdgeSoft),
                Cursor = Cursors.Hand
            };
            cancelBtn.Click += delegate { dlg.Close(); };

            var okBtn = new Button {
                Content = "Delete mod",
                Padding = new Thickness(14, 7, 14, 7),
                Background = Brush(Theme.ErrorBgDelete),
                Foreground = Brush(Theme.ErrorTextDelete),
                BorderBrush = Brush(Theme.ErrorEdgeDelete),
                FontWeight = FontWeights.SemiBold,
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
                try { if (modIcons != null) modIcons.Forget(item.Name); } catch { }
                ForgeAudio.Play(ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, "MOD_DELETE", item.Name + " removed=" + string.Join(",", removed.ToArray()));
                Refresh();
                RefreshTools();
                Say("Deleted " + shown + " (" + string.Join(", ", removed.ToArray()) + ").");
            });
        }

        // What the player is dragging: one mod (File), or a whole pack (File is null, From is the category it is in).
        internal sealed class DragUnit {
            public string File, PackId, From, Shown;
        }

        void MakeDraggable(DockPanel row, DragUnit unit) {
            row.Tag = unit;
            row.MouseLeftButtonDown += delegate(object sender, MouseButtonEventArgs e) {
                pressedRow = row;
                pressPoint = e.GetPosition(Window);
            };
        }

        void DragMod(DragUnit unit, Action<DataObject> send) {
            try { send(DragData(unit)); }
            finally { dragging = null; }
        }

        internal DataObject DragData(DragUnit unit) {
            dragging = unit;
            return new DataObject(DragFormat, unit.File ?? unit.PackId);
        }

        bool IsRowDrag(DragEventArgs e) {
            return dragging != null && e.Data.GetDataPresent(DragFormat, false);
        }

        // Rows inside an open pack only take mods of that pack; anything else goes above or below the pack.
        bool IsRowDrag(DragEventArgs e, string pack, bool isPackCard) {
            if (!IsRowDrag(e)) return false;
            return pack == null || isPackCard
                || (dragging.File != null && string.Equals(dragging.PackId, pack, StringComparison.OrdinalIgnoreCase));
        }

        Border DropTarget(FrameworkElement content, string category, string anchor, string pack, bool isPackCard) {
            var target = new Border {
                Child = content, Background = Brushes.Transparent, BorderBrush = Brushes.Transparent,
                BorderThickness = new Thickness(0, 1, 0, 1), Tag = isPackCard ? pack : anchor ?? category
            };
            DragEventHandler hover = delegate(object sender, DragEventArgs e) {
                if (!IsRowDrag(e, pack, isPackCard)) return;
                bool below = anchor != null && e.GetPosition(target).Y >= target.ActualHeight / 2;
                target.BorderThickness = new Thickness(0, below ? 0 : 2, 0, below ? 2 : 0);
                target.BorderBrush = Brush(Theme.Accent);
                e.Effects = DragDropEffects.Move;
                e.Handled = true;
            };
            target.DragEnter += hover;
            target.DragOver += hover;
            target.DragLeave += delegate { target.BorderBrush = Brushes.Transparent; };
            target.Drop += delegate(object sender, DragEventArgs e) {
                if (!IsRowDrag(e, pack, isPackCard)) return;
                target.BorderBrush = Brushes.Transparent;
                var unit = dragging;
                bool below = e.GetPosition(target).Y >= target.ActualHeight / 2;
                e.Handled = true;
                e.Effects = DragDropEffects.None;
                Run(delegate {
                    if (!(unit.File != null ? Arrangement.Move(library, unit.File, category, anchor, below)
                        : Arrangement.MovePack(library, unit.PackId, unit.From, category, anchor, below))) return;  // dropped on itself
                    Refresh();
                    Say(unit.Shown + " moved to " + category + ".");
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
            var row = new DockPanel { LastChildFill = true };
            row.Children.Add(WarnIcon());
            row.Children.Add(NoticeText(title, why));
            return NoticeCard(row);
        }

        FrameworkElement ActionSeal(string title, string why, string actionLabel, Action onClick, Action onDismiss) {
            var row = new DockPanel { LastChildFill = true };
            var laterBtn = new Button {
                Content = "Not now",
                Padding = new Thickness(12, 5, 12, 5),
                FontSize = Theme.FontNote,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(8, 0, 0, 0),
                ToolTip = "Hide this until you launch the game or open Mod Forge again"
            };
            DockPanel.SetDock(laterBtn, Dock.Right);
            laterBtn.Click += delegate { onDismiss(); };
            row.Children.Add(laterBtn);
            var actionBtn = new Button {
                Content = actionLabel,
                Padding = new Thickness(12, 5, 12, 5),
                FontSize = Theme.FontNote,
                Background = Brushes.Transparent,  // a plain, quiet outline
                BorderBrush = Brush(Theme.AccentLine),
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(12, 0, 0, 0)
            };
            DockPanel.SetDock(actionBtn, Dock.Right);
            actionBtn.Click += delegate { if (onClick != null) onClick(); };
            row.Children.Add(actionBtn);
            row.Children.Add(WarnIcon());
            row.Children.Add(NoticeText(title, why));
            return NoticeCard(row);
        }

        void BeginRename(Mod item, Panel container, TextBlock title) {
            Panel host = (title != null ? title.Parent as Panel : null) ?? container;
            if (host == null || title == null) return;
            int index = host.Children.IndexOf(title);
            if (index < 0) return;
            var box = new TextBox {
                Text = names.HasCustom(item.Name) ? names.Shown(item.Name) : "",
                FontSize = Theme.FontBase,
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
