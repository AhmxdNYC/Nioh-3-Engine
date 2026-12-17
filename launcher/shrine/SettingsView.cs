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

        public void SetShowExperimental(bool show) {
            showExperimental = show;
            var btn = Find<Button>("ShowExperimental");
            btn.Content = show ? "Advanced: On" : "Advanced: Off";
            btn.BorderBrush = Brush(show ? "#A89A6C" : "#2A241C");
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
                    Foreground = Brush("#C4BEB0"), Margin = new Thickness(4, 8, 4, 8)
                });
                return;
            }

            string query = Find<TextBox>("SettingsSearchBox").Text;
            bool searching = !string.IsNullOrWhiteSpace(query);

            // Build visible category list
            var visibleCats = new List<SettingCategory>();
            foreach (var cat in settingsStore.Categories) {
                int visCount = cat.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query)));
                if (visCount > 0) visibleCats.Add(cat);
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
                Text = "MODS",
                Foreground = Brush("#A89A6C"),
                FontSize = 11,
                FontWeight = FontWeights.SemiBold,
                Margin = new Thickness(8, 4, 8, 6)
            });

            foreach (var bucket in modBuckets) {
                string modTitle = bucket.Item1;
                var secs = bucket.Item2;
                int modItemCount = secs.Sum(c => c.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query))));
                bool isMulti = secs.Count > 1;
                bool modContainsActive = !searching && secs.Any(c => c.Id == selectedCategoryId);
                bool isExpanded = isMulti && (searching || string.Equals(expandedSettingsMod, modTitle, StringComparison.OrdinalIgnoreCase));

                var modRow = new DockPanel { Cursor = Cursors.Hand };
                var modCard = new Border {
                    Child = modRow,
                    CornerRadius = new CornerRadius(3),
                    BorderThickness = new Thickness(1),
                    Margin = new Thickness(0, 0, 0, 3)
                };
                bool litMod = modContainsActive || isExpanded;
                AttachRowHover(modCard,
                    litMod ? "#241C14" : "#15110E",
                    litMod ? "#8C703A" : "#251E18",
                    "#2D2318",
                    "#C8A858");
                modRow.Children.Add(new Border {
                    Width = 3,
                    Background = Brush(modContainsActive ? "#F6D86B" : isExpanded ? "#C83E28" : "#00000000"),
                    CornerRadius = new CornerRadius(2, 0, 0, 2)
                });
                var cnt = new TextBlock {
                    Text = modItemCount.ToString(CultureInfo.InvariantCulture),
                    Foreground = Brush(litMod ? "#F6D86B" : "#8C8274"),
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
                        Foreground = Brush(litMod ? "#F6D86B" : "#9A9182"),
                        FontSize = 11,
                        Width = 14,
                        VerticalAlignment = VerticalAlignment.Center
                    });
                }
                labelWrap.Children.Add(new TextBlock {
                    Text = modTitle,
                    Foreground = Brush(litMod ? "#F6EFE2" : "#D4CCC0"),
                    FontSize = 13,
                    FontWeight = litMod ? FontWeights.SemiBold : FontWeights.Normal,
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
                        int catCount = cat.Items.Count(it => (showExperimental || !it.Experimental) && (!searching || it.Matches(query)));
                        bool active = !searching && cat.Id == selectedCategoryId;
                        var subRow = new DockPanel { Cursor = Cursors.Hand };
                        var subCard = new Border {
                            Child = subRow,
                            CornerRadius = new CornerRadius(3),
                            BorderThickness = new Thickness(1),
                            Margin = new Thickness(14, 0, 0, 2)
                        };
                        AttachRowHover(subCard,
                            active ? "#2C2217" : "#120F0D",
                            active ? "#C8A858" : "#00000000",
                            active ? "#33271A" : "#1E1813",
                            active ? "#F6D86B" : "#5A492F");
                        subRow.Children.Add(new Border {
                            Width = 3,
                            Background = Brush(active ? "#F6D86B" : "#3A3024"),
                            CornerRadius = new CornerRadius(2, 0, 0, 2)
                        });
                        var subCnt = new TextBlock {
                            Text = catCount.ToString(CultureInfo.InvariantCulture),
                            Foreground = Brush(active ? "#F6D86B" : "#7F7669"),
                            FontSize = 11,
                            Margin = new Thickness(6, 5, 8, 5),
                            VerticalAlignment = VerticalAlignment.Center
                        };
                        DockPanel.SetDock(subCnt, Dock.Right);
                        subRow.Children.Add(subCnt);
                        subRow.Children.Add(new TextBlock {
                            Text = cat.Name,
                            Foreground = Brush(active ? "#F6EFE2" : "#B5AC9E"),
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
                        Foreground = Brush("#C4BEB0"), Margin = new Thickness(4, 8, 4, 8), TextWrapping = TextWrapping.Wrap
                    });
                    return;
                }
                string lastCat = null;
                foreach (var pair in hits) {
                    if (pair.Item1.Id != lastCat) {
                        lastCat = pair.Item1.Id;
                        sRows.Children.Add(new TextBlock {
                            Text = pair.Item1.Group + " › " + pair.Item1.Name + "  (" + pair.Item1.IniDisplay + ")",
                            Foreground = Brush("#A89A6C"), FontSize = 12, FontWeight = FontWeights.SemiBold,
                            Margin = new Thickness(2, sRows.Children.Count == 0 ? 2 : 10, 2, 4)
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
            countLabel.Text = items.Count + " shown · " + totalVisible + " total";
            resetBtn.IsEnabled = items.Any(it => it.Kind != SettingKind.Manual);
            foreach (var it in items) sRows.Children.Add(SettingRow(it));
        }


        FrameworkElement SettingRow(SettingItem item) {
            var row = new DockPanel { LastChildFill = true };
            bool lit = item.IsModified || (item.Kind == SettingKind.Toggle && item.IsToggleOn());
            var card = new Border {
                Child = row,
                CornerRadius = new CornerRadius(3),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(0, 0, 0, 6)
            };
            AttachRowHover(card,
                lit ? "#181310" : "#13100E",
                lit ? "#3B3022" : "#26201A",
                "#211A14",
                lit ? "#A88B4A" : "#6E5A38");
            row.Children.Add(new Border { Width = 4, Background = Brush(lit ? "#F6D86B" : "#383027"), CornerRadius = new CornerRadius(2, 0, 0, 2) });

            FrameworkElement control = BuildSettingControl(item);
            DockPanel.SetDock(control, Dock.Right);
            row.Children.Add(control);

            var text = new StackPanel { Margin = new Thickness(12, 8, 10, 8) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock {
                Text = item.Label,
                Foreground = Brush("#F2ECE0"),
                FontWeight = FontWeights.SemiBold,
                VerticalAlignment = VerticalAlignment.Center
            });
            bool gameRunning = LiveBridge.IsGameRunning();
            if (item.Apply == ApplyMode.Live) {
                head.Children.Add(Pill("LIVE", "#F6D86B", "#2A2013", item.ApplyNote + " while Nioh 3 is running"));
            } else if (gameRunning) {
                head.Children.Add(Pill("NEXT LAUNCH", "#C4BEB0", "#1C1814", "Game is running — takes effect on next launch"));
            }
            if (item.Experimental) {
                head.Children.Add(Pill("ADV", "#C8A858", "#1C1712", "Advanced / experimental setting"));
            }
            text.Children.Add(head);

            string detail = "[" + item.Section + "] " + item.Key;
            if (!string.IsNullOrWhiteSpace(item.Help)) detail += " — " + item.Help;
            text.Children.Add(new TextBlock {
                Text = detail,
                Foreground = Brush("#B3AA9C"),
                FontSize = 12,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 3, 0, 0)
            });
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
                    Foreground = Brush("#C8B894"),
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
                    Width = 86,
                    Padding = new Thickness(10, 5, 10, 5),
                    Background = Brush(on ? "#2A2013" : "#15110F"),
                    BorderBrush = Brush(on ? "#C8A858" : "#342B22"),
                    Foreground = Brush(on ? "#F6D86B" : "#9A9182"),
                    FontWeight = on ? FontWeights.SemiBold : FontWeights.Normal
                };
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
                    Foreground = Brush("#F2D25A"),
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
                    Background = Brush("#0E0B09"),
                    Foreground = Brush("#ECE8DE"),
                    BorderBrush = Brush("#3A342C"),
                    CaretBrush = Brush("#F2D25A"),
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
                Foreground = Brush("#8C8678"),
                FontSize = 13,
                MaxWidth = 220,
                TextTrimming = TextTrimming.CharacterEllipsis,
                ToolTip = "Edit directly in " + item.IniDisplay
            });
            return wrap;
        }

    }
}
