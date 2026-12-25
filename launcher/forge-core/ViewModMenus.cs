using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // The three-dot menus of the Mods page. Made when they are opened, so they say how things are now.
    public sealed partial class ModsPage {
        static ForgeMenuItem Entry(string text, Action run, bool enabled = true, Tone tone = Tone.Normal) { return new ForgeMenuItem { Text = text, Run = run, Enabled = enabled, Tone = tone }; }

        void AddOnOff(List<ForgeMenuItem> menu, List<Mod> members, string name) {
            var usable = members.Where(m => m.CanSwitch).ToList();
            bool staysOff = usable.Any(m => !m.Enabled && m.IsModule && m.OptIn);  // Library.TogglePack leaves those out
            var on = Entry("Turn all on", delegate { Switch(members, name, true); }, usable.Any(m => !m.Enabled && !(m.IsModule && m.OptIn)));
            if (staysOff) on.Tip = "Mods that are off by default stay off";
            menu.Add(on);
            menu.Add(Entry("Turn all off", delegate { Switch(members, name, false); }, usable.Any(m => m.Enabled)));
        }

        ForgeMenuItem MoveTo(DragUnit unit, string from) {
            var items = new List<ForgeMenuItem>();
            foreach (string name in categories.Select(c => c.Name)) {
                string to = name;
                items.Add(Entry(to, delegate { Move(unit, to, null, false); }, !to.Equals(from, StringComparison.OrdinalIgnoreCase)));
            }
            items.Add(ForgeMenuItem.Line());
            items.Add(Entry("New category...", delegate { Host.Open(new ForgeLink { Page = ForgeLink.NewCategory }); }, true, Tone.Accent));
            return new ForgeMenuItem { Text = "Move to category", Items = items };
        }

        internal IList<ForgeMenuItem> MenuOf(ModGroup group) {
            var menu = new List<ForgeMenuItem>();
            menu.Add(Entry(group.Open ? "Collapse" : "Expand", delegate { FlipGroup(group); }, group.CanOpen));
            AddOnOff(menu, group.All, group.Name);
            var clash = group.All.Where(m => m.Enabled).SelectMany(m => ModFacts.KeysOf(Session.Keybinds, m)).FirstOrDefault(k => k.ConflictGroup > 0);
            if (clash != null) menu.Add(Entry("Fix hotkey conflict...", delegate { OpenHotkey(clash.Id); }, true, Tone.Warn));
            if (group.Drag == null) return menu;
            menu.Add(ForgeMenuItem.Line());
            if (Session.Library.IsCustomPack(group.Name)) menu.Add(Entry("Edit, rename or ungroup...", delegate { AskPack(group.Name); }));
            menu.Add(MoveTo(group.Drag, group.Category));
            return menu;
        }

        internal IList<ForgeMenuItem> MenuOf(ModPart part) {
            var menu = new List<ForgeMenuItem>();
            if (part.Name != null && part.HasMods) AddOnOff(menu, part.Members, part.Name);
            return menu;
        }

        internal IList<ForgeMenuItem> MenuOf(ModRow row) {
            var item = row.Item;
            var menu = new List<ForgeMenuItem>();
            if (row.IsCard) {
                menu.Add(Entry(row.DetailsOpen ? "Hide what is inside" : "Show what is inside", row.FlipDetails));
                AddOnOff(menu, row.Members, row.Name);
                return menu;
            }
            if (item.CanSwitch) menu.Add(Entry(item.Enabled ? "Turn off" : "Turn on", delegate { Toggle(row); }));
            menu.Add(Entry(row.DetailsOpen ? "Hide details" : item.IsSkin ? "Outfit options and details" : "Details", row.FlipDetails));
            var settings = ModFacts.SettingsOf(Session.Settings, item);
            if (settings != null) menu.Add(Entry("Settings (" + ModFacts.OwnRows(settings, item).Count + ")", delegate { Follow(new ForgeLink { Page = ForgeLink.Settings, Target = settings.Id }); }));
            string keys = KeysText(ModFacts.KeysOf(Session.Keybinds, item));
            if (keys != null) menu.Add(Entry("Hotkeys (" + keys + ")", delegate { Follow(new ForgeLink { Page = ForgeLink.Hotkeys }); }));
            menu.Add(ForgeMenuItem.Line());
            menu.Add(Entry("Rename", delegate { AskName(row); }));
            menu.Add(Entry("Change icon...", row.PickIcon));
            if (row.Drag != null) menu.Add(MoveTo(row.Drag, row.Category));
            if (!item.IsFeature) {
                menu.Add(ForgeMenuItem.Line());
                menu.Add(Entry("Delete...", delegate { Delete(row); }, true, Tone.Danger));
            }
            return menu;
        }

        // "F5, F6 +2", or null without hotkeys
        static string KeysText(List<KeybindEntry> keys) {
            return keys.Count == 0 ? null : string.Join(", ", keys.Take(2).Select(k => k.DisplayKey).Distinct().ToArray()) + (keys.Count > 2 ? " +" + (keys.Count - 2) : "");
        }
    }
}
