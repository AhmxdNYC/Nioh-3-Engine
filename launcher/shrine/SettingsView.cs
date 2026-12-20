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
        string expandedSettingsMod;
        readonly Dictionary<string, string> selectedSectionByCat = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, int> selectedChartByCat = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        int chartZoomPct = 0; // 0 = Fit, 100 / 125 / 150

        public void SetShowExperimental(bool show) {
            showExperimental = show;
            var btn = Find<Button>("ShowExperimental");
            btn.Content = show ? "Advanced: On" : "Advanced: Off";
            btn.BorderBrush = Brush(show ? "#3E3A34" : "#302D28");
            btn.Foreground = Brush(show ? "#EFE9DE" : "#AAA398");
            Run(RefreshSettings);
        }

        public void SelectCategory(string categoryId) {
            selectedCategoryId = categoryId;
            if (settingsStore != null) {
                var hit = settingsStore.Categories.FirstOrDefault(c => c.Id == categoryId);
                if (hit != null && !string.Equals(hit.Group, "Installed Mods", StringComparison.OrdinalIgnoreCase))
                    expandedSettingsMod = hit.Group;
            }
            Run(RefreshSettings);
        }


        void ResetCurrentSection() {
            if (settingsStore == null) return;
            var cat = settingsStore.Categories.FirstOrDefault(c => c.Id == selectedCategoryId);
            if (cat == null) return;
            var outcome = settingsStore.ResetCategory(cat);
            ForgeAudio.Play(ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "SETTING_RESET", cat.Name);
            RefreshSettings();
            UpdateLiveBadge();
            Say(outcome.Message);
        }

        public void RefreshSettings() {
            var catList = Find<StackPanel>("CategoryList");
            var sRows = Find<StackPanel>("SettingsRows");
            var title = Find<TextBlock>("SettingsCategoryTitle");
            var iniLabel = Find<TextBlock>("SettingsIniPath");
            var countLabel = Find<TextBlock>("SettingsCount");
            var resetBtn = Find<Button>("ResetSection");
            catList.Children.Clear();
            sRows.Children.Clear();

            if (library == null || settingsStore == null) {
                title.Text = "Settings";
                iniLabel.Text = "";
                countLabel.Text = "0 settings";
                resetBtn.IsEnabled = false;
                sRows.Children.Add(new TextBlock {
                    Text = "Choose the game folder to view and edit mod settings.",
                    Foreground = Brush("#8A847A"), Margin = new Thickness(4, 8, 4, 8)
                });
                return;
            }

            string query = Find<TextBox>("SettingsSearchBox").Text;
            bool searching = !string.IsNullOrWhiteSpace(query);

            // Build visible category list
            var visibleCats = new List<SettingCategory>();
            foreach (var cat in settingsStore.Categories) {
                int visCount = cat.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query)));
                bool chartMatch = cat.ChartFiles != null && cat.ChartFiles.Count > 0
                    && (!searching || cat.ChartFiles.Any(cf => cf.Item1.IndexOf(query.Trim(), StringComparison.OrdinalIgnoreCase) >= 0)
                        || (cat.Group ?? "").IndexOf(query.Trim(), StringComparison.OrdinalIgnoreCase) >= 0);
                if (visCount > 0 || chartMatch) visibleCats.Add(cat);
            }
            if (visibleCats.Count > 0 && !visibleCats.Any(c => c.Id == selectedCategoryId))
                selectedCategoryId = visibleCats[0].Id;

            var activeCat = visibleCats.FirstOrDefault(c => c.Id == selectedCategoryId);
            if (expandedSettingsMod == null && activeCat != null
                && !string.Equals(activeCat.Group, "Installed Mods", StringComparison.OrdinalIgnoreCase)) {
                expandedSettingsMod = activeCat.Group;
            }

            // Organize sidebar mod-first: multi-section mods expand on click, single-section mods open directly
            var modBuckets = new List<Tuple<string, List<SettingCategory>>>();
            var bucketMap = new Dictionary<string, List<SettingCategory>>(StringComparer.OrdinalIgnoreCase);
            foreach (var cat in visibleCats) {
                bool isStandalone = string.Equals(cat.Group, "Installed Mods", StringComparison.OrdinalIgnoreCase);
                string modTitle = isStandalone ? cat.Name : cat.Group;
                List<SettingCategory> list;
                if (!bucketMap.TryGetValue(modTitle, out list)) {
                    list = new List<SettingCategory>();
                    bucketMap[modTitle] = list;
                    modBuckets.Add(Tuple.Create(modTitle, list));
                }
                list.Add(cat);
            }

            catList.Children.Add(new TextBlock {
                Text = "Mods",
                Foreground = Brush("#8A847A"),
                FontSize = 11.5,
                FontWeight = FontWeights.SemiBold,
                Margin = new Thickness(8, 4, 8, 8)
            });

            foreach (var bucket in modBuckets) {
                string modTitle = bucket.Item1;
                var secs = bucket.Item2;
                int modItemCount = secs.Sum(c => c.ChartFiles != null && c.ChartFiles.Count > 0
                    ? c.ChartFiles.Count
                    : c.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query))));
                bool isMulti = secs.Count > 1;
                bool modContainsActive = !searching && secs.Any(c => c.Id == selectedCategoryId);
                bool isExpanded = isMulti && (searching || string.Equals(expandedSettingsMod, modTitle, StringComparison.OrdinalIgnoreCase));

                var modRow = new DockPanel { Cursor = Cursors.Hand };
                var modCard = new Border {
                    Child = modRow,
                    CornerRadius = new CornerRadius(6),
                    BorderThickness = new Thickness(1),
                    Margin = new Thickness(0, 0, 0, 3)
                };
                bool litMod = modContainsActive && !isMulti;
                AttachRowHover(modCard,
                    litMod ? "#262421" : "#00000000",
                    litMod ? "#38342E" : "#00000000",
                    "#22201D",
                    "#302D28");
                modRow.Children.Add(new Border {
                    Width = 2,
                    Background = Brush(litMod ? "#D4A553" : "#00000000"),
                    CornerRadius = new CornerRadius(1),
                    Margin = new Thickness(0, 5, 0, 5)
                });
                var cnt = new TextBlock {
                    Text = modItemCount.ToString(CultureInfo.InvariantCulture),
                    Foreground = Brush("#8A847A"),
                    FontFamily = new FontFamily("Consolas"),
                    FontSize = 11.5,
                    Margin = new Thickness(6, 7, 8, 7),
                    VerticalAlignment = VerticalAlignment.Center
                };
                DockPanel.SetDock(cnt, Dock.Right);
                modRow.Children.Add(cnt);

                var labelWrap = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(8, 7, 4, 7), VerticalAlignment = VerticalAlignment.Center };
                if (isMulti) {
                    labelWrap.Children.Add(new TextBlock {
                        Text = isExpanded ? "▾" : "▸",
                        Foreground = Brush("#8A847A"),
                        FontSize = 11,
                        Width = 14,
                        VerticalAlignment = VerticalAlignment.Center
                    });
                }
                labelWrap.Children.Add(new TextBlock {
                    Text = modTitle,
                    Foreground = Brush(modContainsActive || isExpanded ? "#EFE9DE" : "#AAA398"),
                    FontSize = 13,
                    FontWeight = (modContainsActive || isExpanded) ? FontWeights.SemiBold : FontWeights.Normal,
                    TextTrimming = TextTrimming.CharacterEllipsis,
                    VerticalAlignment = VerticalAlignment.Center
                });
                modRow.Children.Add(labelWrap);

                string capturedModTitle = modTitle;
                string firstSecId = secs[0].Id;
                modCard.MouseLeftButtonUp += delegate {
                    ForgeAudio.Play(ForgeSound.Tab);
                    if (searching) Find<TextBox>("SettingsSearchBox").Text = "";
                    if (isMulti) {
                        if (string.Equals(expandedSettingsMod, capturedModTitle, StringComparison.OrdinalIgnoreCase)) {
                            expandedSettingsMod = "";
                            Run(RefreshSettings);
                        } else {
                            expandedSettingsMod = capturedModTitle;
                            if (!secs.Any(c => c.Id == selectedCategoryId))
                                selectedCategoryId = firstSecId;
                            Run(RefreshSettings);
                        }
                    } else {
                        expandedSettingsMod = "";
                        SelectCategory(firstSecId);
                    }
                };
                catList.Children.Add(modCard);

                if (isExpanded) {
                    foreach (var cat in secs) {
                        int catCount = cat.ChartFiles != null && cat.ChartFiles.Count > 0
                            ? cat.ChartFiles.Count
                            : cat.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query)));
                        bool active = !searching && cat.Id == selectedCategoryId;
                        var subRow = new DockPanel { Cursor = Cursors.Hand };
                        var subCard = new Border {
                            Child = subRow,
                            CornerRadius = new CornerRadius(6),
                            BorderThickness = new Thickness(1),
                            Margin = new Thickness(12, 0, 0, 2)
                        };
                        AttachRowHover(subCard,
                            active ? "#262421" : "#00000000",
                            active ? "#38342E" : "#00000000",
                            active ? "#2B2825" : "#22201D",
                            active ? "#3E3A34" : "#2A2723");
                        subRow.Children.Add(new Border {
                            Width = 2,
                            Background = Brush(active ? "#D4A553" : "#00000000"),
                            CornerRadius = new CornerRadius(1),
                            Margin = new Thickness(0, 5, 0, 5)
                        });
                        var subCnt = new TextBlock {
                            Text = catCount.ToString(CultureInfo.InvariantCulture),
                            Foreground = Brush(active ? "#AAA398" : "#746E65"),
                            FontFamily = new FontFamily("Consolas"),
                            FontSize = 11,
                            Margin = new Thickness(6, 5, 8, 5),
                            VerticalAlignment = VerticalAlignment.Center
                        };
                        DockPanel.SetDock(subCnt, Dock.Right);
                        subRow.Children.Add(subCnt);
                        subRow.Children.Add(new TextBlock {
                            Text = cat.Name,
                            Foreground = Brush(active ? "#EFE9DE" : "#AAA398"),
                            FontSize = 12.5,
                            FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal,
                            Margin = new Thickness(8, 5, 4, 5),
                            TextTrimming = TextTrimming.CharacterEllipsis,
                            VerticalAlignment = VerticalAlignment.Center
                        });
                        string capturedId = cat.Id;
                        subCard.MouseLeftButtonUp += delegate {
                            ForgeAudio.Play(ForgeSound.Tab);
                            if (searching) Find<TextBox>("SettingsSearchBox").Text = "";
                            SelectCategory(capturedId);
                        };
                        catList.Children.Add(subCard);
                    }
                }
            }

            int totalVisible = settingsStore.Categories.Sum(c => c.Items.Count(it => showExperimental || !it.Experimental));
            if (searching) {
                var hits = new List<Tuple<SettingCategory, SettingItem>>();
                foreach (var cat in settingsStore.Categories) {
                    foreach (var it in cat.Items) {
                        if (!showExperimental && it.Experimental) continue;
                        if (it.Matches(query)) hits.Add(Tuple.Create(cat, it));
                    }
                }
                title.Text = "Search results for \"" + query.Trim() + "\"";
                iniLabel.Text = hits.Count + (hits.Count == 1 ? " match" : " matches");
                countLabel.Text = hits.Count + " of " + totalVisible + " settings";
                resetBtn.IsEnabled = false;
                if (hits.Count == 0) {
                    sRows.Children.Add(new TextBlock {
                        Text = "No settings match \"" + query.Trim() + "\". Try toggling Advanced: On or press Esc to clear.",
                        Foreground = Brush("#8A847A"), Margin = new Thickness(4, 8, 4, 8), TextWrapping = TextWrapping.Wrap
                    });
                    return;
                }
                string lastCat = null;
                foreach (var pair in hits) {
                    if (pair.Item1.Id != lastCat) {
                        lastCat = pair.Item1.Id;
                        sRows.Children.Add(new TextBlock {
                            Text = pair.Item1.Group + " › " + pair.Item1.Name + "  (" + pair.Item1.IniDisplay + ")",
                            Foreground = Brush("#AAA398"), FontSize = 12, FontWeight = FontWeights.SemiBold,
                            Margin = new Thickness(2, sRows.Children.Count == 0 ? 2 : 12, 2, 6)
                        });
                    }
                    sRows.Children.Add(SettingRow(pair.Item2));
                }
                return;
            }

            var current = visibleCats.FirstOrDefault(c => c.Id == selectedCategoryId);
            if (current == null) {
                title.Text = "Settings";
                iniLabel.Text = "";
                countLabel.Text = "0 settings";
                resetBtn.IsEnabled = false;
                return;
            }
            var items = current.Items.Where(it => showExperimental || !it.Experimental).ToList();
            bool standaloneMod = string.Equals(current.Group, "Installed Mods", StringComparison.OrdinalIgnoreCase);
            title.Text = standaloneMod ? current.Name : (current.Group + "  ›  " + current.Name);
            iniLabel.Text = current.IniDisplay;
            // report #304 UX: settings of a mod that is off (or needs a mod that is off) do nothing in game: say so, dim the rows
            string offNote = ModuleOffNote(current);
            if (offNote != null)
                sRows.Children.Add(new TextBlock {
                    Text = offNote, TextWrapping = TextWrapping.Wrap, Foreground = Brush("#E5B567"),
                    Margin = new Thickness(4, 2, 4, 10), Tag = "mod-off-note"
                });
            Action dimRows = () => {
                if (offNote == null) return;
                foreach (UIElement el in sRows.Children)
                    if (!(el is TextBlock && "mod-off-note".Equals(((TextBlock)el).Tag))) el.Opacity = 0.55;
            };

            if (current.ChartFiles != null && current.ChartFiles.Count > 0) {
                countLabel.Text = current.ChartFiles.Count + (current.ChartFiles.Count == 1 ? " chart" : " charts");
                resetBtn.IsEnabled = false;
                RenderChartsViewer(sRows, current);
                return;
            }

            // Large multi-section categories (e.g. SkillConfig with 17 weapons) get a crisp section pill bar
            var sections = new List<string>();
            var seenSec = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var it in items) {
                string sec = string.IsNullOrWhiteSpace(it.Section) ? "General" : it.Section;
                if (seenSec.Add(sec)) sections.Add(sec);
            }
            if (sections.Count >= 2 && items.Count > 24) {
                string activeSec;
                if (!selectedSectionByCat.TryGetValue(current.Id, out activeSec)
                    || (!activeSec.Equals("__ALL__", StringComparison.Ordinal) && !sections.Any(s => s.Equals(activeSec, StringComparison.OrdinalIgnoreCase)))) {
                    activeSec = sections[0];
                    selectedSectionByCat[current.Id] = activeSec;
                }
                var pillBar = new WrapPanel { Margin = new Thickness(0, 0, 0, 10) };
                Action<string, string> addSecBtn = (secKey, secLabel) => {
                    bool active = string.Equals(activeSec, secKey, StringComparison.OrdinalIgnoreCase);
                    var b = new Button {
                        Content = secLabel,
                        Padding = new Thickness(10, 4, 10, 4),
                        Margin = new Thickness(0, 0, 6, 6),
                        FontSize = 12,
                        FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal,
                        Background = Brush(active ? "#2B261E" : "#1C1A18"),
                        Foreground = Brush(active ? "#EFE9DE" : "#A8A198"),
                        BorderBrush = Brush(active ? "#D4A553" : "#2E2B27"),
                        Cursor = Cursors.Hand
                    };
                    string capCatId = current.Id;
                    string capSecKey = secKey;
                    b.Click += delegate {
                        ForgeAudio.Play(ForgeSound.Tab);
                        selectedSectionByCat[capCatId] = capSecKey;
                        Run(RefreshSettings);
                    };
                    pillBar.Children.Add(b);
                };
                foreach (string s in sections) addSecBtn(s, s);
                addSecBtn("__ALL__", "All (" + items.Count + ")");
                sRows.Children.Add(pillBar);

                var shown = activeSec == "__ALL__"
                    ? items
                    : items.Where(it => string.Equals(string.IsNullOrWhiteSpace(it.Section) ? "General" : it.Section, activeSec, StringComparison.OrdinalIgnoreCase)).ToList();
                countLabel.Text = shown.Count + " shown · " + items.Count + " in file · " + totalVisible + " total";
                resetBtn.IsEnabled = shown.Any(it => it.Kind != SettingKind.Manual);
                string lastSec = null;
                foreach (var it in shown) {
                    if (activeSec == "__ALL__" && !string.Equals(lastSec, it.Section, StringComparison.OrdinalIgnoreCase)) {
                        lastSec = it.Section;
                        sRows.Children.Add(new TextBlock {
                            Text = it.Section,
                            Foreground = Brush("#D4A553"),
                            FontSize = 12.5,
                            FontWeight = FontWeights.SemiBold,
                            Margin = new Thickness(2, sRows.Children.Count <= 1 ? 2 : 12, 2, 6)
                        });
                    }
                    sRows.Children.Add(SettingRow(it));
                }
                dimRows();
                return;
            }

            countLabel.Text = items.Count + " shown · " + totalVisible + " total";
            resetBtn.IsEnabled = items.Any(it => it.Kind != SettingKind.Manual);
            foreach (var it in items) sRows.Children.Add(SettingRow(it));
            dimRows();
        }

        // The module a settings category belongs to, when Mod Forge can tell (manifest rows, Training's own pages, CamKi).
        static string CategoryModuleKey(SettingCategory cat) {
            if (cat == null || string.IsNullOrEmpty(cat.Id)) return null;
            if (cat.Id.StartsWith("Manifest:", StringComparison.Ordinal)) return cat.Id.Substring(9).Split(':')[0];
            if (cat.Id.StartsWith("Training:", StringComparison.Ordinal)) return "Training";
            if (cat.Id.StartsWith("CamKi:", StringComparison.Ordinal)) return "CamKi";
            return null;
        }

        // Report #304 UX: null when the category's module is on and has what it Requires=; otherwise one line saying why its
        // settings do nothing in game. Same ini keys either way (Mod Forge and the in-game menu read and write the same file).
        public static string ModuleOffNote(SettingCategory cat, List<Mod> mods) {
            string key = CategoryModuleKey(cat);
            if (key == null || mods == null) return null;
            var m = mods.FirstOrDefault(x => x.IsModule && x.ModuleKey.Equals(key, StringComparison.OrdinalIgnoreCase));
            if (m == null) return null;
            string shown = ModDeps.Shown(m, key);
            if (!m.Enabled)
                return shown + " is off, so these settings do nothing in game. They are saved and apply once you turn " + shown
                    + " on (Mods tab) and restart the game.";
            var u = ModDeps.UnmetIn(mods).FirstOrDefault(x => x.Mod == m);
            if (u != null) {
                string need = ModDeps.Shown(u.Need, u.NeedKey);
                return shown + " needs " + need + ", which is " + (u.Need == null ? "not installed" : "off")
                    + ", so these settings do nothing in game. Turn " + need + " on (Mods tab) and restart the game.";
            }
            return null;
        }
        string ModuleOffNote(SettingCategory cat) {
            if (library == null) return null;
            try { return ModuleOffNote(cat, library.Read()); } catch { return null; }
        }

        void RenderChartsViewer(StackPanel host, SettingCategory cat) {
            int idx;
            if (!selectedChartByCat.TryGetValue(cat.Id, out idx) || idx < 0 || idx >= cat.ChartFiles.Count)
                idx = 0;
            selectedChartByCat[cat.Id] = idx;

            var toolbar = new DockPanel { Margin = new Thickness(0, 0, 0, 10), LastChildFill = true };
            var rightTools = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            DockPanel.SetDock(rightTools, Dock.Right);

            foreach (int z in new[] { 0, 100, 125, 150 }) {
                bool on = chartZoomPct == z;
                var zb = new Button {
                    Content = z == 0 ? "Fit" : (z + "%"),
                    Padding = new Thickness(8, 4, 8, 4),
                    Margin = new Thickness(4, 0, 0, 0),
                    FontSize = 11.5,
                    Background = Brush(on ? "#2B261E" : "#1C1A18"),
                    Foreground = Brush(on ? "#EFE9DE" : "#A8A198"),
                    BorderBrush = Brush(on ? "#D4A553" : "#2E2B27"),
                    Cursor = Cursors.Hand
                };
                int capZ = z;
                zb.Click += delegate {
                    ForgeAudio.Play(ForgeSound.Tab);
                    chartZoomPct = capZ;
                    Run(RefreshSettings);
                };
                rightTools.Children.Add(zb);
            }

            string curPath = cat.ChartFiles[idx].Item2;
            var openBtn = new Button {
                Content = "Open File",
                Padding = new Thickness(9, 4, 9, 4),
                Margin = new Thickness(8, 0, 0, 0),
                FontSize = 11.5,
                Background = Brush("#1C1A18"),
                Foreground = Brush("#EFE9DE"),
                BorderBrush = Brush("#34302B"),
                Cursor = Cursors.Hand
            };
            openBtn.Click += delegate {
                try { Process.Start(new ProcessStartInfo(curPath) { UseShellExecute = true }); } catch { }
            };
            rightTools.Children.Add(openBtn);
            toolbar.Children.Add(rightTools);

            var chartPills = new WrapPanel { VerticalAlignment = VerticalAlignment.Center };
            for (int i = 0; i < cat.ChartFiles.Count; i++) {
                bool active = i == idx;
                var pb = new Button {
                    Content = cat.ChartFiles[i].Item1,
                    Padding = new Thickness(11, 5, 11, 5),
                    Margin = new Thickness(0, 0, 6, 4),
                    FontSize = 12.5,
                    FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal,
                    Background = Brush(active ? "#2B261E" : "#1C1A18"),
                    Foreground = Brush(active ? "#EFE9DE" : "#A8A198"),
                    BorderBrush = Brush(active ? "#D4A553" : "#2E2B27"),
                    Cursor = Cursors.Hand
                };
                int capI = i;
                string capCatId = cat.Id;
                pb.Click += delegate {
                    ForgeAudio.Play(ForgeSound.Tab);
                    selectedChartByCat[capCatId] = capI;
                    Run(RefreshSettings);
                };
                chartPills.Children.Add(pb);
            }
            toolbar.Children.Add(chartPills);
            host.Children.Add(toolbar);

            var frame = new Border {
                Background = Brush("#181614"),
                BorderBrush = Brush("#34302B"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(8),
                Margin = new Thickness(0, 0, 0, 8)
            };
            try {
                var bmp = new BitmapImage();
                bmp.BeginInit();
                bmp.CacheOption = BitmapCacheOption.OnLoad;
                bmp.UriSource = new Uri(curPath, UriKind.Absolute);
                bmp.EndInit();
                bmp.Freeze();

                var img = new Image {
                    Source = bmp,
                    Stretch = chartZoomPct == 0 ? Stretch.Uniform : Stretch.Fill,
                    HorizontalAlignment = HorizontalAlignment.Center
                };
                RenderOptions.SetBitmapScalingMode(img, BitmapScalingMode.HighQuality);
                if (chartZoomPct == 0) {
                    img.MaxWidth = 860;
                } else {
                    img.Width = bmp.PixelWidth * (chartZoomPct / 100.0);
                    img.Height = bmp.PixelHeight * (chartZoomPct / 100.0);
                }
                if (chartZoomPct == 0) {
                    frame.Child = img;
                } else {
                    frame.Child = new ScrollViewer {
                        HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
                        VerticalScrollBarVisibility = ScrollBarVisibility.Disabled,
                        Content = img
                    };
                }
            } catch (Exception ex) {
                frame.Child = new TextBlock {
                    Text = "Could not load chart image (" + Path.GetFileName(curPath) + "): " + ex.Message,
                    Foreground = Brush("#D9827C"),
                    Margin = new Thickness(8)
                };
            }
            host.Children.Add(frame);
        }


        FrameworkElement SettingRow(SettingItem item) {
            var row = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = row,
                CornerRadius = new CornerRadius(8),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(0, 0, 0, 6)
            };
            AttachRowHover(card, "#1C1A18", "#2A2723", "#22201D", "#3A3630");

            FrameworkElement control = BuildSettingControl(item);
            DockPanel.SetDock(control, Dock.Right);
            row.Children.Add(control);

            var text = new StackPanel { Margin = new Thickness(14, 10, 10, 10) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock {
                Text = item.Label,
                Foreground = Brush("#EFE9DE"),
                FontWeight = FontWeights.SemiBold,
                FontSize = 13.5,
                VerticalAlignment = VerticalAlignment.Center
            });
            bool gameRunning = LiveBridge.IsGameRunning();
            if (item.Apply == ApplyMode.Live) {
                var liveP = Pill("LIVE", "#7AD4A6", "#18241E", item.ApplyNote + " while Nioh 3 is running");
                liveP.BorderBrush = Brush("#2D4A3B");
                head.Children.Add(liveP);
            } else if (gameRunning) {
                head.Children.Add(new TextBlock {
                    Text = "NEXT LAUNCH",
                    Foreground = Brush("#8A847A"),
                    FontSize = 10.5,
                    Margin = new Thickness(8, 0, 0, 0),
                    VerticalAlignment = VerticalAlignment.Center,
                    ToolTip = "Game is running — takes effect on next launch"
                });
            }
            if (item.Experimental) {
                head.Children.Add(Pill("Advanced", "#AAA398", "#24221F", "Advanced / experimental setting"));
            }
            text.Children.Add(head);

            string rawKey = "[" + item.Section + "] " + item.Key;
            card.ToolTip = rawKey + (string.IsNullOrWhiteSpace(item.Help) ? "" : (" — " + item.Help));
            string detail = showExperimental
                ? (rawKey + (string.IsNullOrWhiteSpace(item.Help) ? "" : (" — " + item.Help)))
                : (item.Help ?? "");
            if (!string.IsNullOrWhiteSpace(detail)) {
                text.Children.Add(new TextBlock {
                    Text = detail,
                    Foreground = Brush("#8A847A"),
                    FontSize = 12,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(0, 3, 0, 0)
                });
            }
            row.Children.Add(text);
            return card;
        }

        FrameworkElement BuildSettingControl(SettingItem item) {
            var wrap = new StackPanel {
                Orientation = Orientation.Horizontal,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(8, 8, 12, 8)
            };
            Action appendResetIfModified = delegate {
                if (!item.IsModified || item.Kind == SettingKind.Manual) return;
                var resetBtn = new Button {
                    Content = "Reset",
                    Padding = new Thickness(8, 4, 8, 4),
                    FontSize = 11.5,
                    Margin = new Thickness(7, 0, 0, 0),
                    Foreground = Brush("#AAA398"),
                    ToolTip = "Reset " + item.Label + " to default (" + item.DefaultValue + ")"
                };
                resetBtn.Click += delegate {
                    Run(delegate {
                        var res = settingsStore.ResetItem(item);
                        ForgeAudio.Play(ForgeSound.ToggleOff);
                        ActivityLog.Record(library != null ? library.Root : null, "SETTING_RESET_ITEM", item.Section + "." + item.Key + "=" + item.DefaultValue);
                        RefreshSettings();
                        UpdateLiveBadge();
                        Say(res.Message);
                    });
                };
                wrap.Children.Add(resetBtn);
            };
            if (item.Kind == SettingKind.Toggle) {
                bool on = item.IsToggleOn();
                string nextVal = on ? (item.ToggleFalseRaw ?? "0") : (item.ToggleTrueRaw ?? "1");
                var btn = new Button {
                    Content = on ? "On" : "Off",
                    Width = 82,
                    Padding = new Thickness(10, 5, 10, 5),
                    FontWeight = on ? FontWeights.SemiBold : FontWeights.Normal
                };
                StyleToggleButton(btn, on);
                btn.Click += delegate {
                    Run(delegate {
                        var res = settingsStore.SetValue(item, nextVal);
                        ForgeAudio.Play(on ? ForgeSound.ToggleOff : ForgeSound.ToggleOn);
                        ActivityLog.Record(library != null ? library.Root : null, "SETTING_CHANGE", item.Section + "." + item.Key + "=" + nextVal);
                        RefreshSettings();
                        UpdateLiveBadge();
                        Say(res.Message);
                    });
                };
                wrap.Children.Add(btn);
                appendResetIfModified();
                return wrap;
            }
            if (item.Kind == SettingKind.Choice) {
                var combo = new ComboBox { Width = 210 };
                int selectedIdx = -1;
                for (int i = 0; i < item.Choices.Count; i++) {
                    combo.Items.Add(item.Choices[i]);
                    if (string.Equals(item.Choices[i].Raw, item.Value, StringComparison.OrdinalIgnoreCase))
                        selectedIdx = i;
                }
                if (selectedIdx < 0 && !string.IsNullOrEmpty(item.Value)) {
                    var custom = new SettingChoice { Raw = item.Value, Label = item.Value };
                    combo.Items.Add(custom);
                    selectedIdx = combo.Items.Count - 1;
                }
                if (selectedIdx >= 0) combo.SelectedIndex = selectedIdx;
                bool initializing = true;
                combo.SelectionChanged += delegate {
                    if (initializing) return;
                    var chosen = combo.SelectedItem as SettingChoice;
                    if (chosen == null) return;
                    Run(delegate {
                        var res = settingsStore.SetValue(item, chosen.Raw);
                        ForgeAudio.Play(ForgeSound.Tab);
                        RefreshSettings();
                        UpdateLiveBadge();
                        Say(res.Message);
                    });
                };
                initializing = false;
                wrap.Children.Add(combo);
                appendResetIfModified();
                return wrap;
            }
            if (item.Kind == SettingKind.Number) {
                double cur;
                if (!double.TryParse(item.Value, NumberStyles.Float, CultureInfo.InvariantCulture, out cur))
                    double.TryParse(item.DefaultValue, NumberStyles.Float, CultureInfo.InvariantCulture, out cur);
                cur = Math.Max(item.Lo, Math.Min(item.Hi, cur));
                double step = item.Step > 0 ? item.Step : 1;

                var valText = new TextBlock {
                    Text = SettingsStore.FormatNumber(item, cur),
                    Foreground = Brush("#EFE9DE"),
                    FontFamily = new FontFamily("Consolas"),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = 13,
                    MinWidth = 48,
                    TextAlignment = TextAlignment.Right,
                    VerticalAlignment = VerticalAlignment.Center,
                    Margin = new Thickness(0, 0, 8, 0)
                };
                var minus = new Button { Content = "-", Width = 28, Padding = new Thickness(0, 3, 0, 3), FontSize = 14 };
                var slider = new Slider {
                    Minimum = item.Lo,
                    Maximum = item.Hi,
                    SmallChange = step,
                    LargeChange = step * 5,
                    TickFrequency = step,
                    IsSnapToTickEnabled = true,
                    Value = cur,
                    Width = 128,
                    VerticalAlignment = VerticalAlignment.Center,
                    Margin = new Thickness(6, 0, 6, 0)
                };
                var plus = new Button { Content = "+", Width = 28, Padding = new Thickness(0, 3, 0, 3), FontSize = 14 };

                Action<double> commit = v => {
                    Run(delegate {
                        string formatted = SettingsStore.FormatNumber(item, v);
                        if (string.Equals(formatted, item.Value, StringComparison.Ordinal)) return;
                        var res = settingsStore.SetValue(item, formatted);
                        ForgeAudio.Play(ForgeSound.Tab);
                        RefreshSettings();
                        UpdateLiveBadge();
                        Say(res.Message);
                    });
                };

                bool dragging = false;
                slider.ValueChanged += delegate {
                    valText.Text = SettingsStore.FormatNumber(item, slider.Value);
                };
                slider.AddHandler(Thumb.DragStartedEvent, new DragStartedEventHandler(delegate { dragging = true; }));
                slider.AddHandler(Thumb.DragCompletedEvent, new DragCompletedEventHandler(delegate {
                    dragging = false;
                    commit(slider.Value);
                }));
                slider.PreviewMouseLeftButtonUp += delegate {
                    if (!dragging) commit(slider.Value);
                };
                slider.KeyUp += delegate(object sender, KeyEventArgs e) {
                    if (e.Key == Key.Left || e.Key == Key.Right || e.Key == Key.Up || e.Key == Key.Down ||
                        e.Key == Key.Home || e.Key == Key.End || e.Key == Key.PageUp || e.Key == Key.PageDown)
                        commit(slider.Value);
                };
                minus.Click += delegate { commit(slider.Value - step); };
                plus.Click += delegate { commit(slider.Value + step); };

                wrap.Children.Add(valText);
                wrap.Children.Add(minus);
                wrap.Children.Add(slider);
                wrap.Children.Add(plus);
                appendResetIfModified();
                return wrap;
            }
            if (item.Kind == SettingKind.Text) {
                var box = new TextBox {
                    Text = item.Value ?? "",
                    Width = 196,
                    Padding = new Thickness(8, 5, 8, 5),
                    Background = Brush("#161513"),
                    Foreground = Brush("#EFE9DE"),
                    BorderBrush = Brush("#302D28"),
                    CaretBrush = Brush("#D4A553"),
                    VerticalContentAlignment = VerticalAlignment.Center,
                    ToolTip = "Type a new value and press Enter or click away to save"
                };
                Action commitText = delegate {
                    string entered = (box.Text ?? "").Trim();
                    if (string.Equals(entered, (item.Value ?? "").Trim(), StringComparison.Ordinal)) return;
                    Run(delegate {
                        var res = settingsStore.SetValue(item, entered);
                        ForgeAudio.Play(ForgeSound.Tab);
                        ActivityLog.Record(library != null ? library.Root : null, "SETTING_CHANGE", item.Section + "." + item.Key + "=" + entered);
                        RefreshSettings();
                        UpdateLiveBadge();
                        Say(res.Message);
                    });
                };
                box.KeyDown += delegate(object sender, KeyEventArgs e) {
                    if (e.Key == Key.Enter) {
                        commitText();
                        e.Handled = true;
                    } else if (e.Key == Key.Escape) {
                        box.Text = item.Value ?? "";
                        e.Handled = true;
                    }
                };
                box.LostFocus += delegate { commitText(); };
                wrap.Children.Add(box);
                appendResetIfModified();
                return wrap;
            }
            // Manual
            wrap.Children.Add(new TextBlock {
                Text = item.DisplayValue(),
                Foreground = Brush("#8A847A"),
                FontFamily = new FontFamily("Consolas"),
                FontSize = 12.5,
                MaxWidth = 220,
                TextTrimming = TextTrimming.CharacterEllipsis,
                ToolTip = "Edit directly in " + item.IniDisplay
            });
            return wrap;
        }

    }
}
