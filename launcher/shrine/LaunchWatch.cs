using System;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using System.Windows.Threading;

namespace Shrine {
    // Last launch "what loaded / what didn't" line in the footer + the UI_CLICK activity lines. Reads files only (LaunchTracker).
    public sealed partial class Desktop {
        LaunchState lastLaunch;
        DispatcherTimer launchTimer;
        bool launchTickBusy;
        static Desktop clickOwner;
        static bool clickHandlerOn;

        void WireLaunchWatch() {
            var link = Find<StackPanel>("LastLaunchRow");
            if (link != null) link.MouseLeftButtonUp += delegate { Run(ShowLaunchDetails); };
            lastLaunch = LaunchTracker.Load(settingsPath);
            ShowLaunchLine();
            if (lastLaunch != null && (!LaunchTracker.Final(lastLaunch) || DateTime.UtcNow - lastLaunch.StartUtc() < LaunchTracker.CrashWatch || !lastLaunch.ResultLogged))
                StartLaunchTimer();
            clickOwner = this;
            if (!clickHandlerOn) {
                clickHandlerOn = true;
                EventManager.RegisterClassHandler(typeof(ButtonBase), ButtonBase.ClickEvent, new RoutedEventHandler(OnAnyButtonClick), true);
            }
        }

        // Every button / toggle click in every Mod Forge window -> one UI_CLICK line (rate-limited in ActivityLog).
        static void OnAnyButtonClick(object sender, RoutedEventArgs e) {
            try {
                var b = sender as ButtonBase;
                var owner = clickOwner;
                if (b == null || owner == null) return;
                string label = LabelOf(b.Content);
                string name = b.Name ?? "";
                var w = Window.GetWindow(b);
                string win = w == null ? "?" : w == owner.Window ? "main" : (w.Title ?? "dialog");
                var tb = b as ToggleButton;
                string state = tb != null && tb.IsChecked.HasValue ? (tb.IsChecked.Value ? " -> on" : " -> off") : "";
                string root = owner.library != null ? owner.library.Root : null;
                ActivityLog.Record(root, "UI_CLICK", win + ": " + (label.Length > 0 ? label : "(no label)") + (name.Length > 0 ? " [" + name + "]" : "") + state);
            } catch { }
        }

        static string LabelOf(object content) {
            if (content == null) return "";
            var s = content as string;
            if (s != null) return s.Trim();
            var t = content as TextBlock;
            if (t != null) return (t.Text ?? "").Trim();
            var p = content as Panel;
            if (p != null) return string.Join(" ", p.Children.OfType<object>().Select(LabelOf).Where(x => x.Length > 0).ToArray());
            var cc = content as ContentControl;
            if (cc != null) return LabelOf(cc.Content);
            return "";
        }

        // Play / Launch vanilla succeeded: remember the launch and start watching the logs.
        void OnGameLaunched(string method, bool vanilla) {
            try {
                string root = library != null ? library.Root : null;
                var enabled = library != null ? library.Read().Where(m => m.Enabled).Select(m => m.Name).ToList() : new System.Collections.Generic.List<string>();
                lastLaunch = LaunchTracker.Begin(settingsPath, root, method, vanilla, enabled, DateTime.UtcNow);
                ShowLaunchLine();
                StartLaunchTimer();
            } catch { }
        }

        void StartLaunchTimer() {
            if (launchTimer == null) {
                launchTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(3) };
                launchTimer.Tick += delegate { LaunchTick(); };
            }
            launchTimer.Start();
            LaunchTick();
        }

        void LaunchTick() {
            if (launchTickBusy || lastLaunch == null) return;
            string root = library != null ? library.Root : null;
            if (string.IsNullOrEmpty(root)) return;
            launchTickBusy = true;
            var s = lastLaunch;
            System.Threading.ThreadPool.QueueUserWorkItem(delegate {
                bool keep = true;
                try { keep = LaunchTracker.Tick(settingsPath, root, s, DateTime.UtcNow); } catch { }
                Window.Dispatcher.BeginInvoke(new Action(delegate {
                    launchTickBusy = false;
                    if (!keep && launchTimer != null) launchTimer.Stop();
                    ShowLaunchLine();
                }));
            });
        }

        void ShowLaunchLine() {
            var row = Find<StackPanel>("LastLaunchRow");
            var text = Find<TextBlock>("LastLaunchText");
            if (row == null || text == null) return;
            if (lastLaunch == null || string.IsNullOrEmpty(lastLaunch.Summary)) { row.Visibility = Visibility.Collapsed; return; }
            row.Visibility = Visibility.Visible;
            text.Text = LaunchTracker.Short(lastLaunch).Replace("Last launch: ", "");
            bool bad = lastLaunch.Failed.Count > 0 || lastLaunch.Crashes.Count > 0 || lastLaunch.Status == "no-loader-log" || lastLaunch.Status == "incomplete";
            text.Foreground = Brush(bad ? Theme.WarnTextLaunch : Theme.TextBar);
        }

        void ShowLaunchDetails() {
            if (lastLaunch == null) { Say("No launch from Mod Forge recorded yet."); return; }
            string root = library != null ? library.Root : null;
            if (!string.IsNullOrEmpty(root)) LaunchTracker.Evaluate(root, lastLaunch, DateTime.UtcNow);
            ActivityLog.Record(root, "LAUNCH_DETAILS_OPEN", lastLaunch.Summary);
            string body = lastLaunch.Summary + Environment.NewLine + Environment.NewLine + string.Join(Environment.NewLine, lastLaunch.Details.ToArray());
            var dlg = new Window {
                Title = "Last launch - what loaded", Owner = Window, WindowStartupLocation = WindowStartupLocation.CenterOwner,
                Width = 760, Height = 520, Background = Brush(Theme.Dialog), Foreground = Brush(Theme.Text)
            };
            var dock = new DockPanel { Margin = new Thickness(14) };
            var btns = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 10, 0, 0) };
            DockPanel.SetDock(btns, Dock.Bottom);
            var copy = new Button { Content = "Copy", Padding = new Thickness(12, 5, 12, 5), Margin = new Thickness(0, 0, 8, 0) };
            var close = new Button { Content = "Close", Padding = new Thickness(12, 5, 12, 5) };
            btns.Children.Add(copy);
            btns.Children.Add(close);
            dock.Children.Add(btns);
            var box = new TextBox {
                Text = ForgeScrub.Text(body), IsReadOnly = true, FontFamily = new FontFamily("Consolas"), FontSize = Theme.FontNote, TextWrapping = TextWrapping.NoWrap,
                VerticalScrollBarVisibility = ScrollBarVisibility.Auto, HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
                Background = Brush(Theme.Panel), Foreground = Brush(Theme.Text), BorderBrush = Brush(Theme.EdgeSoft)
            };
            dock.Children.Add(box);
            dlg.Content = dock;
            copy.Click += delegate { try { Clipboard.SetText(box.Text); } catch { } };
            close.Click += delegate { dlg.Close(); };
            dlg.ShowDialog();
        }
    }
}
