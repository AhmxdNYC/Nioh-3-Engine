using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;

namespace Shrine {
    // The WPF windows of LaunchGuard (UpdateCheck.cs): the update prompt before or after the game starts, and its warning box.
    static class UpdatePrompt {
        public static void Install() {
            LaunchGuard.AskUpdate = Ask;
            LaunchGuard.Warn = delegate(string text) { MessageBox.Show(text, "Nioh 3 Mod Forge", MessageBoxButton.OK, MessageBoxImage.Warning); };
        }

        static string Ask(DualUpdateStatus dual, bool postLaunchPrompt) {
            string result = "launch";
            // One Application per process: "Open Mod Forge" goes on in this one (Program.cs), so closing the prompt must not end it.
            if (Application.Current == null) new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
            var bg = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Ink));
            var panel = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.PanelDeep));
            var gold = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Accent));
            var border = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Edge));
            var fg = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Text));
            var muted = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.TextMuted));
            var btnBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.PanelRaised));
            var primaryBg = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Accent));
            var darkInk = new SolidColorBrush((Color)ColorConverter.ConvertFromString(Theme.Ink));

            var win = new Window {
                Title = "Nioh 3 Mod Forge — Update Available",
                Width = 490, SizeToContent = SizeToContent.Height,
                WindowStartupLocation = WindowStartupLocation.CenterScreen,
                ResizeMode = ResizeMode.NoResize,
                Background = bg, Foreground = fg, Topmost = true
            };

            var stack = new StackPanel { Margin = new Thickness(20) };
            stack.Children.Add(new TextBlock {
                Text = "NIOH 3 MOD FORGE · UPDATE READY", Foreground = gold,
                FontSize = Theme.FontTiny, FontWeight = FontWeights.Bold, Margin = new Thickness(0, 0, 0, 6)
            });

            var lines = new List<string>();
            if (dual.ModUpdate != null && dual.ModUpdate.UpdateAvailable)
                lines.Add("• Mod Suite (Engine Fix): v" + dual.ModUpdate.InstalledVersion + " → v" + dual.ModUpdate.LatestVersion);
            if (dual.ForgeUpdate != null && dual.ForgeUpdate.UpdateAvailable)
                lines.Add("• Nioh 3 Mod Forge: v" + dual.ForgeUpdate.InstalledVersion + " → v" + dual.ForgeUpdate.LatestVersion);
            stack.Children.Add(new TextBlock {
                Text = string.Join("\n", lines.ToArray()), Foreground = fg,
                FontSize = Theme.FontBase, FontWeight = FontWeights.SemiBold, TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 0, 0, 8)
            });

            var notes = (dual.ModUpdate != null && dual.ModUpdate.Highlights.Count > 0) ? dual.ModUpdate.Highlights
                : (dual.ForgeUpdate != null ? dual.ForgeUpdate.Highlights : new List<string>());
            if (notes.Count > 0) {
                var noteBox = new Border {
                    Background = panel, BorderBrush = border, BorderThickness = new Thickness(1),
                    CornerRadius = new CornerRadius(Theme.RadiusChip), Padding = new Thickness(10, 8, 10, 8),
                    Margin = new Thickness(0, 0, 0, 14)
                };
                noteBox.Child = new TextBlock {
                    Text = string.Join("\n", notes.Take(4).Select(n => "– " + n).ToArray()),
                    Foreground = muted, FontSize = Theme.FontNote, TextWrapping = TextWrapping.Wrap
                };
                stack.Children.Add(noteBox);
            }

            var btnRow = new StackPanel {
                Orientation = Orientation.Horizontal,
                HorizontalAlignment = HorizontalAlignment.Right,
                Margin = new Thickness(0, 6, 0, 0)
            };

            Func<string, bool, string, Button> mkBtn = (label, primary, tag) => {
                var b = new Button {
                    Content = label, Padding = new Thickness(12, 7, 12, 7),
                    Margin = new Thickness(6, 0, 0, 0),
                    Background = primary ? primaryBg : btnBg,
                    Foreground = primary ? darkInk : fg,
                    BorderBrush = primary ? gold : border,
                    FontWeight = primary ? FontWeights.Bold : FontWeights.Normal,
                    Cursor = Cursors.Hand
                };
                b.Click += delegate { result = tag; win.Close(); };
                return b;
            };

            if (postLaunchPrompt) {
                btnRow.Children.Add(mkBtn("Dismiss", false, "launch"));
                btnRow.Children.Add(mkBtn("Open Mod Forge", false, "open"));
                btnRow.Children.Add(mkBtn("Update After Exit", false, "after-exit"));
                btnRow.Children.Add(mkBtn("Update & Relaunch", true, "update"));
            } else {
                btnRow.Children.Add(mkBtn("Open Mod Forge", false, "open"));
                btnRow.Children.Add(mkBtn("Launch Now", false, "launch"));
                btnRow.Children.Add(mkBtn("Update & Launch", true, "update"));
            }
            stack.Children.Add(btnRow);
            win.Content = stack;
            win.ShowDialog();
            return result;
        }
    }
}
