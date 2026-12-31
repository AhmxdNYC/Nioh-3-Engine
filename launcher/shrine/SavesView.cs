using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace Shrine {
    public sealed partial class Desktop {
        void WireSavesTab() {
            Find<Button>("TabSaves").Click += delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("saves"); };
            Find<Button>("SavesOpenFolderBtn").Click += delegate {
                string root = SaveSnapshotStore.DefaultSaveRoot();
                if (Directory.Exists(root)) {
                    Process.Start(new ProcessStartInfo("explorer.exe", "\"" + root + "\"") { UseShellExecute = true });
                } else {
                    Say("Nioh 3 save folder not found yet: " + root);
                }
            };
            Find<Button>("SavesRefreshBtn").Click += delegate {
                ForgeAudio.Play(ForgeSound.Tab);
                Run(RefreshSaves);
                Say("Refreshed Nioh 3 save slots and snapshots.");
            };
            Find<Button>("SavesOpenLibBtn").Click += delegate {
                string lib = SaveSnapshotStore.InGameLibraryRoot();
                if (Directory.Exists(lib)) {
                    Process.Start(new ProcessStartInfo("explorer.exe", "\"" + lib + "\"") { UseShellExecute = true });
                } else {
                    Say("In-game Save Manager library will appear after launching Nioh 3 with the Saves mod on.");
                }
            };
            Find<Button>("CreateSnapshotBtn").Click += delegate { Run(CreateSaveSnapshot); };
            Find<TextBox>("SnapshotLabelBox").KeyDown += delegate(object sender, System.Windows.Input.KeyEventArgs e) {
                if (e.Key == System.Windows.Input.Key.Enter) {
                    e.Handled = true;
                    Run(CreateSaveSnapshot);
                }
            };
        }

        public void RefreshSaves() {
            var liveRows = Find<StackPanel>("LiveSaveRows");
            var snapRows = Find<StackPanel>("SnapshotRows");
            var libRows = Find<StackPanel>("InGameSaveLibRows");
            liveRows.Children.Clear();
            snapRows.Children.Clear();
            libRows.Children.Clear();

            bool running = LiveBridge.IsGameRunning();
            var live = SaveSnapshotStore.InspectLiveSaves();
            Find<Button>("CreateSnapshotBtn").IsEnabled = live.Exists;
            Find<Button>("SavesOpenFolderBtn").IsEnabled = live.Exists;

            var statusPill = Find<Border>("SavesGameStatusPill");
            var statusText = Find<TextBlock>("SavesGameStatusText");
            if (running) {
                statusPill.Background = Brush(Theme.EdgeFaint);
                statusPill.BorderBrush = Brush(Theme.EdgeFaint);
                statusText.Foreground = Brush(Theme.WarnText);
                statusText.Text = "Nioh 3 running · Restore locked (backup OK)";
            } else {
                statusPill.Background = Brush(Theme.OkBg);
                statusPill.BorderBrush = Brush(Theme.OkEdge);
                statusText.Foreground = Brush(Theme.OkText);
                statusText.Text = "Nioh 3 closed · Safe to backup & restore";
            }

            Find<TextBlock>("SavesRootPathText").Text = live.Exists
                ? live.SaveRoot + "  ·  " + live.TotalFiles + " files  ·  " + SaveSnapshotStore.FormatKb(live.TotalBytes)
                : "Nioh 3 save folder not found yet (" + live.SaveRoot + ").";

            if (!live.Exists || live.Slots.Count == 0) {
                liveRows.Children.Add(new TextBlock {
                    Text = "No Nioh 3 save slots found yet. Launch Nioh 3 once to create a save.",
                    Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, Margin = new Thickness(2, 4, 2, 2)
                });
            } else {
                foreach (var slot in live.Slots) {
                    liveRows.Children.Add(BuildLiveSaveSlotRow(slot));
                }
            }

            Find<TextBlock>("SnapshotPathText").Text = "Backups stored in " + SaveSnapshotStore.SnapshotRoot()
                + " · Restoring always takes an automatic safety backup first.";
            var snaps = SaveSnapshotStore.List();
            if (snaps.Count == 0) {
                snapRows.Children.Add(new TextBlock {
                    Text = "No named snapshots yet. Type a label (e.g. Pre-DLC2, Before Respec) and click Take snapshot.",
                    Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, Margin = new Thickness(2, 4, 2, 2)
                });
            } else {
                foreach (var snap in snaps) {
                    snapRows.Children.Add(BuildSnapshotRow(snap, running));
                }
            }

            var libSlots = SaveSnapshotStore.ListInGameLibrarySlots();
            Find<Button>("SavesOpenLibBtn").IsEnabled = Directory.Exists(SaveSnapshotStore.InGameLibraryRoot());
            if (libSlots.Count == 0) {
                libRows.Children.Add(new TextBlock {
                    Text = "No in-game Save Manager slots yet (" + SaveSnapshotStore.InGameLibraryRoot() + "). Slots created in-game under Mod Menu -> Save files appear here automatically.",
                    Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(2, 4, 2, 2)
                });
            } else {
                foreach (var slot in libSlots) {
                    libRows.Children.Add(BuildInGameLibrarySlotRow(slot, running));
                }
            }
        }

        FrameworkElement BuildLiveSaveSlotRow(LiveSaveSlotInfo slot) {
            var row = new DockPanel { LastChildFill = true };

            var right = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0, 0, 0) };
            DockPanel.SetDock(right, Dock.Right);
            right.Children.Add(new TextBlock {
                Text = SaveSnapshotStore.FormatKb(slot.TotalBytes),
                Foreground = Brush(Theme.TextDim), FontFamily = new FontFamily("Consolas"), FontSize = Theme.FontNote, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 10, 0)
            });
            var openBtn = new Button { Content = "Open", Padding = new Thickness(9, 4, 9, 4), FontSize = Theme.FontSmall };
            string capPath = slot.FolderPath;
            openBtn.Click += delegate {
                if (Directory.Exists(capPath))
                    Process.Start(new ProcessStartInfo("explorer.exe", "\"" + capPath + "\"") { UseShellExecute = true });
            };
            right.Children.Add(openBtn);
            row.Children.Add(right);

            var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
            var titleLine = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            string prettySlot = FormatLiveSlotLabel(slot.SlotName);
            titleLine.Children.Add(new TextBlock {
                Text = prettySlot,
                Foreground = Brush(slot.IsSystemOrAuto ? Theme.TextMuted : Theme.Text),
                FontSize = Theme.FontLabel,
                FontWeight = slot.IsSystemOrAuto ? FontWeights.Normal : FontWeights.SemiBold
            });
            if (!string.IsNullOrEmpty(slot.SteamId) && !string.Equals(slot.SteamId, slot.SlotName, StringComparison.OrdinalIgnoreCase)) {
                titleLine.Children.Add(Pill("ID " + slot.SteamId, Theme.TextDim, Theme.PanelRaised, "Steam account folder"));
            }
            text.Children.Add(titleLine);
            string ts = slot.LastWriteLocal > DateTime.MinValue ? slot.LastWriteLocal.ToString("yyyy-MM-dd HH:mm") : "unknown time";
            text.Children.Add(new TextBlock {
                Text = slot.SlotName + "  ·  " + slot.FileCount + (slot.FileCount == 1 ? " file" : " files") + "  ·  Updated " + ts,
                Foreground = Brush(Theme.TextDim), FontSize = Theme.FontSmall, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brushes.Transparent,
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(2, 9, 2, 9),
                Margin = new Thickness(0)
            };
        }

        static string FormatLiveSlotLabel(string slotName) {
            if (string.IsNullOrEmpty(slotName)) return "Save Slot";
            if (slotName.Equals("SYSTEMSAVEDATA00", StringComparison.OrdinalIgnoreCase)) return "System Settings Save";
            if (slotName.StartsWith("RECENT_BACKUP_", StringComparison.OrdinalIgnoreCase)) return "Game Auto-Backup (" + slotName.Substring(14) + ")";
            if (slotName.StartsWith("SAVEDATA", StringComparison.OrdinalIgnoreCase) && slotName.Length >= 10) {
                int idx;
                if (int.TryParse(slotName.Substring(8), out idx))
                    return "Character Save Slot " + (idx + 1);
            }
            return slotName;
        }

        FrameworkElement BuildSnapshotRow(SaveSnapshot snap, bool gameRunning) {
            var row = new DockPanel { LastChildFill = true };

            var actions = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0, 0, 0) };
            DockPanel.SetDock(actions, Dock.Right);

            var captured = snap;
            var restoreBtn = new Button {
                Content = "Restore",
                Padding = new Thickness(11, 4, 11, 4),
                FontSize = Theme.FontNote,
                IsEnabled = !gameRunning,
                BorderBrush = Brush(gameRunning ? Theme.EdgeFaint : Theme.EdgeStrong),
                Foreground = Brush(gameRunning ? Theme.TextFaint : Theme.Text),
                Margin = new Thickness(0, 0, 6, 0),
                ToolTip = gameRunning
                    ? "Close Nioh 3 before restoring saves"
                    : "Restore this snapshot into Nioh 3's Savedata folder (takes an automatic safety backup first)"
            };
            restoreBtn.Click += delegate {
                if (!ShowDarkConfirmDialog(
                    "Restore save snapshot",
                    "Restore save snapshot \"" + captured.Label + "\"?\n\nYour current live Nioh 3 saves will be backed up automatically first before restoring.",
                    "Restore",
                    false)) return;
                Run(delegate {
                    var res = SaveSnapshotStore.Restore(captured);
                    ForgeAudio.Play(ForgeSound.ToggleOn);
                    ActivityLog.Record(library != null ? library.Root : null, "SNAPSHOT_RESTORE", res.Message);
                    RefreshSaves();
                    Say(res.Message);
                });
            };
            actions.Children.Add(restoreBtn);

            var zipBtn = new Button {
                Content = "Export .zip",
                Padding = new Thickness(9, 4, 9, 4),
                FontSize = Theme.FontSmall,
                Margin = new Thickness(0, 0, 6, 0),
                ToolTip = "Export this save snapshot as a portable .zip archive"
            };
            zipBtn.Click += delegate {
                var dlg = new Microsoft.Win32.SaveFileDialog {
                    Title = "Export Save Snapshot",
                    Filter = "ZIP archive (*.zip)|*.zip",
                    FileName = captured.Id + ".zip"
                };
                if (dlg.ShowDialog(Window) == true) {
                    Run(delegate {
                        SaveSnapshotStore.ExportZip(captured, dlg.FileName);
                        ForgeAudio.Play(ForgeSound.ToggleOn);
                        Say("Exported save snapshot to " + Path.GetFileName(dlg.FileName) + ".");
                    });
                }
            };
            actions.Children.Add(zipBtn);

            var openBtn = new Button {
                Content = "Open",
                Padding = new Thickness(8, 4, 8, 4),
                FontSize = Theme.FontSmall,
                Margin = new Thickness(0, 0, 6, 0)
            };
            openBtn.Click += delegate {
                if (Directory.Exists(captured.FolderPath))
                    Process.Start(new ProcessStartInfo("explorer.exe", "\"" + captured.FolderPath + "\"") { UseShellExecute = true });
            };
            actions.Children.Add(openBtn);

            var delBtn = new Button {
                Content = "\u2715",
                Width = 30,
                Padding = new Thickness(0, 4, 0, 4),
                FontSize = Theme.FontSmall,
                Foreground = Brush(Theme.TextDim),
                BorderBrush = Brush(Theme.EdgeSoft),
                Background = Brush(Theme.Panel),
                ToolTip = "Delete this snapshot backup (does not touch your live game saves)"
            };
            delBtn.Click += delegate {
                if (!ShowDarkConfirmDialog(
                    "Delete backup snapshot",
                    "Delete backup snapshot \"" + captured.Label + "\"?\n\nYour live Nioh 3 saves are not affected.",
                    "Delete",
                    true)) return;
                Run(delegate {
                    SaveSnapshotStore.Delete(captured);
                    ForgeAudio.Play(ForgeSound.ToggleOff);
                    ActivityLog.Record(library != null ? library.Root : null, "SNAPSHOT_DELETE", captured.Id);
                    RefreshSaves();
                    Say("Deleted backup snapshot \"" + captured.Label + "\".");
                });
            };
            actions.Children.Add(delBtn);
            row.Children.Add(actions);

            var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
            text.Children.Add(new TextBlock { Text = snap.Label, Foreground = Brush(Theme.Text), FontSize = Theme.FontLabel, FontWeight = FontWeights.SemiBold });
            text.Children.Add(new TextBlock {
                Text = snap.CreatedUtc + " UTC  ·  " + snap.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(snap.TotalBytes),
                Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brushes.Transparent,
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(2, 9, 2, 9),
                Margin = new Thickness(0)
            };
        }

        FrameworkElement BuildInGameLibrarySlotRow(InGameLibrarySlot slot, bool gameRunning) {
            var row = new DockPanel { LastChildFill = true };

            var actions = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(8, 0, 0, 0) };
            DockPanel.SetDock(actions, Dock.Right);
            var capSlot = slot;
            var switchBtn = new Button {
                Content = "Switch to slot",
                Padding = new Thickness(11, 4, 11, 4),
                FontSize = Theme.FontNote,
                IsEnabled = !gameRunning,
                BorderBrush = Brush(gameRunning ? Theme.EdgeFaint : Theme.EdgeStrong),
                Foreground = Brush(gameRunning ? Theme.TextFaint : Theme.Text),
                ToolTip = gameRunning
                    ? "Close Nioh 3 before switching save slots from Mod Forge (or switch live at the title screen in-game)"
                    : "Load this in-game library slot into Nioh 3's Savedata folder (takes an automatic safety backup first)"
            };
            switchBtn.Click += delegate {
                if (!ShowDarkConfirmDialog(
                    "Switch save slot",
                    "Switch live Nioh 3 saves to library slot \"" + capSlot.Name + "\"?\n\nYour current live saves will be backed up automatically first.",
                    "Switch slot",
                    false)) return;
                Run(delegate {
                    var res = SaveSnapshotStore.RestoreInGameLibrarySlot(capSlot);
                    ForgeAudio.Play(ForgeSound.ToggleOn);
                    ActivityLog.Record(library != null ? library.Root : null, "SAVELIB_SWITCH", res.Message);
                    RefreshSaves();
                    Say(res.Message);
                });
            };
            actions.Children.Add(switchBtn);
            row.Children.Add(actions);

            var text = new StackPanel { VerticalAlignment = VerticalAlignment.Center };
            var head = new WrapPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            head.Children.Add(new TextBlock { Text = slot.Name, Foreground = Brush(Theme.Text), FontSize = Theme.FontLabel, FontWeight = FontWeights.SemiBold });
            if (slot.IsActive) {
                var actP = Pill("Active", Theme.OkText, Theme.OkBg, "Currently active in-game Save Manager slot");
                actP.BorderBrush = Brush(Theme.OkEdge);
                head.Children.Add(actP);
            }
            text.Children.Add(head);
            string ts = slot.LastWriteLocal > DateTime.MinValue ? slot.LastWriteLocal.ToString("yyyy-MM-dd HH:mm") : "unknown";
            text.Children.Add(new TextBlock {
                Text = slot.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(slot.TotalBytes) + "  ·  " + ts,
                Foreground = Brush(Theme.TextDim), FontSize = Theme.FontNote, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brushes.Transparent,
                BorderBrush = Brush(Theme.EdgeFaint),
                BorderThickness = new Thickness(0, 1, 0, 0),
                Padding = new Thickness(2, 9, 2, 9),
                Margin = new Thickness(0)
            };
        }

        bool ShowDarkConfirmDialog(string title, string message, string confirmLabel, bool destructive) {
            bool accepted = false;
            var dlg = new Window {
                Title = title,
                Width = 440,
                SizeToContent = SizeToContent.Height,
                WindowStartupLocation = WindowStartupLocation.CenterOwner,
                Owner = Window,
                ResizeMode = ResizeMode.NoResize,
                Background = Brush(Theme.PanelDeep),
                Foreground = Brush(Theme.Text),
                ShowInTaskbar = false
            };
            var root = new StackPanel { Margin = new Thickness(20, 18, 20, 18) };
            root.Children.Add(new TextBlock {
                Text = title,
                Foreground = Brush(Theme.Text),
                FontSize = Theme.FontFooter,
                FontWeight = FontWeights.SemiBold,
                Margin = new Thickness(0, 0, 0, 8)
            });
            root.Children.Add(new TextBlock {
                Text = message,
                Foreground = Brush(Theme.TextBody),
                FontSize = Theme.FontControl,
                TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 16)
            });
            var btns = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
            var cancelBtn = new Button {
                Content = "Cancel",
                Padding = new Thickness(14, 6, 14, 6),
                Margin = new Thickness(0, 0, 8, 0),
                Background = Brush(Theme.PanelRaised),
                BorderBrush = Brush(Theme.Edge),
                Foreground = Brush(Theme.Text),
                IsCancel = true
            };
            cancelBtn.Click += delegate { dlg.Close(); };
            var okBtn = new Button {
                Content = confirmLabel,
                Padding = new Thickness(16, 6, 16, 6),
                Background = Brush(destructive ? Theme.ErrorBgConfirm : Theme.AccentButtonBg),
                BorderBrush = Brush(destructive ? Theme.ErrorEdgeConfirm : Theme.Accent),
                Foreground = Brush(destructive ? Theme.ErrorTextConfirm : Theme.Text),
                FontWeight = FontWeights.SemiBold,
                IsDefault = true
            };
            okBtn.Click += delegate { accepted = true; dlg.Close(); };
            btns.Children.Add(cancelBtn);
            btns.Children.Add(okBtn);
            root.Children.Add(btns);
            dlg.Content = root;
            dlg.ShowDialog();
            return accepted;
        }

        void CreateSaveSnapshot() {
            var box = Find<TextBox>("SnapshotLabelBox");
            var res = SaveSnapshotStore.Create(box.Text);
            ForgeAudio.Play(ForgeSound.ToggleOn);
            ActivityLog.Record(library != null ? library.Root : null, "SNAPSHOT_CREATE", res.Message);
            box.Clear();
            RefreshSaves();
            Say(res.Message);
        }
    }
}
