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
            btn.BorderBrush = Brush(show ? Theme.EdgeStrong : Theme.EdgeSoft);
            btn.Foreground = Brush(show ? Theme.Text : Theme.TextMuted);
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
            foreach (string name in new[] { "KeybindConflictPill", "NavKeybindConflictPill" }) {
                var pill = Find<Border>(name);
                pill.Visibility = count > 0 ? Visibility.Visible : Visibility.Collapsed;
                Find<TextBlock>(name + "Text").Text = count.ToString(CultureInfo.InvariantCulture);
                pill.ToolTip = count + (count == 1 ? " active shortcut conflict" : " active shortcut conflicts");
            }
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
                Say("Hotkey change cancelled.");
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

            int vk = WpfKeyToVk(key);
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

        static int WpfKeyToVk(Key key) {
            if (key == Key.System || key == Key.None
                || key == Key.LeftCtrl || key == Key.RightCtrl
                || key == Key.LeftShift || key == Key.RightShift
                || key == Key.LeftAlt || key == Key.RightAlt
                || key == Key.LWin || key == Key.RWin)
                return 0;
            return KeyInterop.VirtualKeyFromKey(key);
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
            keyRows.Clear();
            bannerList.Children.Clear();
            capBody.Children.Clear();
            UpdateKeybindTabBadge();

            if (capturingKeybind != null) {
                capBanner.Visibility = Visibility.Visible;
                capBody.Children.Add(new TextBlock {
                    Text = "Press the new key for " + capturingKeybind.ModDisplayName + " › " + capturingKeybind.Label,
                    Foreground = Brush(Theme.Text),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = Theme.FontButton,
                    TextWrapping = TextWrapping.Wrap
                });
                string capSub = "Current key: " + capturingKeybind.DisplayKey + "  ·  " + capturingKeybind.IniDisplay + " [" + capturingKeybind.Section + "] " + capturingKeybind.Key;
                if (capturingKeybind.ConflictGroup > 0 && capturingKeybind.ConflictsWith.Count > 0)
                    capSub += "  ·  Resolves conflict with: " + string.Join(", ", capturingKeybind.ConflictsWith.ToArray());
                capBody.Children.Add(new TextBlock {
                    Text = capSub,
                    Foreground = Brush(Theme.TextMuted),
                    FontSize = Theme.FontNote,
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
                    Foreground = Brush(Theme.TextDim), Margin = new Thickness(4, 8, 4, 8)
                });
                return;
            }

            int activeCount = keybindStore.Entries.Count(e => e.IsActive);
            int conflictCount = keybindStore.Conflicts.Count;
            summary.Text = activeCount + " active · " + (conflictCount == 0
                ? "0 conflicts"
                : conflictCount + (conflictCount == 1 ? " conflict" : " conflicts"));
            summary.Foreground = Brush(conflictCount > 0 ? Theme.WarnText : Theme.TextDim);
            resolveBtn.IsEnabled = conflictCount > 0;
            if (resetAllBtn != null)
                resetAllBtn.IsEnabled = keybindStore.Entries.Any(e => e.Editable && e.IsModified);

            if (conflictCount > 0) {
                banner.Visibility = Visibility.Visible;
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
                                ? "Press a key\u2026"
                                : ("Change " + capturedEntry.ModDisplayName),
                            Padding = new Thickness(12, 5, 12, 5),
                            FontSize = Theme.FontNote,
                            Margin = new Thickness(8, 0, 0, 0),
                            IsEnabled = capturedEntry.Editable,
                            Background = Brush(isThisCap ? Theme.EdgeSoft : Theme.PanelRaised),
                            BorderBrush = Brush(isThisCap ? Theme.Accent : Theme.Edge),
                            Foreground = Brush(Theme.Text),
                            ToolTip = capturedEntry.Editable
                                ? ("Click to rebind " + capturedEntry.ModDisplayName + " · " + capturedEntry.Label + " away from " + c.DisplayKey)
                                : "This mod's shortcut is read-only — rebind the other mod instead"
                        };
                        pickBtn.Click += delegate { StartCapturingKeybind(capturedEntry); };
                        pickRow.Children.Add(pickBtn);
                    }
                    cDock.Children.Add(pickRow);
                    var mods = c.Entries.Select(e => e.ModDisplayName).Distinct().ToArray();
                    string who = mods.Length == 1 ? mods[0] + " twice"
                        : string.Join(", ", mods.Take(mods.Length - 1).ToArray()) + " and " + mods[mods.Length - 1];
                    cDock.Children.Add(WarnIcon());
                    cDock.Children.Add(NoticeText(c.DisplayKey + " is used by " + who, "Pressing it sets off " + (c.Entries.Count == 2 ? "both" : "all of them") + ". Change one here, or let Auto-resolve pick a free key."));
                    bannerList.Children.Add(new Border {
                        Child = cDock,
                        BorderBrush = Brush(Theme.EdgeSoft),
                        BorderThickness = new Thickness(0, conflictIdx == 0 ? 0 : 1, 0, 0),
                        Padding = new Thickness(0, conflictIdx == 0 ? 0 : 10, 0, conflictIdx == conflictCount - 1 ? 0 : 10)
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
                    Foreground = Brush(Theme.TextDim), Margin = new Thickness(4, 8, 4, 8), TextWrapping = TextWrapping.Wrap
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
                            FontSize = Theme.FontSmall,
                            Foreground = Brush(Theme.TextMuted),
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
                            Foreground = Brush(Theme.TextDim),
                            FontFamily = new FontFamily("Consolas"),
                            FontSize = Theme.FontSmall,
                            Margin = new Thickness(8, 0, modHasModified ? 10 : 0, 0),
                            VerticalAlignment = VerticalAlignment.Center
                        };
                        DockPanel.SetDock(iniMeta, Dock.Right);
                        modHeader.Children.Add(iniMeta);
                    }
                    var modLeft = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
                    modLeft.Children.Add(new TextBlock {
                        Text = entry.ModDisplayName,
                        Foreground = Brush(entry.IsModEnabled ? Theme.TextMuted : Theme.TextDim),
                        FontSize = Theme.FontControl, FontWeight = FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center
                    });
                    if (string.Equals(entry.ModKey, "ReShade", StringComparison.OrdinalIgnoreCase)
                        || string.Equals(entry.ModKey, "OptiScaler", StringComparison.OrdinalIgnoreCase)) {
                        modLeft.Children.Add(Pill("Graphics overlay", Theme.TextDim, Theme.PanelRaised, "Graphics overlay shortcut"));
                    }
                    if (!entry.IsModEnabled) {
                        modLeft.Children.Add(Pill("Mod off", Theme.TextDim, Theme.PanelRaised, "This mod is currently disabled in the Mods tab"));
                    }
                    modHeader.Children.Add(modLeft);
                    var modHeaderBorder = new Border {
                        Child = modHeader,
                        BorderBrush = Brush(Theme.EdgeFaint),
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
                CornerRadius = new CornerRadius(Theme.RadiusCard),
                BorderThickness = new Thickness(1),
                Margin = new Thickness(0, 0, 0, 6)
            };
            AttachRowHover(card,
                isCapturing ? Theme.EdgeFaint : highlighted ? Theme.OkBg : Theme.Panel,
                isCapturing ? Theme.Accent : highlighted ? Theme.OkEdge : Theme.EdgeFaint,
                isCapturing ? Theme.EdgeSoft : highlighted ? Theme.OkBgHover : Theme.PanelRaised,
                isCapturing ? Theme.AccentBright : highlighted ? Theme.OkEdgeHover : Theme.Edge);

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
                        FontSize = Theme.FontNote,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush(Theme.TextMuted),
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
                        FontSize = Theme.FontNote,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush(Theme.TextMuted),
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
                    Background = Brush(highlighted ? Theme.OkBg : Theme.PanelRaised),
                    BorderBrush = Brush(isCapturing ? Theme.Accent : highlighted ? Theme.OkEdge : conflict ? Theme.AccentLine : Theme.Edge),
                    BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(Theme.RadiusKey),
                    Padding = new Thickness(10, 4, 10, 4),
                    MinWidth = 76,
                    VerticalAlignment = VerticalAlignment.Center,
                    Cursor = entry.Editable ? Cursors.Hand : Cursors.Arrow,
                    ToolTip = entry.Editable ? "Click to rebind shortcut" : "Read-only shortcut"
                };
                keycap.Child = new TextBlock {
                    Text = isCapturing ? "Press key…" : entry.DisplayKey,
                    Foreground = Brush(isCapturing ? Theme.Accent : highlighted ? Theme.OkText : conflict ? Theme.WarnText : active ? Theme.Text : Theme.TextDim),
                    FontFamily = new FontFamily("Consolas"),
                    FontWeight = FontWeights.SemiBold,
                    FontSize = Theme.FontControl,
                    HorizontalAlignment = HorizontalAlignment.Center
                };
                if (entry.Editable) {
                    var capKeyEntry = entry;
                    keycap.MouseLeftButtonUp += delegate {
                        if (ReferenceEquals(capturingKeybind, capKeyEntry)) {
                            capturingKeybind = null;
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            RefreshKeybinds();
                            Say("Hotkey change cancelled.");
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
                        FontSize = Theme.FontNote,
                        Margin = new Thickness(8, 0, 0, 0),
                        BorderBrush = Brush(isCapturing ? Theme.Accent : Theme.EdgeSoft),
                        Foreground = Brush(isCapturing ? Theme.Accent : Theme.Text),
                        ToolTip = isCapturing ? "Press Esc to cancel or Backspace to unbind" : "Click then press any keyboard key (Backspace = Off, Esc = Cancel)"
                    };
                    rebindBtn.Click += delegate {
                        if (ReferenceEquals(capturingKeybind, captured)) {
                            capturingKeybind = null;
                            ForgeAudio.Play(ForgeSound.ToggleOff);
                            RefreshKeybinds();
                            Say("Hotkey change cancelled.");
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
                        FontSize = Theme.FontNote,
                        Margin = new Thickness(6, 0, 0, 0),
                        Foreground = Brush(Theme.TextMuted),
                        Visibility = active && !entry.NeverOff ? Visibility.Visible : Visibility.Hidden,
                        IsEnabled = active && !entry.NeverOff,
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
                            FontSize = Theme.FontNote,
                            Margin = new Thickness(6, 0, 0, 0),
                            Foreground = Brush(Theme.TextMuted),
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
                Foreground = Brush(active || entry.IsModEnabled ? Theme.Text : Theme.TextDim),
                FontWeight = FontWeights.SemiBold,
                FontSize = Theme.FontLabel,
                VerticalAlignment = VerticalAlignment.Center
            });
            if (isCapturing) {
                var capP = Pill("Listening — press key", Theme.Ink, Theme.Accent, "Press any key now to bind " + entry.ModDisplayName + " · " + entry.Label);
                capP.BorderBrush = Brush(Theme.Accent);
                head.Children.Add(capP);
            } else if (highlighted) {
                var chP = Pill("Changed · " + changedDelta, Theme.OkText, Theme.OkBg, "Automatically updated to resolve shortcut conflict");
                chP.BorderBrush = Brush(Theme.OkEdge);
                head.Children.Add(chP);
            } else if (conflict) {
                // Goes to the next row with the same key.
                var same = keybindStore.Entries.Where(k => k.ConflictGroup == entry.ConflictGroup).ToList();
                var other = same[(same.IndexOf(entry) + 1) % same.Count];
                string where = other.ModDisplayName + " (" + other.Label + ")";
                var jump = WarnButton(WarnPill("Conflict", null), "Same key as " + string.Join(", ", entry.ConflictsWith.ToArray()) + ". Click to go to " + where + ".", delegate { RevealKeybind(other.Id); });
                System.Windows.Automation.AutomationProperties.SetName(jump, "Conflict with " + where);
                head.Children.Add(jump);
            } else if (!entry.IsModEnabled) {
                head.Children.Add(Pill("Mod off", Theme.TextDim, Theme.PanelRaised, "Mod is turned off"));
            } else if (!entry.IsFeatureEnabled) {
                head.Children.Add(Pill("Feature off", Theme.TextDim, Theme.PanelRaised, "Hotkey toggle is disabled in INI"));
            } else if (entry.Format == KeybindFormat.Gamepad) {
                head.Children.Add(Pill("Gamepad", Theme.TextDim, Theme.PanelRaised, "Controller shortcut"));
            }
            text.Children.Add(head);

            string techInfo = entry.IniDisplay + "  [" + entry.Section + "] " + entry.Key;
            card.ToolTip = techInfo + (string.IsNullOrWhiteSpace(entry.Help) ? "" : (" — " + entry.Help));
            string sub = conflict
                ? ("Same key as " + string.Join(", ", entry.ConflictsWith.ToArray()))
                : (entry.Help ?? "");
            if (!string.IsNullOrWhiteSpace(sub)) {
                text.Children.Add(new TextBlock {
                    Text = sub,
                    Foreground = Brush(Theme.TextDim),
                    FontSize = Theme.FontNote,
                    TextWrapping = TextWrapping.Wrap,
                    Margin = new Thickness(0, 2, 0, 0)
                });
            }
            row.Children.Add(text);
            var box = new Grid();
            box.Children.Add(card);
            keyRows[entry.Id ?? ""] = box;
            AddFlash(box, entry.Id ?? "", card.Margin);
            return box;
        }

    }
}
