using System;
using System.Collections.Generic;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media.Animation;
using System.Windows.Threading;

namespace Shrine {
    // A click on a warning takes the player to the spot: right page, group open, row on screen and lit up for a moment.
    public sealed partial class Desktop {
        const double FlashHold = 2.6, FlashFade = 0.9;  // seconds

        readonly HashSet<string> flashing = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // mod files or hotkey ids
        DateTime flashUntil;
        readonly Dictionary<string, FrameworkElement> modRows = new Dictionary<string, FrameworkElement>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, FrameworkElement> keyRows = new Dictionary<string, FrameworkElement>(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<string> shownMods = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // passes the search and filter, even in a closed group
        readonly Dictionary<string, List<Button>> warnTags = new Dictionary<string, List<Button>>(StringComparer.OrdinalIgnoreCase);

        // The warning buttons drawn on a mod's line (by file) or on a group's line (by group key).
        internal List<Button> WarningsOn(string key) {
            List<Button> list;
            return warnTags.TryGetValue(key, out list) ? list : new List<Button>();
        }

        internal FrameworkElement ModRowOf(string file) { FrameworkElement row; return modRows.TryGetValue(file, out row) ? row : null; }
        internal FrameworkElement KeyRowOf(string id) { FrameworkElement row; return keyRows.TryGetValue(id, out row) ? row : null; }

        // A real button, so a press never starts a drag of the row under it, and Tab + Enter work.
        Button WarnButton(Border tag, string tip, Action go) {
            var button = new Button { Content = tag, Style = (Style)Window.Resources["WarnButton"], Margin = tag.Margin, VerticalAlignment = VerticalAlignment.Center };
            tag.Margin = new Thickness(0);
            tag.ToolTip = null;
            SetHelp(button, tip);
            System.Windows.Automation.AutomationProperties.SetHelpText(button, tip);
            button.Click += delegate(object sender, RoutedEventArgs e) { e.Handled = true; Run(go); };
            return button;
        }

        void RememberWarning(string key, Button button, string name) {
            System.Windows.Automation.AutomationProperties.SetName(button, name);
            List<Button> list;
            if (!warnTags.TryGetValue(key, out list)) warnTags[key] = list = new List<Button>();
            list.Add(button);
        }

        // Shows these mods in the list. The first one matters most when they do not all fit on the screen.
        void RevealMods(params string[] files) {
            if (library == null || files.Length == 0) return;
            ForgeAudio.Play(ForgeSound.Tab);
            if (activeTab != "mods") SwitchTab("mods");
            var search = Find<TextBox>("SearchBox");
            bool clearSearch = false;
            if (files.Any(f => !shownMods.Contains(f))) {  // hidden by the search or the filter: back to the whole list
                modsFilterMode = "all";
                modsCategory = null;
                viewForcesOpen = false;
                clearSearch = search.Text.Length > 0;
            }
            var byFile = currentMods.ToDictionary(m => m.Name, StringComparer.OrdinalIgnoreCase);
            foreach (var group in BuildGroups(Arrangement.Read(library.Root, currentMods), byFile, m => true, false))
                foreach (var mod in group.All.Where(m => files.Contains(m.Name, StringComparer.OrdinalIgnoreCase))) {
                    SetGroupOpen(group.Key, true);
                    closedSubgroups.Remove(mod.SubPackId ?? "");
                }
            Flash(files);
            if (clearSearch) search.Text = ""; else Refresh();  // clearing the search draws the list again
            ScrollToRows(Find<ScrollViewer>("LibraryScroll"), modRows, files);
        }

        void RevealDetails(string file) {
            openDetails.Add(file);
            RevealMods(file);
        }

        void RevealKeybind(string id) {
            ForgeAudio.Play(ForgeSound.Tab);
            capturingKeybind = null;
            Flash(new[] { id });
            Find<TextBox>("KeybindsSearchBox").Text = "";
            if (activeTab != "keybinds") SwitchTab("keybinds"); else RefreshKeybinds();
            ScrollToRows(Find<ScrollViewer>("KeybindsScroll"), keyRows, new[] { id });
        }

        void Flash(IEnumerable<string> keys) {
            flashing.Clear();
            foreach (string key in keys) flashing.Add(key);
            flashUntil = DateTime.UtcNow.AddSeconds(FlashHold);
        }

        // Called for every row drawn, so the light survives a redraw of the list.
        void AddFlash(Grid row, string key, Thickness margin) {
            double left = (flashUntil - DateTime.UtcNow).TotalSeconds;
            if (left <= 0 || !flashing.Contains(key)) return;
            var glow = new Border { BorderBrush = Brush(Theme.Accent), BorderThickness = new Thickness(1.5), Background = Brush(Theme.AccentGlow), CornerRadius = new CornerRadius(Theme.RadiusCard),
                Margin = margin, IsHitTestVisible = false, Tag = "flash" };
            row.Children.Add(glow);
            var fade = new DoubleAnimation(1, 0, TimeSpan.FromSeconds(FlashFade)) { BeginTime = TimeSpan.FromSeconds(left) };
            fade.Completed += delegate { row.Children.Remove(glow); };
            glow.BeginAnimation(UIElement.OpacityProperty, fade);
        }

        void ScrollToRows(ScrollViewer scroll, Dictionary<string, FrameworkElement> drawn, IList<string> keys) {
            Window.Dispatcher.BeginInvoke(DispatcherPriority.Loaded, new Action(delegate {
                Window.UpdateLayout();
                FrameworkElement main = null;
                double top = 0, bottom = 0;
                foreach (string key in keys) {
                    FrameworkElement row;
                    if (!drawn.TryGetValue(key, out row) || !row.IsDescendantOf(scroll)) continue;
                    double y = row.TransformToAncestor(scroll).Transform(new Point()).Y + scroll.VerticalOffset;
                    double from = main == null ? y : Math.Min(top, y), to = main == null ? y + row.ActualHeight : Math.Max(bottom, y + row.ActualHeight);
                    if (main != null && to - from > scroll.ViewportHeight) continue;  // no room for this one too
                    main = main ?? row;
                    top = from;
                    bottom = to;
                }
                if (main == null) return;
                if (top < scroll.VerticalOffset || bottom > scroll.VerticalOffset + scroll.ViewportHeight)
                    scroll.ScrollToVerticalOffset(Math.Max(0, top - Math.Max(0, (scroll.ViewportHeight - (bottom - top)) / 2)));
                // Redrawing the list dropped the keyboard focus with the clicked warning: go on from the row.
                if (!Window.IsActive) return;
                main.Focusable = true;
                main.FocusVisualStyle = (Style)Window.Resources["FocusRing"];
                Keyboard.Focus(main);
            }));
        }

        // Changes when a hotkey clash or a setting changed since the list was drawn, so its warnings are out of date.
        string drawnState;
        string WarningState() {
            return DiskSignature() + "|" + (keybindStore == null ? "" : string.Join(",", keybindStore.Entries.Where(k => k.ConflictGroup > 0).Select(k => k.Id + "=" + k.CanonicalKey).ToArray()));
        }
    }
}
