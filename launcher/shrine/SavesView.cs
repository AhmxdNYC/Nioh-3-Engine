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
                    Say("In-game Save Manager library will appear after launching Nioh 3 with Engine Fix.");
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
                statusPill.Background = Brush("#211B14");
                statusPill.BorderBrush = Brush("#4F3D23");
                statusText.Foreground = Brush("#E5B567");
                statusText.Text = "Nioh 3 running · Restore locked (backup OK)";
            } else {
                statusPill.Background = Brush("#18241E");
                statusPill.BorderBrush = Brush("#2D4A3B");
                statusText.Foreground = Brush("#8AD9B0");
                statusText.Text = "Nioh 3 closed · Safe to backup & restore";
            }

            Find<TextBlock>("SavesRootPathText").Text = live.Exists
                ? live.SaveRoot + "  ·  " + live.TotalFiles + " files  ·  " + SaveSnapshotStore.FormatKb(live.TotalBytes)
                : "Nioh 3 save folder not found yet (" + live.SaveRoot + ").";

            if (!live.Exists || live.Slots.Count == 0) {
                liveRows.Children.Add(new TextBlock {
                    Text = "No Nioh 3 save slots found yet. Launch Nioh 3 once to create a save.",
                    Foreground = Brush("#8A847A"), FontSize = 12, Margin = new Thickness(2, 4, 2, 2)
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
                    Foreground = Brush("#8A847A"), FontSize = 12, Margin = new Thickness(2, 4, 2, 2)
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
                    Foreground = Brush("#8A847A"), FontSize = 12, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(2, 4, 2, 2)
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
                Foreground = Brush("#8A847A"), FontFamily = new FontFamily("Consolas"), FontSize = 12, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 10, 0)
            });
            var openBtn = new Button { Content = "Open", Padding = new Thickness(9, 4, 9, 4), FontSize = 11.5 };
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
                Foreground = Brush(slot.IsSystemOrAuto ? "#AAA398" : "#EFE9DE"),
                FontSize = 13.5,
                FontWeight = slot.IsSystemOrAuto ? FontWeights.Normal : FontWeights.SemiBold
            });
            if (!string.IsNullOrEmpty(slot.SteamId) && !string.Equals(slot.SteamId, slot.SlotName, StringComparison.OrdinalIgnoreCase)) {
                titleLine.Children.Add(Pill("ID " + slot.SteamId, "#8A847A", "#24221F", "Steam account folder"));
            }
            text.Children.Add(titleLine);
            string ts = slot.LastWriteLocal > DateTime.MinValue ? slot.LastWriteLocal.ToString("yyyy-MM-dd HH:mm") : "unknown time";
            text.Children.Add(new TextBlock {
                Text = slot.SlotName + "  ·  " + slot.FileCount + (slot.FileCount == 1 ? " file" : " files") + "  ·  Updated " + ts,
                Foreground = Brush("#8A847A"), FontSize = 11.5, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brush("#1C1A18"),
                BorderBrush = Brush("#2A2723"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 8, 12, 8),
                Margin = new Thickness(0, 0, 0, 6)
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
                FontSize = 12,
                IsEnabled = !gameRunning,
                BorderBrush = Brush(gameRunning ? "#2A2723" : "#3E3A34"),
                Foreground = Brush(gameRunning ? "#6E6A63" : "#EFE9DE"),
                Margin = new Thickness(0, 0, 6, 0),
                ToolTip = gameRunning
                    ? "Close Nioh 3 before restoring saves"
                    : "Restore this snapshot into Nioh 3's Savedata folder (takes an automatic safety backup first)"
            };
            restoreBtn.Click += delegate {
                var confirm = MessageBox.Show(
                    Window,
                    "Restore save snapshot \"" + captured.Label + "\"?\n\nYour current live Nioh 3 saves will be backed up automatically first before restoring.",
                    "Restore Save Snapshot",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Question);
                if (confirm != MessageBoxResult.Yes) return;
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
                FontSize = 11.5,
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
                FontSize = 11.5,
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
                FontSize = 11.5,
                Foreground = Brush("#8A847A"),
                BorderBrush = Brush("#302D28"),
                Background = Brush("#1C1A18"),
                ToolTip = "Delete this snapshot backup (does not touch your live game saves)"
            };
            delBtn.Click += delegate {
                var confirm = MessageBox.Show(
                    Window,
                    "Delete backup snapshot \"" + captured.Label + "\"?\n\nYour live Nioh 3 saves are NOT affected.",
                    "Delete Snapshot",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Warning);
                if (confirm != MessageBoxResult.Yes) return;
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
            text.Children.Add(new TextBlock { Text = snap.Label, Foreground = Brush("#EFE9DE"), FontSize = 13.5, FontWeight = FontWeights.SemiBold });
            text.Children.Add(new TextBlock {
                Text = snap.CreatedUtc + " UTC  ·  " + snap.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(snap.TotalBytes),
                Foreground = Brush("#8A847A"), FontSize = 12, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brush("#1C1A18"),
                BorderBrush = Brush("#2A2723"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 9, 12, 9),
                Margin = new Thickness(0, 0, 0, 6)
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
                FontSize = 12,
                IsEnabled = !gameRunning,
                BorderBrush = Brush(gameRunning ? "#2A2723" : "#3E3A34"),
                Foreground = Brush(gameRunning ? "#6E6A63" : "#EFE9DE"),
                ToolTip = gameRunning
                    ? "Close Nioh 3 before switching save slots from Mod Forge (or switch live at the title screen in-game)"
                    : "Load this in-game library slot into Nioh 3's Savedata folder (takes an automatic safety backup first)"
            };
            switchBtn.Click += delegate {
                var confirm = MessageBox.Show(
                    Window,
                    "Switch live Nioh 3 saves to library slot \"" + capSlot.Name + "\"?\n\nYour current live saves will be backed up automatically first.",
                    "Switch Save Slot",
                    MessageBoxButton.YesNo,
                    MessageBoxImage.Question);
                if (confirm != MessageBoxResult.Yes) return;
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
            head.Children.Add(new TextBlock { Text = slot.Name, Foreground = Brush("#EFE9DE"), FontSize = 13.5, FontWeight = FontWeights.SemiBold });
            if (slot.IsActive) {
                var actP = Pill("Active", "#8AD9B0", "#18241E", "Currently active in-game Save Manager slot");
                actP.BorderBrush = Brush("#2D4A3B");
                head.Children.Add(actP);
            }
            text.Children.Add(head);
            string ts = slot.LastWriteLocal > DateTime.MinValue ? slot.LastWriteLocal.ToString("yyyy-MM-dd HH:mm") : "unknown";
            text.Children.Add(new TextBlock {
                Text = slot.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(slot.TotalBytes) + "  ·  " + ts,
                Foreground = Brush("#8A847A"), FontSize = 12, Margin = new Thickness(0, 2, 0, 0)
            });
            row.Children.Add(text);
            return new Border {
                Child = row,
                Background = Brush("#1C1A18"),
                BorderBrush = Brush("#2A2723"),
                BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(8),
                Padding = new Thickness(12, 9, 12, 9),
                Margin = new Thickness(0, 0, 0, 6)
            };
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
