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
        readonly Dictionary<string, string> highlightedKeybinds = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        DispatcherTimer keybindHighlightTimer;
        string scrollToKeybindId;

        void FlashKeybindHighlights(IEnumerable<KeybindChange> changes, double seconds) {
            highlightedKeybinds.Clear();
            scrollToKeybindId = null;
            if (changes != null) {
                foreach (var ch in changes) {
                    if (ch == null || string.IsNullOrEmpty(ch.EntryId)) continue;
                    highlightedKeybinds[ch.EntryId] = ch.OldDisplay + " → " + ch.NewDisplay;
                    if (scrollToKeybindId == null) scrollToKeybindId = ch.EntryId;
                }
            }
            if (keybindHighlightTimer != null) keybindHighlightTimer.Stop();
            if (highlightedKeybinds.Count > 0) {
                keybindHighlightTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(seconds) };
                keybindHighlightTimer.Tick += delegate {
                    keybindHighlightTimer.Stop();
                    highlightedKeybinds.Clear();
                    if (activeTab == "keybinds") RefreshKeybinds();
                };
                keybindHighlightTimer.Start();
            }
        }

        public void SetShowDisabledKeybinds(bool show) {
            showDisabledKeybinds = show;
            var btn = Find<Button>("ShowDisabledKeybinds");
            btn.Content = show ? "Disabled mods: On" : "Disabled mods: Off";
            btn.BorderBrush = Brush(show ? "#3E3A34" : "#302D28");
            btn.Foreground = Brush(show ? "#EFE9DE" : "#AAA398");
            Run(RefreshKeybinds);
        }

        public void SyncKeybinds() {
            if (keybindStore != null && library != null && settingsStore != null) {
                try { keybindStore.Reload(library, settingsStore); } catch { }
            }
            UpdateKeybindTabBadge();
            if (activeTab == "keybinds") RefreshKeybinds();
        }

        void UpdateKeybindTabBadge() {
            int count = keybindStore != null ? keybindStore.Conflicts.Count : 0;
            var pill = Find<Border>("KeybindConflictPill");
            var txt = Find<TextBlock>("KeybindConflictPillText");
            pill.Visibility = count > 0 ? Visibility.Visible : Visibility.Collapsed;
            txt.Text = count.ToString(CultureInfo.InvariantCulture);
            pill.ToolTip = count + (count == 1 ? " active shortcut conflict" : " active shortcut conflicts");
        }

        public void ResetAllKeybinds() {
            if (keybindStore == null) return;
            capturingKeybind = null;
            var res = keybindStore.ResetAll();
            ForgeAudio.Play(ForgeSound.ToggleOff);
            ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_RESET_ALL", res.Message);
            if (settingsStore != null) settingsStore.Reload();
            RefreshKeybinds();
            UpdateLiveBadge();
            Say(res.Message);
        }

        public void AutoResolveKeybinds() {
            if (keybindStore == null) return;
            capturingKeybind = null;
            var res = keybindStore.AutoResolveConflicts();
            ForgeAudio.Play(res.ResolvedCount > 0 ? ForgeSound.Resolve : ForgeSound.Tab);
            ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_AUTORESOLVE", res.Message);
            if (settingsStore != null) settingsStore.Reload();
            if (res.ChangedEntries.Count > 0) {
                // Clear search filter if active so the resolved row is guaranteed visible & scrollable
                var searchBox = Find<TextBox>("KeybindsSearchBox");
                if (searchBox != null && !string.IsNullOrWhiteSpace(searchBox.Text))
                    searchBox.Text = "";
                FlashKeybindHighlights(res.ChangedEntries, 4.5);
            }
            RefreshKeybinds();
            UpdateLiveBadge();
            Say(res.Message);
        }

        void HandleKeybindCapture(object sender, KeyEventArgs e) {
            if (capturingKeybind == null) return;
            Key key = e.Key == Key.System ? e.SystemKey : e.Key;
            if (key == Key.LeftCtrl || key == Key.RightCtrl
                || key == Key.LeftShift || key == Key.RightShift
                || key == Key.LeftAlt || key == Key.RightAlt
                || key == Key.LWin || key == Key.RWin) {
                return;
            }
            e.Handled = true;
            var target = capturingKeybind;
            capturingKeybind = null;

            if (key == Key.Escape) {
                RefreshKeybinds();
                Say("Keybind change cancelled.");
                return;
            }
            if (key == Key.Back) {
                Run(delegate {
                    var res = keybindStore.RebindKeyboard(target, 0, false, false, false);
                    RefreshKeybinds();
                    UpdateLiveBadge();
                    Say(res.Message);
                });
                return;
            }

            int vk = KeyMap.WpfKeyToVk(key);
            if (vk <= 0) {
                RefreshKeybinds();
                Say("Unsupported key pressed.");
                return;
            }
            bool ctrl = (Keyboard.Modifiers & ModifierKeys.Control) != 0;
            bool shift = (Keyboard.Modifiers & ModifierKeys.Shift) != 0;
            bool alt = (Keyboard.Modifiers & ModifierKeys.Alt) != 0;
            Run(delegate {
                string oldDisp = target.DisplayKey;
                var res = keybindStore.RebindKeyboard(target, vk, ctrl, shift, alt);
                ForgeAudio.Play(ForgeSound.Resolve);
                ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_CHANGE", target.Id + " -> " + target.DisplayKey);
                FlashKeybindHighlights(new[] {
                    new KeybindChange { EntryId = target.Id, ModDisplayName = target.ModDisplayName, Label = target.Label, OldDisplay = oldDisp, NewDisplay = target.DisplayKey }
                }, 3.5);
                RefreshKeybinds();
                UpdateLiveBadge();
                Say(res.Message);
            });
        }

        void StartCapturingKeybind(KeybindEntry target) {
            if (target == null || !target.Editable) return;
            capturingKeybind = target;
            scrollToKeybindId = target.Id;
            // Clear search filter if the target wouldn't be visible
            var searchBox = Find<TextBox>("KeybindsSearchBox");
            if (searchBox != null && !string.IsNullOrWhiteSpace(searchBox.Text) && !target.Matches(searchBox.Text))
                searchBox.Text = "";
            ForgeAudio.Play(ForgeSound.Tab);
            RefreshKeybinds();
            Say("Listening for new key for " + target.ModDisplayName + " › " + target.Label + " (currently " + target.DisplayKey + "). Press any key, Backspace to unbind, or Esc to cancel.");
        }

        public void RefreshKeybinds() {
            var kRows = Find<StackPanel>("KeybindsRows");
            var banner = Find<Border>("KeybindConflictBanner");
            var bannerList = Find<StackPanel>("KeybindConflictList");
            var capBanner = Find<Border>("KeybindCaptureBanner");
            var capBody = Find<StackPanel>("KeybindCaptureBody");
            var summary = Find<TextBlock>("KeybindsSummary");
            var resolveBtn = Find<Button>("AutoResolveKeybinds");
            var resetAllBtn = Find<Button>("ResetAllKeybinds");
            kRows.Children.Clear();
            bannerList.Children.Clear();
            capBody.Children.Clear();
            UpdateKeybindTabBadge();

            if (capturingKeybind != null) {
                capBanner.Visibility = Visibility.Visible;
                capBody.Children.Add(new TextBlock {
                    Text = "PRESS ANY KEY NOW  —  Rebinding: " + capturingKeybind.ModDisplayName + " › " + capturingKeybind.Label,
                    Foreground = Brush("#EFE9DE"),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = 13,
                    TextWrapping = TextWrapping.Wrap
                });
                string capSub = "Current key: " + capturingKeybind.DisplayKey + "  ·  " + capturingKeybind.IniDisplay + " [" + capturingKeybind.Section + "] " + capturingKeybind.Key;
                if (capturingKeybind.ConflictGroup > 0 && capturingKeybind.ConflictsWith.Count > 0)
                    capSub += "  ·  Resolves conflict with: " + string.Join(", ", capturingKeybind.ConflictsWith.ToArray());
                capBody.Children.Add(new TextBlock {
                    Text = capSub,
                    Foreground = Brush("#AAA398"),
                    FontSize = 12,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(0, 3, 0, 0)
                });
            } else {
                capBanner.Visibility = Visibility.Collapsed;
            }

            if (library == null || keybindStore == null) {
                banner.Visibility = Visibility.Collapsed;
                summary.Text = "0 shortcuts";
                resolveBtn.IsEnabled = false;
                if (resetAllBtn != null) resetAllBtn.IsEnabled = false;
                kRows.Children.Add(new TextBlock {
                    Text = "Choose the game folder to inspect mod shortcuts and resolve conflicts.",
                    Foreground = Brush("#8A847A"), Margin = new Thickness(4, 8, 4, 8)
                });
                return;
            }

            int activeCount = keybindStore.Entries.Count(e => e.IsActive);
            int conflictCount = keybindStore.Conflicts.Count;
            summary.Text = activeCount + " active · " + (conflictCount == 0
                ? "0 conflicts"
                : conflictCount + (conflictCount == 1 ? " conflict" : " conflicts"));
            summary.Foreground = Brush(conflictCount > 0 ? "#E5B567" : "#8A847A");
            resolveBtn.IsEnabled = conflictCount > 0;
            if (resetAllBtn != null)
                resetAllBtn.IsEnabled = keybindStore.Entries.Any(e => e.Editable && e.IsModified);

            if (conflictCount > 0) {
                banner.Visibility = Visibility.Visible;
                bannerList.Children.Add(new TextBlock {
                    Text = (conflictCount == 1
                        ? "1 active shortcut conflict — pick which mod to rebind, or click Auto-resolve:"
                        : conflictCount + " active shortcut conflicts — pick which mod to rebind, or click Auto-resolve:"),
                    Foreground = Brush("#E5B567"), FontWeight = FontWeights.SemiBold, FontSize = 12.5,
                    Margin = new Thickness(0, 0, 0, 6)
                });
                int conflictIdx = 0;
                foreach (var c in keybindStore.Conflicts) {
                    var cDock = new DockPanel { LastChildFill = true };
                    var pickRow = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(12, 0, 0, 0) };
                    DockPanel.SetDock(pickRow, Dock.Right);
                    foreach (var ce in c.Entries) {
                        var capturedEntry = ce;
                        bool isThisCap = ReferenceEquals(capturingKeybind, capturedEntry);
                        var pickBtn = new Button {
                            Content = isThisCap
                                ? ("Listening: " + capturedEntry.ModDisplayName + "...")
                                : ("Rebind " + capturedEntry.ModDisplayName),
                            Padding = new Thickness(10, 4, 10, 4),
                            FontSize = 11.5,
                            Margin = new Thickness(6, 0, 0, 0),
                            IsEnabled = capturedEntry.Editable,
                            Background = Brush(isThisCap ? "#2C2925" : "#24221F"),
                            BorderBrush = Brush(isThisCap ? "#D4A553" : "#3A3630"),
                            Foreground = Brush(isThisCap ? "#EFE9DE" : "#AAA398"),
                            FontWeight = isThisCap ? FontWeights.SemiBold : FontWeights.Normal,
                            ToolTip = capturedEntry.Editable
                                ? ("Click to rebind " + capturedEntry.ModDisplayName + " · " + capturedEntry.Label + " away from " + c.DisplayKey)
                                : "This mod's shortcut is read-only — rebind the other mod instead"
                        };
                        pickBtn.Click += delegate { StartCapturingKeybind(capturedEntry); };
                        pickRow.Children.Add(pickBtn);
                    }
                    cDock.Children.Add(pickRow);
                    var cHead = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
                    var cKey = Keycap(c.DisplayKey);
                    cKey.Margin = new Thickness(0, 0, 8, 0);
                    cHead.Children.Add(cKey);
                    string members = string.Join("  ·  ", c.Entries.Select(e => e.ModDisplayName + " (" + e.Label + ")").ToArray());
                    cHead.Children.Add(new TextBlock {
                        Text = members,
                        Foreground = Brush("#EFE9DE"), FontSize = 12.5, FontWeight = FontWeights.SemiBold,
                        VerticalAlignment = VerticalAlignment.Center, TextWrapping = TextWrapping.Wrap
                    });
                    cDock.Children.Add(cHead);
                    bannerList.Children.Add(new Border {
                        Child = cDock,
                        BorderBrush = Brush("#3B2E1B"),
                        BorderThickness = new Thickness(0, conflictIdx == 0 ? 0 : 1, 0, 0),
                        Padding = new Thickness(0, conflictIdx == 0 ? 2 : 7, 0, 4)
                    });
                    conflictIdx++;
                }
            } else {
                banner.Visibility = Visibility.Collapsed;
            }

            string query = Find<TextBox>("KeybindsSearchBox").Text;
            bool searching = !string.IsNullOrWhiteSpace(query);
            var shown = keybindStore.Entries.Where(e => {
                if (!showDisabledKeybinds && !searching && (!e.IsModEnabled || !e.IsFeatureEnabled)) return false;
                return e.Matches(query);
            }).ToList();

            if (shown.Count == 0) {
                kRows.Children.Add(new TextBlock {
                    Text = searching
                        ? "No shortcuts match \"" + query.Trim() + "\". Press Esc to clear."
                        : "No active shortcuts found for enabled mods. Toggle Disabled mods: On to inspect inactive mods.",
                    Foreground = Brush("#8A847A"), Margin = new Thickness(4, 8, 4, 8), TextWrapping = TextWrapping.Wrap
                });
                return;
            }

            // Group by ModDisplayName and remember first highlighted row to scroll into view
            string lastMod = null;
            FrameworkElement scrollTarget = null;
            foreach (var entry in shown) {
                if (!string.Equals(entry.ModDisplayName, lastMod, StringComparison.Ordinal)) {
                    lastMod = entry.ModDisplayName;
                    string capturedMod = lastMod;
                    bool modHasModified = keybindStore.Entries.Any(e => e.Editable && e.IsModified
                        && string.Equals(e.ModDisplayName, capturedMod, StringComparison.OrdinalIgnoreCase));
                    var modHeader = new DockPanel {
                        Margin = new Thickness(2, kRows.Children.Count == 0 ? 4 : 16, 2, 6)
                    };
                    if (modHasModified) {
                        var resetModBtn = new Button {
                            Content = "Reset defaults",
                            Padding = new Thickness(9, 2, 9, 2),
                            FontSize = 11.5,
                            Foreground = Brush("#AAA398"),
                            ToolTip = "Reset all modified shortcuts for " + capturedMod + " back to defaults"
                        };
                        DockPanel.SetDock(resetModBtn, Dock.Right);
                        resetModBtn.Click += delegate {
                            Run(delegate {
                                capturingKeybind = null;
                                var res = keybindStore.ResetMod(capturedMod);
                                ForgeAudio.Play(ForgeSound.ToggleOff);
                                ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_RESET_MOD", capturedMod);
                                if (settingsStore != null) settingsStore.Reload();
                                RefreshKeybinds();
                                UpdateLiveBadge();
                                Say(res.Message);
                            });
                        };
                        modHeader.Children.Add(resetModBtn);
                    }
                    if (!string.IsNullOrWhiteSpace(entry.IniDisplay)) {
                        var iniMeta = new TextBlock {
                            Text = entry.IniDisplay,
                            Foreground = Brush("#8A847A"),
                            FontFamily = new FontFamily("Consolas"),
                            FontSize = 11.5,
                            Margin = new Thickness(8, 0, modHasModified ? 10 : 0, 0),
                            VerticalAlignment = VerticalAlignment.Center
                        };
                        DockPanel.SetDock(iniMeta, Dock.Right);
                        modHeader.Children.Add(iniMeta);
                    }
                    var modLeft = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
                    modLeft.Children.Add(new TextBlock {
                        Text = entry.ModDisplayName,
                        Foreground = Brush(entry.IsModEnabled ? "#AAA398" : "#8A847A"),
                        FontSize = 12.5, FontWeight = FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center
                    });
                    if (string.Equals(entry.ModKey, "ReShade", StringComparison.OrdinalIgnoreCase)
                        || string.Equals(entry.ModKey, "OptiScaler", StringComparison.OrdinalIgnoreCase)) {
                        modLeft.Children.Add(Pill("Graphics overlay", "#8A847A", "#24221F", "Graphics overlay shortcut"));
                    }
                    if (!entry.IsModEnabled) {
                        modLeft.Children.Add(Pill("Mod off", "#8A847A", "#24221F", "This mod is currently disabled in the Mods tab"));
                    }
                    modHeader.Children.Add(modLeft);
                    var modHeaderBorder = new Border {
                        Child = modHeader,
                        BorderBrush = Brush("#26231F"),
                        BorderThickness = new Thickness(0, 0, 0, 1),
                        Padding = new Thickness(0, 0, 0, 5),
                        Margin = new Thickness(0, 0, 0, 6)
                    };
                    kRows.Children.Add(modHeaderBorder);
                }
                var rowEl = KeybindRow(entry);
                kRows.Children.Add(rowEl);
                if (scrollTarget == null && !string.IsNullOrEmpty(scrollToKeybindId)
                    && string.Equals(entry.Id, scrollToKeybindId, StringComparison.OrdinalIgnoreCase)) {
                    scrollTarget = rowEl;
                }
            }
            if (scrollTarget != null) {
                var capturedTarget = scrollTarget;
                scrollToKeybindId = null;
                Window.Dispatcher.BeginInvoke(DispatcherPriority.Loaded, new Action(delegate {
                    try { capturedTarget.BringIntoView(); } catch { }
                }));
            }
        }

        FrameworkElement KeybindRow(KeybindEntry entry) {
            bool isCapturing = ReferenceEquals(capturingKeybind, entry);
            bool conflict = entry.ConflictGroup > 0;
            bool active = entry.IsActive;
            string changedDelta;
            bool highlighted = highlightedKeybinds.TryGetValue(entry.Id ?? "", out changedDelta);
            var row = new DockPanel { LastChildFill = true };
            var card = new Border {
                Child = row,
                CornerRadius = new CornerRadius(8),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(0, 0, 0, 6)
            };
            AttachRowHover(card,
                isCapturing ? "#26221B" : highlighted ? "#18241E" : conflict ? "#211B14" : "#1C1A18",
                isCapturing ? "#D4A553" : highlighted ? "#2D4A3B" : conflict ? "#4F3D23" : "#2A2723",
                isCapturing ? "#2C271F" : highlighted ? "#1E2D25" : conflict ? "#282017" : "#22201D",
                isCapturing ? "#E0B667" : highlighted ? "#3B614D" : conflict ? "#6B522D" : "#3A3630");

            var controls = new StackPanel {
                Orientation = Orientation.Horizontal,
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(8, 8, 12, 8)
            };
            DockPanel.SetDock(controls, Dock.Right);

            if (entry.Format == KeybindFormat.Gamepad && entry.Editable) {
                var combo = new ComboBox { Width = 148 };
                int sel = -1;
                for (int i = 0; i < KeyMap.GamepadChoices.Length; i++) {
                    combo.Items.Add(KeyMap.GamepadChoices[i]);
                    if (string.Equals(KeyMap.GamepadChoices[i], entry.RawValue, StringComparison.OrdinalIgnoreCase)) sel = i;
                }
                if (sel < 0 && !string.IsNullOrEmpty(entry.RawValue)) {
                    combo.Items.Add(entry.RawValue);
                    sel = combo.Items.Count - 1;
                }
                if (sel >= 0) combo.SelectedIndex = sel;
                bool init = true;
                var captured = entry;
                combo.SelectionChanged += delegate {
                    if (init) return;
                    string chosen = combo.SelectedItem as string;
                    if (chosen == null) return;
                    Run(delegate {
                        var res = keybindStore.RebindGamepad(captured, chosen);
                        RefreshKeybinds();
                        Say(res.Message);
                    });
                };
                init = false;
                controls.Children.Add(combo);
                if (active) {
                    var offBtn = new Button {
                        Content = "Off",
                        Padding = new Thickness(9, 4, 9, 4),
                        FontSize = 12,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush("#AAA398"),
                        ToolTip = "Turn off / unbind this gamepad shortcut"
                    };
                    offBtn.Click += delegate {
                        Run(delegate {
                            capturingKeybind = null;
                            var res = keybindStore.DisableEntry(captured);
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_OFF", captured.Id);
                            RefreshKeybinds();
                            UpdateLiveBadge();
                            Say(res.Message);
                        });
                    };
                    controls.Children.Add(offBtn);
                }
                if (entry.IsModified) {
                    var resetBtn = new Button {
                        Content = "Reset",
                        Padding = new Thickness(8, 4, 8, 4),
                        FontSize = 12,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush("#AAA398"),
                        ToolTip = "Reset to default (" + entry.DefaultValue + ")"
                    };
                    resetBtn.Click += delegate {
                        Run(delegate {
                            capturingKeybind = null;
                            var res = keybindStore.ResetEntry(captured);
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            RefreshKeybinds();
                            UpdateLiveBadge();
                            Say(res.Message);
                        });
                    };
                    controls.Children.Add(resetBtn);
                }
            } else {
                // Physical keycap badge (clickable to rebind when editable!)
                var keycap = new Border {
                    Background = Brush(highlighted ? "#18241E" : conflict ? "#2B2217" : "#24221F"),
                    BorderBrush = Brush(isCapturing ? "#D4A553" : highlighted ? "#2D4A3B" : conflict ? "#6B522D" : "#3A3630"),
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(5),
                    Padding = new Thickness(10, 4, 10, 4),
                    MinWidth = 76,
                    VerticalAlignment = VerticalAlignment.Center,
                    Cursor = entry.Editable ? Cursors.Hand : Cursors.Arrow,
                    ToolTip = entry.Editable ? "Click to rebind shortcut" : "Read-only shortcut"
                };
                keycap.Child = new TextBlock {
                    Text = isCapturing ? "Press key…" : entry.DisplayKey,
                    Foreground = Brush(isCapturing ? "#D4A553" : highlighted ? "#8AD9B0" : conflict ? "#E5B567" : active ? "#EFE9DE" : "#8A847A"),
                    FontFamily = new FontFamily("Consolas"),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = 12.5,
                    HorizontalAlignment = HorizontalAlignment.Center
                };
                if (entry.Editable) {
                    var capKeyEntry = entry;
                    keycap.MouseLeftButtonUp += delegate {
                        if (ReferenceEquals(capturingKeybind, capKeyEntry)) {
                            capturingKeybind = null;
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            RefreshKeybinds();
                            Say("Keybind change cancelled.");
                        } else {
                            StartCapturingKeybind(capKeyEntry);
                        }
                    };
                }
                controls.Children.Add(keycap);

                if (entry.Editable) {
                    var captured = entry;
                    var rebindBtn = new Button {
                        Content = isCapturing ? "Cancel" : "Rebind",
                        Padding = new Thickness(10, 4, 10, 4),
                        FontSize = 12,
                        Margin = new Thickness(8, 0, 0, 0),
                        BorderBrush = Brush(isCapturing ? "#D4A553" : "#302D28"),
                        Foreground = Brush(isCapturing ? "#D4A553" : "#EFE9DE"),
                        ToolTip = isCapturing ? "Press Esc to cancel or Backspace to unbind" : "Click then press any keyboard key (Backspace = Off, Esc = Cancel)"
                    };
                    rebindBtn.Click += delegate {
                        if (ReferenceEquals(capturingKeybind, captured)) {
                            capturingKeybind = null;
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            RefreshKeybinds();
                            Say("Keybind change cancelled.");
                        } else {
                            StartCapturingKeybind(captured);
                        }
                    };
                    controls.Children.Add(rebindBtn);

                    // Fixed-width Off slot keeps keycaps aligned vertically across bound & unbound rows
                    var offBtn = new Button {
                        Content = "Off",
                        Width = 42,
                        Padding = new Thickness(0, 4, 0, 4),
                        FontSize = 12,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush("#AAA398"),
                        Visibility = active ? Visibility.Visible : Visibility.Hidden,
                        IsEnabled = active,
                        ToolTip = "Turn off / unbind this shortcut"
                    };
                    offBtn.Click += delegate {
                        Run(delegate {
                            capturingKeybind = null;
                            var res = keybindStore.DisableEntry(captured);
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            ActivityLog.Record(library != null ? library.Root : null, "KEYBIND_OFF", captured.Id);
                            if (settingsStore != null) settingsStore.Reload();
                            RefreshKeybinds();
                            UpdateLiveBadge();
                            Say(res.Message);
                        });
                    };
                    controls.Children.Add(offBtn);

                    if (entry.IsModified) {
                        var resetBtn = new Button {
                            Content = "Reset",
                            Padding = new Thickness(8, 4, 8, 4),
                            FontSize = 12,
                            Margin = new Thickness(6, 0, 0, 0),
                            Foreground = Brush("#AAA398"),
                            ToolTip = "Reset to default (" + entry.DefaultValue + ")"
                        };
                        resetBtn.Click += delegate {
                            Run(delegate {
                                capturingKeybind = null;
                                var res = keybindStore.ResetEntry(captured);
                                ForgeAudio.Play(ForgeSound.ToggleOff);
                                if (settingsStore != null) settingsStore.Reload();
                                RefreshKeybinds();
                                UpdateLiveBadge();
                                Say(res.Message);
                            });
                        };
                        controls.Children.Add(resetBtn);
                    }
                }
            }
            row.Children.Add(controls);

            var text = new StackPanel { Margin = new Thickness(14, 9, 10, 9) };
            var head = new WrapPanel { Orientation = Orientation.Horizontal };
            head.Children.Add(new TextBlock {
                Text = entry.Label,
                Foreground = Brush(active || entry.IsModEnabled ? "#EFE9DE" : "#8A847A"),
                FontWeight = FontWeights.SemiBold,
                FontSize = 13.5,
                VerticalAlignment = VerticalAlignment.Center
            });
            if (isCapturing) {
                var capP = Pill("Listening — press key", "#12110F", "#D4A553", "Press any key now to bind " + entry.ModDisplayName + " · " + entry.Label);
                capP.BorderBrush = Brush("#D4A553");
                head.Children.Add(capP);
            } else if (highlighted) {
                var chP = Pill("Changed · " + changedDelta, "#8AD9B0", "#18241E", "Automatically updated to resolve shortcut conflict");
                chP.BorderBrush = Brush("#2D4A3B");
                head.Children.Add(chP);
            } else if (conflict) {
                var cfP = Pill("CONFLICT", "#E5B567", "#2B2217", "Clashes with: " + string.Join(", ", entry.ConflictsWith.ToArray()));
                cfP.BorderBrush = Brush("#4F3D23");
                head.Children.Add(cfP);
            } else if (!entry.IsModEnabled) {
                head.Children.Add(Pill("Mod off", "#8A847A", "#24221F", "Mod is turned off"));
            } else if (!entry.IsFeatureEnabled) {
                head.Children.Add(Pill("Feature off", "#8A847A", "#24221F", "Hotkey toggle is disabled in INI"));
            } else if (entry.Format == KeybindFormat.Gamepad) {
                head.Children.Add(Pill("Gamepad", "#8A847A", "#24221F", "Controller shortcut"));
            }
            text.Children.Add(head);

            string techInfo = entry.IniDisplay + "  [" + entry.Section + "] " + entry.Key;
            card.ToolTip = techInfo + (string.IsNullOrWhiteSpace(entry.Help) ? "" : (" — " + entry.Help));
            string sub = conflict
                ? ("Clashes with " + string.Join(", ", entry.ConflictsWith.ToArray()))
                : (entry.Help ?? "");
            if (!string.IsNullOrWhiteSpace(sub)) {
                text.Children.Add(new TextBlock {
                    Text = sub,
                    Foreground = Brush(conflict ? "#E5B567" : "#8A847A"),
                    FontSize = 12,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(0, 2, 0, 0)
                });
            }
            row.Children.Add(text);
            return card;
        }

    }
}
