using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

namespace Shrine {
    // The mods page: sidebar lists, collapsible groups, one line per mod, and the three-dot menus.
    public sealed partial class Desktop {
        const double NameX = 131, TreeX = 87;  // where names start, and the line that ties mods to their group

        string modsCategory;           // the category picked in the sidebar; null = every mod
        bool viewForcesOpen;           // a search or a filtered list opens its groups by itself
        bool categoriesOpen;
        readonly HashSet<string> closedInView = new HashSet<string>(StringComparer.OrdinalIgnoreCase);   // closed again by hand in such a list
        readonly HashSet<string> closedSubgroups = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<string> openDetails = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly List<string> shownGroups = new List<string>();
        readonly Dictionary<string, TextBlock> rowTitles = new Dictionary<string, TextBlock>(StringComparer.OrdinalIgnoreCase);
        Dictionary<string, List<Problem>> problems = new Dictionary<string, List<Problem>>(StringComparer.OrdinalIgnoreCase);

        // Something about a mod the player should look at. Go takes the player to where it is fixed; every kind has one.
        sealed class Problem { public string Text, Tip; public Action Go; }

        sealed class ModGroup {
            public string Key, Name, Icon, Category, PackId;
            public List<KeyValuePair<Mod, string>> Mods = new List<KeyValuePair<Mod, string>>();  // mod, the category it is filed in
            public List<Mod> All = new List<Mod>();  // also the ones a search or filter hides
        }

        // ---- which list is on screen

        public void SetModsFilter(string mode) {
            modsFilterMode = string.IsNullOrEmpty(mode) ? "all" : mode.ToLowerInvariant();
            modsCategory = null;
            closedInView.Clear();
            ForgeAudio.Play(ForgeSound.Tab);
            Run(Refresh);
        }

        public void SetModsCategory(string name) {
            modsFilterMode = "all";
            modsCategory = name;
            closedInView.Clear();
            ForgeAudio.Play(ForgeSound.Tab);
            Run(Refresh);
        }

        void StyleFilterBtn(Button btn, bool active) {
            btn.BorderThickness = new Thickness(0);
            btn.Foreground = Brush(active ? Theme.Text : Theme.TextDim);
            btn.Background = Brush(active ? Theme.EdgeSoft : Theme.Clear);
            btn.FontWeight = active ? FontWeights.SemiBold : FontWeights.Normal;
        }

        public void ShowCategories(bool open) {
            categoriesOpen = open;
            Find<StackPanel>("CategoriesBody").Visibility = open ? Visibility.Visible : Visibility.Collapsed;
            Find<System.Windows.Shapes.Path>("CategoriesArrow").RenderTransform = new RotateTransform(open ? 90 : 0);
        }

        bool GroupOpen(string key) { return viewForcesOpen ? !closedInView.Contains(key) : expandedPacks.Contains(key); }

        void SetGroupOpen(string key, bool open) {
            if (viewForcesOpen) { if (open) closedInView.Remove(key); else closedInView.Add(key); }
            else if (open) expandedPacks.Add(key);
            else expandedPacks.Remove(key);
        }

        void FlipGroup(string key) {
            SetGroupOpen(key, !GroupOpen(key));
            ForgeAudio.Play(ForgeSound.Tab);
            Run(Refresh);
        }

        public void OpenGroup(string key) { SetGroupOpen(key, true); Run(Refresh); }

        // Expand all / Collapse all
        public void SetAllGroupsOpen(bool open) {
            foreach (string key in shownGroups) SetGroupOpen(key, open);
            Run(Refresh);
        }

        public void ShowModDetails(string file, bool open) {
            if (open) openDetails.Add(file); else openDetails.Remove(file);
            Run(Refresh);
        }

        // ---- the list

        void RenderMods(List<Mod> mods, List<Category> groups, string query, bool searching, Func<Mod, bool> passes) {
            var byFile = mods.ToDictionary(mod => mod.Name, StringComparer.OrdinalIgnoreCase);
            if (modsCategory != null && !groups.Any(g => g.Name.Equals(modsCategory, StringComparison.OrdinalIgnoreCase))) modsCategory = null;
            viewForcesOpen = searching || modsFilterMode != "all" || modsCategory != null;
            shownGroups.Clear();
            rowTitles.Clear();
            modRows.Clear();
            warnTags.Clear();
            shownMods.Clear();
            RenderCategoryNav(groups, byFile);

            foreach (var group in BuildGroups(groups, byFile, mod => names.Matches(mod.Name, query, mod.DisplayName) && passes(mod), searching || modsFilterMode != "all")) {
                shownGroups.Add(group.Key);
                foreach (var entry in group.Mods) shownMods.Add(entry.Key.Name);
                bool open = GroupOpen(group.Key) && SubGroups(group).Count > 0;
                var head = GroupRow(group, open);
                rows.Children.Add(group.PackId != null && group.All.Count > 0
                    ? DropTarget(head, group.Category, group.All[0].Name, group.PackId, true)
                    : DropTarget(head, group.Category, null, null, false));
                if (!open) continue;
                var parts = SubGroups(group);
                for (int p = 0; p < parts.Count; p++) {
                    string sub = parts[p].Key;
                    bool lastPart = p == parts.Count - 1;
                    bool shut = sub.Length > 0 && closedSubgroups.Contains(sub);
                    if (sub.Length > 0) rows.Children.Add(SubGroupRow(sub, parts[p].Value, shut, lastPart && shut));
                    if (shut) continue;
                    if (parts[p].Value.Count == 0) rows.Children.Add(EmptyPart(OutfitOrigin.EmptyText(sub), lastPart));
                    for (int i = 0; i < parts[p].Value.Count; i++) {
                        var entry = parts[p].Value[i];
                        rows.Children.Add(ModRow(entry.Key, entry.Value, group.PackId, lastPart && i == parts[p].Value.Count - 1));
                    }
                }
            }

            bool allOpen = shownGroups.Count > 0 && shownGroups.All(GroupOpen);
            Find<TextBlock>("ExpandAllText").Text = allOpen ? "Collapse all" : "Expand all";
            Find<Button>("ExpandAll").IsEnabled = shownGroups.Count > 0;
            // The drop box sits under the closed list. With a group open the space is for its mods; dropping works anywhere.
            Find<Grid>("DropArea").Visibility = !viewForcesOpen && !shownGroups.Any(key => GroupOpen(key) && !(key == OutfitsKey && noOutfits)) ? Visibility.Visible : Visibility.Collapsed;
        }

        // Packs are groups of their own. Mods without a pack go under their category; the built-in loose ones share "Other mods".
        List<ModGroup> BuildGroups(List<Category> groups, Dictionary<string, Mod> byFile, Func<Mod, bool> shown, bool hideEmpty) {
            var list = new List<ModGroup>();
            var other = new ModGroup { Key = Arrangement.Ungrouped, Name = "Other mods", Icon = "Box", Category = Arrangement.Ungrouped };
            string outfits = OutfitsKey;
            foreach (var category in groups) {
                if (modsCategory != null && !category.Name.Equals(modsCategory, StringComparison.OrdinalIgnoreCase)) continue;
                var here = category.Mods.Where(byFile.ContainsKey).Select(file => byFile[file]).ToList();
                var packSizes = here.Where(m => !string.IsNullOrEmpty(m.PackId)).GroupBy(m => m.PackId, StringComparer.OrdinalIgnoreCase)
                    .ToDictionary(g => g.Key, g => g.Count(), StringComparer.OrdinalIgnoreCase);
                Func<Mod, bool> inPack = m => !string.IsNullOrEmpty(m.PackId) && (packSizes[m.PackId] >= 2 || m.PackId == outfits);
                foreach (var pack in here.Where(inPack).GroupBy(m => m.PackId, StringComparer.OrdinalIgnoreCase)) {
                    list.Add(new ModGroup {
                        Key = pack.Key, PackId = pack.Key, Name = pack.First().PackName ?? pack.Key, Category = category.Name,
                        Icon = pack.Key == "pack:engine-fix" ? "Gear" : pack.Key == outfits ? "Kimono" : "Layers",
                        All = pack.ToList(), Mods = pack.Where(shown).Select(m => new KeyValuePair<Mod, string>(m, category.Name)).ToList()
                    });
                }
                var loose = here.Where(m => !inPack(m)).ToList();
                bool ungrouped = category.Name.Equals(Arrangement.Ungrouped, StringComparison.OrdinalIgnoreCase);
                bool builtIn = ungrouped || new[] { Arrangement.DefaultPacks, Arrangement.DefaultSkins, Arrangement.DefaultOverlays }.Contains(category.Name, StringComparer.OrdinalIgnoreCase);
                if (modsCategory == null && (ungrouped || category.Name.Equals(Arrangement.DefaultOverlays, StringComparison.OrdinalIgnoreCase))) {
                    other.All.AddRange(loose);
                    other.Mods.AddRange(loose.Where(shown).Select(m => new KeyValuePair<Mod, string>(m, category.Name)));
                    if (ungrouped) list.Add(other);
                    continue;
                }
                // The outfit list is always there, so that a player knows which outfits can be added.
                bool skins = category.Name.Equals(Arrangement.DefaultSkins, StringComparison.OrdinalIgnoreCase);
                if (skins && noOutfits) list.Add(new ModGroup { Key = outfits, PackId = outfits, Name = Library.OutfitPack, Category = category.Name, Icon = "Kimono" });
                if (skins && loose.Count == 0) continue;
                // An empty category of the player's own stays on screen: mods are dropped on it.
                if (loose.Count == 0 && (here.Count > 0 || (builtIn && modsCategory == null))) continue;
                list.Add(new ModGroup {
                    Key = category.Name, Name = category.Name, Category = category.Name,
                    Icon = skins ? "Kimono"
                        : category.Name.Equals(Arrangement.DefaultOverlays, StringComparison.OrdinalIgnoreCase) ? "Picture" : ungrouped ? "Box" : "Folder",
                    All = loose, Mods = loose.Where(shown).Select(m => new KeyValuePair<Mod, string>(m, category.Name)).ToList()
                });
            }
            return list.Where(g => g.Mods.Count > 0 || (!hideEmpty && g != other)).ToList();
        }

        static readonly string OutfitsKey = Library.PackSlug(Library.OutfitPack);
        bool noOutfits { get { return !currentMods.Any(m => m.PackId == OutfitsKey); } }

        List<KeyValuePair<string, List<KeyValuePair<Mod, string>>>> SubGroups(ModGroup group) {
            if (group.PackId == OutfitsKey) return OutfitOrigin.UnderHeadings(group.Mods, m => m.Key, modsFilterMode == "all" && string.IsNullOrWhiteSpace(Find<TextBox>("SearchBox").Text));
            return group.Mods.GroupBy(m => group.PackId != null ? m.Key.SubPackId ?? "" : "", StringComparer.OrdinalIgnoreCase)
                .OrderBy(g => g.Key == "subpack:qol" ? 0 : g.Key == "subpack:hud" ? 1 : g.Key == "subpack:combat" ? 2 : g.Key.Length > 0 ? 3 : 4)
                .Select(g => new KeyValuePair<string, List<KeyValuePair<Mod, string>>>(g.Key, g.ToList())).ToList();
        }

        void RenderCategoryNav(List<Category> groups, Dictionary<string, Mod> byFile) {
            var nav = Find<StackPanel>("CategoryNav");
            nav.Children.Clear();
            foreach (var category in groups) {
                string name = category.Name;
                var line = new DockPanel();
                var count = new TextBlock { Text = category.Mods.Count(byFile.ContainsKey).ToString(), Foreground = Brush(Theme.TextCount), VerticalAlignment = VerticalAlignment.Center };
                DockPanel.SetDock(count, Dock.Right);
                line.Children.Add(count);
                line.Children.Add(new TextBlock { Text = name, TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 8, 0) });
                var button = new Button { Content = line, Style = (Style)Window.Resources["NavButton"], Height = 32, FontSize = Theme.FontPack, Padding = new Thickness(54, 0, 9, 0),
                    Tag = name.Equals(modsCategory, StringComparison.OrdinalIgnoreCase) ? "on" : null };
                System.Windows.Automation.AutomationProperties.SetName(button, name);
                SetHelp(button, ModFacts.HelpFor(name));
                button.Click += delegate { SetModsCategory(name); };
                nav.Children.Add(DropTarget(button, name, null, null, false));
            }
        }

        void SyncModsNav(List<Mod> mods, int loaderNotices) {
            Find<TextBlock>("NavAllCount").Text = mods.Count.ToString();
            Find<TextBlock>("NavOnCount").Text = mods.Count(m => m.Enabled && !m.Conflict).ToString();
            Find<TextBlock>("NavOffCount").Text = mods.Count(m => !m.Enabled && !m.Conflict).ToString();
            int attention = problems.Count + loaderNotices;
            Find<TextBlock>("NavAttentionCount").Text = attention.ToString();
            Find<System.Windows.Shapes.Path>("NavAttentionIcon").Stroke = Brush(attention > 0 ? Theme.WarnTag : Theme.IconLine);
            foreach (var pair in new[] { "All:all", "On:on", "Off:off", "Attention:attention" }) {
                var part = pair.Split(':');
                Find<Button>("ModsFilter" + part[0]).Tag = modsCategory == null && modsFilterMode == part[1] ? "on" : null;
            }
            Find<TextBlock>("ModsTitle").Text = modsCategory ?? (modsFilterMode == "on" ? "Active" : modsFilterMode == "off" ? "Disabled"
                : modsFilterMode == "attention" ? "Needs attention" : "All mods");
            // The full notices, with their buttons, are on the Needs attention page.
            warnings.Visibility = modsFilterMode == "attention" && warnings.Children.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
            Find<TextBlock>("FooterActive").Text = "Active: " + mods.Count(m => m.Enabled && !m.Conflict) + " / " + mods.Count + " mods";
        }

        // ---- drawing helpers

        System.Windows.Shapes.Path LineIcon(string icon, double width, double height, string color = Theme.IconLine) {
            return new System.Windows.Shapes.Path { Style = (Style)Window.Resources["LineIcon"], Data = (Geometry)Window.Resources["Icon" + icon],
                Width = width, Height = height, Stroke = Brush(color) };
        }

        static Border Divider(double left, double right) {
            return new Border { Width = 1, Height = 27, Background = Brush(Theme.Divider), Margin = new Thickness(left, 0, right, 0), VerticalAlignment = VerticalAlignment.Center };
        }

        Button Dots(string name, Func<ContextMenu> menu) {
            var dots = new Button { Content = "\u22EF", Style = (Style)Window.Resources["DotsButton"], ToolTip = "More for " + name, VerticalAlignment = VerticalAlignment.Center };
            System.Windows.Automation.AutomationProperties.SetName(dots, "More for " + name);
            dots.Click += delegate(object sender, RoutedEventArgs e) { e.Handled = true; OpenMenu(menu(), dots, PlacementMode.Bottom); };
            return dots;
        }

        static void OpenMenu(ContextMenu menu, UIElement from, PlacementMode where) {
            if (ForgeAudio.HeadlessSilent) return;
            menu.PlacementTarget = from;
            menu.Placement = where;
            menu.IsOpen = true;
        }

        // "1 warning"
        Border WarningTag(int count) {
            var line = new StackPanel { Orientation = Orientation.Horizontal };
            line.Children.Add(new System.Windows.Shapes.Path { Data = Geometry.Parse("M8,0 L16,14.5 H0 Z M7.2,5 H8.8 V9.6 H7.2 Z M7.2,11 H8.8 V12.6 H7.2 Z"), Fill = Brush(Theme.WarnTag),
                Width = 17, Height = 15, Stretch = Stretch.Uniform, Margin = new Thickness(0, 0, 11, 0), VerticalAlignment = VerticalAlignment.Center });
            line.Children.Add(new TextBlock { Text = count + (count == 1 ? " warning" : " warnings"), Foreground = Brush(Theme.WarnTag), FontSize = Theme.FontWarning, VerticalAlignment = VerticalAlignment.Center });
            return new Border { Child = line, Background = Brush(Theme.WarnBgTag), BorderBrush = Brush(Theme.WarnEdgeTag), BorderThickness = new Thickness(1), CornerRadius = new CornerRadius(Theme.RadiusTag),
                Padding = new Thickness(10, 2, 10, 4), Height = 29, VerticalAlignment = VerticalAlignment.Center };
        }

        // ---- a group

        FrameworkElement GroupRow(ModGroup group, bool open) {
            int total = group.All.Count, active = group.All.Count(m => m.Enabled && !m.Conflict);
            var warned = group.All.Where(m => problems.ContainsKey(m.Name)).ToList();
            var line = new DockPanel { Height = 65, Background = Brushes.Transparent, Cursor = Cursors.Hand };
            if (group.PackId != null && total > 0) MakeDraggable(line, new DragUnit { PackId = group.PackId, From = group.Category, Shown = group.Name });

            bool outfits = group.PackId == OutfitsKey;
            string things = outfits ? "outfits" : "mods";
            var right = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(8, 0, 2, 0) };
            DockPanel.SetDock(right, Dock.Right);
            right.Children.Add(new TextBlock { Text = total == 0 ? "Drop " + things + " here" : active + "/" + total + " active", FontSize = Theme.FontTitle, Foreground = Brush(Theme.TextBar), VerticalAlignment = VerticalAlignment.Center });
            if (warned.Count > 0) {
                right.Children.Add(Divider(24, 21));
                // The first one from the top, in the order the open group lists them.
                var first = SubGroups(group).SelectMany(part => part.Value).Select(m => m.Key).FirstOrDefault(warned.Contains) ?? warned[0];
                var tag = WarnButton(WarningTag(warned.Count), string.Join(Environment.NewLine, warned.Take(8).Select(m => names.Shown(m.Name, m.DisplayName) + ": "
                    + string.Join(", ", problems[m.Name].Select(p => p.Text).ToArray())).ToArray()) + Environment.NewLine + "Click to go to " + names.Shown(first.Name, first.DisplayName) + ".",
                    delegate { RevealMods(first.Name); });
                RememberWarning(group.Key, tag, group.Name + ": " + warned.Count + (warned.Count == 1 ? " warning" : " warnings"));
                right.Children.Add(tag);
                right.Children.Add(Divider(21, 18));
            } else right.Children.Add(Divider(28, 18));
            right.Children.Add(Dots(group.Name, () => GroupMenu(group, open)));
            line.Children.Add(right);

            var arrow = new Button { Content = open ? "Hide " + things : "Show " + (total > 0 || !outfits ? total + " " : "") + things, Tag = open ? "open" : null, Style = (Style)Window.Resources["ArrowButton"],
                Margin = new Thickness(8, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center };
            System.Windows.Automation.AutomationProperties.SetName(arrow, (open ? "Collapse " : "Expand ") + group.Name);
            arrow.Click += delegate(object sender, RoutedEventArgs e) { e.Handled = true; FlipGroup(group.Key); };
            line.Children.Add(arrow);
            var icon = LineIcon(group.Icon, 37, 35);
            icon.Margin = new Thickness(26, 0, 26, 0);
            line.Children.Add(icon);
            var title = new TextBlock { Text = group.Name, FontSize = Theme.FontGroup, FontWeight = FontWeights.SemiBold, Foreground = Brush(Theme.Text), TextTrimming = TextTrimming.CharacterEllipsis,
                VerticalAlignment = VerticalAlignment.Center, HorizontalAlignment = HorizontalAlignment.Left, Margin = new Thickness(0, 0, 0, 3) };
            SetHelp(title, outfits ? ModFacts.HelpFor(Arrangement.DefaultSkins)
                : group.PackId == "pack:engine-fix" || group.PackId == "pack:side-mods" ? ModFacts.HelpFor(group.PackId)
                : ModFacts.HelpFor(group.PackId != null ? Arrangement.DefaultPacks : group.Category));
            line.Children.Add(title);
            string notShown = outfits ? OutfitOverlay.NotShownReason(library.Root) : null;
            if (notShown != null) line.Children.Add(WarnPill("Not shown in the game", notShown));
            else if (outfits) line.Children.Add(Pill("Auto addresses", Theme.TextMuted, Theme.PanelRaised, "Mod Forge converts each outfit's addresses for you. Just drop it in."));
            line.LastChildFill = false;
            line.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; if (SubGroups(group).Count > 0) FlipGroup(group.Key); };
            line.MouseRightButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; OpenMenu(GroupMenu(group, open), line, PlacementMode.MousePoint); };

            if (notShown == null) return Lined(line, open ? NameX : 0);
            var both = new StackPanel();
            both.Children.Add(line);
            both.Children.Add(new TextBlock { Text = notShown, FontSize = Theme.FontBase, Foreground = Brush(Theme.WarnText), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(NameX, 0, 20, 12) });
            return Lined(both, open ? NameX : 0);
        }

        // A row with its hairline: short under an open group, full width at the end of it.
        static Grid Lined(FrameworkElement content, double from) {
            var box = new Grid { Background = Brushes.Transparent };
            box.Children.Add(content);
            box.Children.Add(new Border { Height = 1, Background = Brush(Theme.GroupLine), VerticalAlignment = VerticalAlignment.Bottom, Margin = new Thickness(from, 0, 0, 0), IsHitTestVisible = false });
            box.MouseEnter += delegate { box.Background = Brush(Theme.RowHover); };
            box.MouseLeave += delegate { box.Background = Brushes.Transparent; };
            return box;
        }

        // The line down the left of an open group, with a short arm to each mod.
        static void AddTree(Grid box, bool arm, double armY, bool last) {
            box.Children.Add(new Border { Width = 1, Background = Brush(Theme.TreeLine), HorizontalAlignment = HorizontalAlignment.Left, Margin = new Thickness(TreeX, -3, 0, last ? 0 : -3), IsHitTestVisible = false,
                VerticalAlignment = last ? VerticalAlignment.Top : VerticalAlignment.Stretch, Height = last ? armY + 4 : double.NaN });
            if (arm) box.Children.Add(new Border { Width = 22, Height = 1, Background = Brush(Theme.TreeLine), HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top,
                Margin = new Thickness(TreeX, armY, 0, 0), IsHitTestVisible = false });
        }

        FrameworkElement SubGroupRow(string key, List<KeyValuePair<Mod, string>> mods, bool shut, bool last) {
            string name = OutfitOrigin.NameOf(key) ?? mods[0].Key.SubPackName ?? key;
            var members = mods.Select(m => m.Key).ToList();
            var line = new DockPanel { Height = 38, Background = Brushes.Transparent, Cursor = Cursors.Hand, LastChildFill = false };
            var right = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(8, 0, 2, 0) };
            DockPanel.SetDock(right, Dock.Right);
            if (members.Count > 0) right.Children.Add(new TextBlock { Text = members.Count(m => m.Enabled && !m.Conflict) + "/" + members.Count + " active", FontSize = Theme.FontBase, Foreground = Brush(Theme.TextCount), VerticalAlignment = VerticalAlignment.Center });
            if (members.Count > 0) right.Children.Add(Divider(28, 18));
            if (members.Count > 0) right.Children.Add(Dots(name, () => {
                var menu = NewMenu();
                AddOnOff(menu, members, name);
                return menu;
            }));
            line.Children.Add(right);
            line.Children.Add(new TextBlock { Text = name, FontSize = Theme.FontPack, FontWeight = FontWeights.SemiBold, Foreground = Brush(Theme.PackTitle), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(NameX, 0, 10, 0) });
            line.Children.Add(new System.Windows.Shapes.Path { Data = Geometry.Parse(shut ? "M0,0 L4,4 L0,8" : "M0,0 L4,4 L8,0"), Stroke = Brush(Theme.PackTitle), StrokeThickness = 1.5, VerticalAlignment = VerticalAlignment.Center });
            line.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                e.Handled = true;
                if (!closedSubgroups.Remove(key)) closedSubgroups.Add(key);
                ForgeAudio.Play(ForgeSound.Tab);
                Run(Refresh);
            };
            var box = Lined(line, last ? 0 : NameX);
            AddTree(box, false, 19, last);
            return new Border { Child = box, Tag = key };
        }

        // Said under a heading of the outfit list that has no outfit yet.
        FrameworkElement EmptyPart(string text, bool last) {
            var box = Lined(new TextBlock { Text = text, FontSize = Theme.FontBase, Foreground = Brush(Theme.TextCount), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(NameX, 2, 24, 14) }, last ? 0 : NameX);
            AddTree(box, false, 14, last);
            return box;
        }

        // ---- one mod

        FrameworkElement ModRow(Mod item, string category, string insidePack, bool last) {
            string shown = names.Shown(item.Name, item.DisplayName);
            bool open = openDetails.Contains(item.Name);
            var line = new DockPanel { Height = 45, Background = Brushes.Transparent, Cursor = Cursors.Hand, LastChildFill = true };
            if (category != null) MakeDraggable(line, new DragUnit { File = item.Name, PackId = item.PackId, Shown = shown });

            var right = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(8, 0, 2, 0) };
            DockPanel.SetDock(right, Dock.Right);
            var toggle = new Button { Content = item.Conflict ? "Conflict" : item.Enabled ? "On" : "Off", IsEnabled = item.CanSwitch, ToolTip = item.WhyOff, Padding = new Thickness(10, 3, 10, 4), VerticalAlignment = VerticalAlignment.Center };
            if (item.Conflict) {
                toggle.Background = Brush(Theme.WarnBg);
                toggle.BorderBrush = Brush(Theme.WarnEdge);
                toggle.Foreground = Brush(Theme.WarnText);
            } else StyleToggleButton(toggle, item.Enabled);
            System.Windows.Automation.AutomationProperties.SetName(toggle, shown);
            toggle.Click += delegate { ToggleMod(item); };
            right.Children.Add(toggle);
            right.Children.Add(Divider(39, 18));
            right.Children.Add(Dots(shown, () => ModMenu(item, category)));
            line.Children.Add(right);

            var text = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(NameX, 0, 0, 0) };
            var title = new TextBlock { Text = shown, FontSize = Theme.FontMod, Foreground = Brush(item.Enabled || item.Conflict ? Theme.TextMod : Theme.TextModOff), VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(0, 0, 0, 2), ToolTip = item.Name + (string.IsNullOrWhiteSpace(item.Description) ? "" : Environment.NewLine + item.Description) };
            rowTitles[item.Name] = title;
            text.Children.Add(title);
            List<Problem> mine;
            if (problems.TryGetValue(item.Name, out mine)) foreach (var problem in mine) text.Children.Add(ProblemPill(item, problem));
            line.Children.Add(text);
            line.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; ShowModDetails(item.Name, !open); };
            line.MouseRightButtonUp += delegate(object sender, MouseButtonEventArgs e) { e.Handled = true; OpenMenu(ModMenu(item, category), line, PlacementMode.MousePoint); };

            var stack = new StackPanel();
            stack.Children.Add(line);
            if (item.WhyOff != null) stack.Children.Add(new TextBlock { Text = item.WhyOff, FontSize = Theme.FontBase, Foreground = Brush(Theme.TextCount), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(NameX, -6, 24, 12) });
            if (open) stack.Children.Add(ModDetails(item));
            var box = Lined(stack, last ? 0 : NameX);
            AddTree(box, true, 22, last);
            modRows[item.Name] = box;
            AddFlash(box, item.Name, new Thickness(NameX - 14, 1, 0, 2));
            return category == null ? (FrameworkElement)box : DropTarget(box, category, item.Name, insidePack, false);
        }

        Button ProblemPill(Mod item, Problem problem) {
            var pill = WarnButton(WarnPill(problem.Text, null), problem.Tip, problem.Go);
            RememberWarning(item.Name, pill, names.Shown(item.Name, item.DisplayName) + ": " + problem.Text);
            return pill;
        }

        List<Problem> ProblemsOf(Mod item) {
            var list = new List<Problem>();
            Action details = delegate { RevealDetails(item.Name); };
            if (item.Conflict) {
                list.Add(new Problem { Text = "Two copies", Tip = ModFacts.ClashTitle(item) + ". Both copies are in the folder. Click to open this mod's details.", Go = details });
                return list;
            }
            if (!item.Enabled) return list;
            if (item.IsFeature && !item.ParentEnabled) {
                var host = currentMods.FirstOrDefault(m => m.IsModule && string.Equals(m.ModuleKey, item.ParentModuleKey, StringComparison.OrdinalIgnoreCase));
                string hostName = host != null ? names.Shown(host.Name, host.DisplayName) : item.ParentModuleName ?? item.ParentModuleKey;
                list.Add(new Problem { Text = "Needs " + (item.ParentModuleKey ?? "host") + " on",
                    Tip = "This built-in feature runs inside " + hostName + ". Turn that on for it to work. Click to go to " + (host != null ? hostName + "'s switch." : "this mod's details."),
                    Go = host != null ? delegate { RevealMods(host.Name); } : details });
            }
            var clash = KeybindsForMod(item).FirstOrDefault(k => k.ConflictGroup > 0);
            if (clash != null)
                list.Add(new Problem { Text = clash.DisplayKey + " conflict", Tip = "Hotkey conflict with " + string.Join(", ", clash.ConflictsWith.ToArray()) + ". Click to go to this key on the Hotkeys page.",
                    Go = delegate { RevealKeybind(clash.Id); } });
            var disarmed = library != null ? library.ReadDisarmedAtStart(item) : null;
            if (disarmed != null)
                list.Add(new Problem { Text = "Starts off in-game", Tip = disarmed.IniName + " has enabled_at_start=0 — stays off in-game until you press " + disarmed.HotkeyLabel + ". Click to open this mod's details, where you can change that.",
                    Go = details });
            var issue = currentCompat != null ? currentCompat.ForMod(item.Name) : null;
            if (issue != null && issue.Kind != ModCompatKind.Ok)
                list.Add(new Problem { Text = issue.Badge, Tip = issue.Detail + " Click to open this mod's details.", Go = details });
            return list;
        }

        // ---- actions

        void EnableAtStart(Library.DisarmedAtStartInfo info) {
            Run(delegate {
                Library.EnableModAtStart(library.Root, info.IniPath, info.Section);
                ForgeAudio.Play(ForgeSound.ToggleOn);
                ActivityLog.Record(library.Root, "ENABLE_AT_START", info.IniName + " -> enabled_at_start=1");
                Refresh();
                Say("Set enabled_at_start=1 in " + info.IniName + " — it will now start active in-game.");
            });
        }

        void TurnOffOutdated(Mod item) {
            Run(delegate {
                library.Toggle(item);
                ForgeAudio.Play(ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, "COMPAT_DISABLE_OUTDATED", item.Name);
                Refresh();
                RefreshTools();
                Say("Turned off " + names.Shown(item.Name, item.DisplayName) + ".");
            });
        }

        void ToggleMod(Mod item) {
            if (!item.CanSwitch) return;
            if (item.IsModule && item.Enabled && !ConfirmDependentsOff(new[] { item }, names.Shown(item.Name, item.DisplayName))) return;
            Run(delegate {
                library.LastDepChanges = new List<string>();
                bool now = library.Toggle(item);
                var depNotes = library.LastDepChanges ?? new List<string>();
                ForgeAudio.Play(now ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, item.IsFeature ? "FEATURE_TOGGLE" : "MOD_TOGGLE", item.Name + " -> " + (now ? "ON" : "OFF")
                    + (depNotes.Count > 0 ? "; " + string.Join("; ", depNotes.ToArray()) : ""));
                if (item.IsFeature && settingsStore != null) {
                    try { settingsStore.Reload(); } catch { }
                }
                Refresh();
                bool liveNow = item.IsFeature && item.FeatureLive && LiveBridge.IsGameRunning();
                Say(names.Shown(item.Name, item.DisplayName) + (now
                    ? (liveNow ? " enabled — applied live in-game." : " enabled — ready for launch.")
                    : (liveNow ? " disabled — applied live in-game." : " disabled."))
                    + (depNotes.Count > 0 ? " " + string.Join("; ", depNotes.ToArray()) + "." : ""));
            });
        }

        void SwitchGroup(List<Mod> members, string name, bool on) {
            if (!on && !ConfirmDependentsOff(members.Where(m => m.Enabled), name)) return;
            Run(delegate {
                int changed = library.TogglePack(members, on);
                var depNotes = library.LastDepChanges ?? new List<string>();
                if (members.Any(m => m.IsFeature) && settingsStore != null) {
                    try { settingsStore.Reload(); } catch { }
                }
                ForgeAudio.Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                ActivityLog.Record(library.Root, "PACK_TOGGLE", name + " -> " + (on ? "ON" : "OFF") + " (" + changed + ")"
                    + (depNotes.Count > 0 ? "; " + string.Join("; ", depNotes.ToArray()) : ""));
                Refresh();
                Say(name + " turned " + (on ? "On" : "Off") + " (" + changed + " module" + (changed == 1 ? "" : "s") + ")."
                    + (depNotes.Count > 0 ? " " + string.Join("; ", depNotes.ToArray()) + "." : ""));
            });
        }

        void StartRename(Mod item) {
            TextBlock title;
            if (rowTitles.TryGetValue(item.Name, out title)) BeginRename(item, title.Parent as Panel, title);
        }

        // ---- menus

        ContextMenu NewMenu() {
            var menu = new ContextMenu { Style = (Style)Window.Resources[typeof(ContextMenu)] };
            menu.Resources[typeof(MenuItem)] = Window.Resources[typeof(MenuItem)];
            return menu;
        }

        MenuItem AddItem(ItemsControl menu, string text, Action action, string color = null) {
            var item = new MenuItem { Header = text };
            if (color != null) item.Foreground = Brush(color);
            // Let the menu close first: it hands the keyboard back, which would end a rename right away.
            if (action != null) item.Click += delegate(object sender, RoutedEventArgs e) {
                e.Handled = true;
                if (ForgeAudio.HeadlessSilent) action();
                else Window.Dispatcher.BeginInvoke(DispatcherPriority.Background, action);
            };
            menu.Items.Add(item);
            return item;
        }

        void AddLine(ItemsControl menu) { menu.Items.Add(new Separator { Style = (Style)Window.Resources["MenuLine"] }); }

        void AddOnOff(ContextMenu menu, List<Mod> members, string name) {
            var usable = members.Where(m => m.CanSwitch).ToList();
            AddItem(menu, "Turn all on", delegate { SwitchGroup(members, name, true); }).IsEnabled = usable.Any(m => !m.Enabled);
            AddItem(menu, "Turn all off", delegate { SwitchGroup(members, name, false); }).IsEnabled = usable.Any(m => m.Enabled);
        }

        void AddMoveTo(ContextMenu menu, string current, string shown, Func<string, bool> move) {
            var to = AddItem(menu, "Move to category", null);
            foreach (string name in Arrangement.Read(library.Root, currentMods).Select(c => c.Name)) {
                string target = name;
                AddItem(to, target, delegate { Run(delegate { if (move(target)) { Refresh(); Say(shown + " moved to " + target + "."); } }); })
                    .IsEnabled = !target.Equals(current, StringComparison.OrdinalIgnoreCase);
            }
            AddLine(to);
            AddItem(to, "New category...", StartNewCategory, Theme.Accent);
        }

        void StartNewCategory() {
            SwitchTab("mods");
            ShowCategories(true);
            EditCategory(true);
        }

        internal ContextMenu GroupMenuFor(string key) {
            var mods = library.Read();
            var group = BuildGroups(Arrangement.Read(library.Root, mods), mods.ToDictionary(m => m.Name, StringComparer.OrdinalIgnoreCase), m => true, false).First(g => g.Key == key);
            return GroupMenu(group, GroupOpen(key));
        }

        ContextMenu GroupMenu(ModGroup group, bool open) {
            var menu = NewMenu();
            AddItem(menu, open ? "Collapse" : "Expand", delegate { FlipGroup(group.Key); }).IsEnabled = SubGroups(group).Count > 0;
            AddOnOff(menu, group.All, group.Name);
            var clash = group.All.Where(m => m.Enabled).SelectMany(KeybindsForMod).FirstOrDefault(k => k.ConflictGroup > 0);
            if (clash != null) AddItem(menu, "Fix hotkey conflict...", delegate { RevealKeybind(clash.Id); }, Theme.WarnTag);
            if (group.PackId != null && group.All.Count > 0) {
                AddLine(menu);
                if (library.IsCustomPack(group.Name)) AddItem(menu, "Edit, rename or ungroup...", delegate { OpenModPackDialog(group.Name); });
                AddMoveTo(menu, group.Category, group.Name, to => Arrangement.MovePack(library, group.PackId, group.Category, to, null, false));
            }
            return menu;
        }

        internal ContextMenu ModMenu(Mod item, string category) {
            string shown = names.Shown(item.Name, item.DisplayName);
            var menu = NewMenu();
            if (item.CanSwitch) AddItem(menu, item.Enabled ? "Turn off" : "Turn on", delegate { ToggleMod(item); });
            AddItem(menu, openDetails.Contains(item.Name) ? "Hide details" : item.IsSkin ? "Outfit options and details" : "Details",
                delegate { ShowModDetails(item.Name, !openDetails.Contains(item.Name)); });
            var settings = FindSettingCategoryObjForMod(item);
            if (settings != null) AddItem(menu, "Settings (" + ModFacts.OwnRows(settings, item).Count + ")", delegate { OpenModSettings(settings); });
            var keys = KeybindsForMod(item);
            if (keys.Count > 0) AddItem(menu, "Hotkeys (" + string.Join(", ", keys.Take(2).Select(k => k.DisplayKey).Distinct().ToArray()) + (keys.Count > 2 ? " +" + (keys.Count - 2) : "") + ")",
                delegate { ForgeAudio.Play(ForgeSound.Tab); SwitchTab("keybinds"); });
            AddLine(menu);
            AddItem(menu, "Rename", delegate { StartRename(item); });
            AddItem(menu, "Change icon...", delegate {
                TextBlock title;
                if (rowTitles.TryGetValue(item.Name, out title)) OpenIconPicker(item, title);
            });
            if (category != null) AddMoveTo(menu, category, shown, to => Arrangement.Move(library, item.Name, to, null, false));
            if (!item.IsFeature) {
                AddLine(menu);
                AddItem(menu, "Delete...", delegate { ConfirmAndDeleteMod(item); }, Theme.ErrorText);
            }
            return menu;
        }

        void OpenModSettings(SettingCategory settings) {
            ForgeAudio.Play(ForgeSound.Tab);
            SelectCategory(settings.Id);
            SwitchTab("settings");
        }

        // ---- the small message after an action

        DispatcherTimer toastTimer;

        void Say(string message) {
            status.Text = message;
            status.ToolTip = null;
            if (ForgeAudio.HeadlessSilent) return;
            var toast = Find<Border>("Toast");
            toast.Visibility = string.IsNullOrEmpty(message) ? Visibility.Collapsed : Visibility.Visible;
            if (toastTimer == null) {
                toastTimer = new DispatcherTimer();
                toastTimer.Tick += delegate {
                    if (toast.IsMouseOver) return;  // still being read
                    toastTimer.Stop();
                    toast.Visibility = Visibility.Collapsed;
                };
                toast.MouseLeftButtonUp += delegate { toastTimer.Stop(); toast.Visibility = Visibility.Collapsed; };
            }
            toastTimer.Stop();
            toastTimer.Interval = TimeSpan.FromSeconds(Math.Min(12, 4 + (message ?? "").Length / 25.0));
            toastTimer.Start();
        }
    }
}
