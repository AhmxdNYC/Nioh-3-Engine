using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;

namespace Shrine {
    // Outfit card sub-tabs (Mods > Skins): "Outfit" = what the mod replaces + its options, "Body" = per-region
    // Auto / Hide / Show overrides on top of the mod's own BodyPartMask (BodyRegions + RdbSkins.SetBodyOverrides).
    public sealed partial class Desktop {
        readonly HashSet<string> outfitBodyTab = new HashSet<string>(StringComparer.OrdinalIgnoreCase);       // slugs showing Body
        readonly HashSet<string> outfitBodyAdvanced = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // slugs with Advanced open

        FrameworkElement OutfitSubTabs(Mod item, SkinRecord rec, StackPanel outfitPane) {
            string slug = rec.Slug;
            var host = new StackPanel { Margin = new Thickness(0, 4, 0, 0) };
            var seg = new Border {
                Background = Brush(Theme.PanelDeep), BorderBrush = Brush(Theme.EdgeFaint), BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusButton), Padding = new Thickness(2), HorizontalAlignment = HorizontalAlignment.Left
            };
            var segRow = new StackPanel { Orientation = Orientation.Horizontal };
            seg.Child = segRow;
            int overrides = BodyRegions.All.Count(r => BodyRegions.ModeOf(r, rec.BodyHide, rec.BodyShow) != BodyMode.Auto);
            var outfitBtn = new Button { Content = "Outfit", Padding = new Thickness(10, 3, 10, 3), FontSize = Theme.FontSmall, Tag = "outfit-subtab:outfit:" + slug,
                ToolTip = "What this outfit replaces and its options" };
            var bodyBtn = new Button { Content = overrides > 0 ? "Body · " + overrides : "Body", Padding = new Thickness(10, 3, 10, 3), FontSize = Theme.FontSmall,
                Tag = "outfit-subtab:body:" + slug, ToolTip = "Hide or show body parts under this outfit (arms, hands, legs, feet, torso...)" };
            segRow.Children.Add(outfitBtn);
            segRow.Children.Add(bodyBtn);
            host.Children.Add(seg);
            var bodyPane = OutfitBodyPane(item, rec);
            host.Children.Add(bodyPane);
            Action sync = delegate {
                bool body = outfitBodyTab.Contains(slug);
                StyleFilterBtn(outfitBtn, !body);
                StyleFilterBtn(bodyBtn, body);
                bodyPane.Visibility = body ? Visibility.Visible : Visibility.Collapsed;
                outfitPane.Visibility = body ? Visibility.Collapsed : Visibility.Visible;
            };
            outfitBtn.Click += delegate { if (outfitBodyTab.Remove(slug)) ForgeAudio.Play(ForgeSound.Tab); sync(); };
            bodyBtn.Click += delegate { if (outfitBodyTab.Add(slug)) ForgeAudio.Play(ForgeSound.Tab); sync(); };
            // the card is built before outfitPane is filled; apply visibility once it is in the tree
            host.Loaded += delegate { sync(); };
            sync();
            return host;
        }

        StackPanel OutfitBodyPane(Mod item, SkinRecord rec) {
            string slug = rec.Slug;
            string shown = names.Shown(item.Name, item.DisplayName);
            var pane = new StackPanel { Margin = new Thickness(0, 6, 0, 0) };
            uint modHide, modShow;
            bool hasRows;
            BodyPartMasks.ModBits(library.Root, rec, out modHide, out modShow, out hasRows);

            var head = new DockPanel { Margin = new Thickness(0, 0, 0, 4) };
            var resetAll = new Button { Content = "Reset all to mod default", Padding = new Thickness(10, 3, 10, 3), FontSize = Theme.FontSmall,
                Tag = "body-reset-all:" + slug, IsEnabled = rec.HasBodyOverrides, Margin = new Thickness(12, 0, 0, 0), VerticalAlignment = VerticalAlignment.Top,
                ToolTip = "Put every body part back on Auto (the outfit mod's own mask)" };
            DockPanel.SetDock(resetAll, Dock.Right);
            head.Children.Add(resetAll);
            head.Children.Add(new TextBlock {
                Text = "Auto = the outfit mod's own mask. Hide / Show override it for this outfit"
                    + (item.Enabled ? "; applied right away (close Nioh 3 first)." : "; used when you turn the outfit On."),
                Foreground = Brush(Theme.TextDim), FontSize = Theme.FontSmall, TextWrapping = TextWrapping.Wrap, VerticalAlignment = VerticalAlignment.Center
            });
            pane.Children.Add(head);
            if (!hasRows) {
                pane.Children.Add(new TextBlock {
                    Text = "This outfit has no body mask and no known armor it replaces, so these settings have nothing to apply to.",
                    Foreground = Brush(Theme.WarnText), FontSize = Theme.FontSmall, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 0, 0, 4)
                });
            }
            resetAll.Click += delegate { ApplyBodyOverrides(slug, shown, 0u, 0u, "all body parts back to mod default"); };

            foreach (string group in BodyRegions.Groups) {
                var regions = BodyRegions.All.Where(r => r.Group == group).ToList();
                var grid = new UniformGrid { Columns = 2, Margin = new Thickness(0, 0, 0, 4) };
                foreach (var r in regions) grid.Children.Add(BodyRegionCell(slug, shown, rec, r, modHide, modShow));
                if (group == BodyRegions.GroupAdvanced) {
                    int advSet = regions.Count(r => BodyRegions.ModeOf(r, rec.BodyHide, rec.BodyShow) != BodyMode.Auto);
                    bool open = outfitBodyAdvanced.Contains(slug) || advSet > 0;
                    var toggle = new TextBlock {
                        Text = (open ? "▾ " : "▸ ") + "Advanced: body rows without a known name (" + regions.Count + ")",
                        Foreground = Brush(Theme.TextMuted), FontSize = Theme.FontNote, FontWeight = FontWeights.SemiBold, Cursor = Cursors.Hand,
                        Margin = new Thickness(0, 4, 0, 2), Tag = "body-advanced:" + slug,
                        ToolTip = "Mask bits the game uses that nobody has matched to a body part yet; change them only to experiment"
                    };
                    grid.Visibility = open ? Visibility.Visible : Visibility.Collapsed;
                    toggle.MouseLeftButtonUp += delegate(object sender, MouseButtonEventArgs e) {
                        e.Handled = true;
                        bool now = grid.Visibility != Visibility.Visible;
                        grid.Visibility = now ? Visibility.Visible : Visibility.Collapsed;
                        toggle.Text = (now ? "▾ " : "▸ ") + "Advanced: body rows without a known name (" + regions.Count + ")";
                        if (now) outfitBodyAdvanced.Add(slug); else outfitBodyAdvanced.Remove(slug);
                    };
                    pane.Children.Add(toggle);
                } else {
                    pane.Children.Add(new TextBlock { Text = group, Foreground = Brush(Theme.TextMuted), FontSize = Theme.FontNote, FontWeight = FontWeights.SemiBold, Margin = new Thickness(0, 4, 0, 2) });
                }
                pane.Children.Add(grid);
            }
            return pane;
        }

        FrameworkElement BodyRegionCell(string slug, string shown, SkinRecord rec, BodyRegions.Region r, uint modHide, uint modShow) {
            var mode = BodyRegions.ModeOf(r, rec.BodyHide, rec.BodyShow);
            var cell = new DockPanel { Margin = new Thickness(0, 2, 14, 2) };
            var right = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
            DockPanel.SetDock(right, Dock.Right);
            var seg = new Border {
                Background = Brush(Theme.PanelDeep), BorderBrush = Brush(Theme.EdgeFaint), BorderThickness = new Thickness(1),
                CornerRadius = new CornerRadius(Theme.RadiusButton), Padding = new Thickness(2)
            };
            var segRow = new StackPanel { Orientation = Orientation.Horizontal };
            seg.Child = segRow;
            foreach (BodyMode m in new[] { BodyMode.Auto, BodyMode.Hide, BodyMode.Show }) {
                var b = new Button { Content = m.ToString(), Padding = new Thickness(8, 2, 8, 2), FontSize = Theme.FontSmall, MinWidth = 44,
                    Tag = "body-mode:" + slug + ":" + r.Id + ":" + m };
                StyleFilterBtn(b, m == mode);
                if (m == BodyMode.Auto) b.ToolTip = "Use the outfit mod's own mask (" + BodyRegions.ModAction(r, modHide, modShow).ToLowerInvariant() + ")";
                else b.ToolTip = (m == BodyMode.Hide ? "Always hide " : "Always show ") + r.Name.ToLowerInvariant() + " under this outfit";
                BodyMode pick = m;
                b.Click += delegate {
                    uint h = rec.BodyHide, s = rec.BodyShow;
                    BodyRegions.SetMode(r, pick, ref h, ref s);
                    ApplyBodyOverrides(slug, shown, h, s, r.Name + " = " + pick);
                };
                segRow.Children.Add(b);
            }
            right.Children.Add(seg);
            var reset = new Button { Content = "↺", Padding = new Thickness(6, 2, 6, 2), FontSize = Theme.FontSmall, Margin = new Thickness(4, 0, 0, 0),
                Tag = "body-reset:" + slug + ":" + r.Id, ToolTip = "Reset " + r.Name.ToLowerInvariant() + " to mod default (Auto)",
                Visibility = mode == BodyMode.Auto ? Visibility.Hidden : Visibility.Visible };
            reset.Click += delegate {
                uint h = rec.BodyHide, s = rec.BodyShow;
                BodyRegions.SetMode(r, BodyMode.Auto, ref h, ref s);
                ApplyBodyOverrides(slug, shown, h, s, r.Name + " back to mod default");
            };
            right.Children.Add(reset);
            cell.Children.Add(right);
            var bits = Enumerable.Range(0, 32).Where(i => (r.Bits >> i & 1) != 0).Select(i => i.ToString(CultureInfo.InvariantCulture)).ToArray();
            var label = new StackPanel { VerticalAlignment = VerticalAlignment.Center, ToolTip = "Body mesh row" + (bits.Length > 1 ? "s " : " ") + string.Join(" + ", bits) };
            label.Children.Add(new TextBlock { Text = r.Name, Foreground = Brush(mode == BodyMode.Auto ? Theme.TextSoft : Theme.Text), FontSize = Theme.FontNote,
                FontWeight = mode == BodyMode.Auto ? FontWeights.Normal : FontWeights.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis });
            label.Children.Add(new TextBlock { Text = BodyRegions.ModAction(r, modHide, modShow), Foreground = Brush(Theme.TextDim), FontSize = Theme.FontMicro });
            cell.Children.Add(label);
            return cell;
        }

        void ApplyBodyOverrides(string slug, string shown, uint hide, uint show, string what) {
            if (library == null) return;
            Run(delegate {
                bool changed = RdbSkins.SetBodyOverrides(library.Root, slug, hide, show);
                if (!changed) return;
                string desc = BodyRegions.Describe(hide, show);
                ActivityLog.Record(library.Root, "SKIN_BODY", slug + " " + (desc.Length == 0 ? "all Auto" : desc));
                var rec = RdbSkins.LoadSkin(library.Root, slug);
                Refresh();
                bool running = rec != null && rec.Enabled && !VanillaLaunch.IsVanillaMode(library.Root) && LiveBridge.IsGameRunning();
                Say(shown + ": " + what + (running ? " — applied live in game by the Outfits mod." : rec != null && rec.Enabled ? " — body mask rebuilt." : " — used when you turn it On."));
            });
        }
    }
}
