using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Shrine {
    // The Hotkeys page: every key of every mod, the ones that clash, and changing one by pressing the new key.
    public sealed class HotkeysPage : ForgePage {
        const int Escape = 27, Backspace = 8;
        static readonly int[] OnlyModifiers = { 16, 17, 18, 91, 92, 160, 161, 162, 163, 164, 165 };  // Shift, Ctrl, Alt, the Windows keys

        string search = "", listening, refused;  // the id of the key that waits for a press, and why the last press was no good
        string goalId;         // the id of the row to scroll to
        bool lit;              // and to light up
        readonly Dictionary<string, string> changed = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, HotkeyGroup> groupsByKey = new Dictionary<string, HotkeyGroup>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, HotkeyRow> rowsById = new Dictionary<string, HotkeyRow>(StringComparer.OrdinalIgnoreCase);

        int readings;

        public HotkeysPage(ForgeSession session, IForgeHost host) : base(session, host) {
            Groups = new HotkeyGroup[0];
            Conflicts = new HotkeyConflict[0];
            session.Opened += delegate { listening = goalId = null; changed.Clear(); Try(Draw); };
            session.ModsChanged += delegate { Try(Draw); };        // the Mods page has read the keys again
            session.SettingsChanged += delegate { Try(delegate { Session.SyncKeybinds(); Draw(); }); };  // not the settings: their page shows them, and has just saved one
            Draw();
        }

        KeybindStore Store { get { return Session.Keybinds; } }

        public bool Ready { get { return Session.Ready && Store != null; } }
        public bool ShowDisabled { get; private set; }
        public string ShowDisabledText { get { return ShowDisabled ? "Disabled mods: On" : "Disabled mods: Off"; } }
        public string SummaryText { get; private set; }   // "14 active · 1 conflict"
        public Tone SummaryTone { get; private set; }
        public string EmptyText { get; private set; }     // said instead of a list, or null
        public string Badge { get; private set; }         // how many keys clash, for the sidebar; null: none
        public string BadgeTip { get; private set; }
        public bool CanResolve { get; private set; }
        public bool CanResetAll { get; private set; }
        public HotkeyCapture Capture { get; private set; }  // it waits for the new key; null when it does not
        public IList<HotkeyConflict> Conflicts { get; private set; }
        public IList<HotkeyGroup> Groups { get; private set; }
        public HotkeyRow Shown { get; private set; }      // the window scrolls to this row; null: it stays where it is

        // The row in Shown was lit up long enough.
        public void LightIsOut() {
            if (goalId == null) return;
            goalId = null;
            lit = false;
            Try(Draw);
        }

        void Show(string id, bool light) { goalId = id; lit = light; }

        public string Search {
            get { return search; }
            set {
                value = value ?? "";
                if (value == search) return;
                search = value;
                Try(Draw);
            }
        }

        public void SetShowDisabled(bool show) { ShowDisabled = show; Try(Draw); }

        // Reads the files again.
        public void Refresh() { Try(delegate { Session.SyncSettings(); Session.SyncKeybinds(); Draw(); }); }

        public bool RefreshIfChanged() {
            if (!Ready || (!Session.KeysAreOld && Session.KeyReadings == readings)) return false;
            Refresh();
            return true;
        }

        // Makes sure the row of a key is on screen (ForgeLink.Target); the window scrolls to it.
        public void Reveal(string id) {
            listening = null;
            search = "";
            var entry = Find(id);
            if (entry != null && !(entry.IsModEnabled && entry.IsFeatureEnabled)) ShowDisabled = true;
            Show(entry == null ? null : entry.Id, true);
            Try(Draw);
        }

        internal void RevealMenuKey() { Reveal(Ready && Store.MenuKey != null ? Store.MenuKey.Id : null); }

        KeybindEntry Find(string id) { return Ready && id != null ? Store.Entries.FirstOrDefault(e => string.Equals(e.Id, id, StringComparison.OrdinalIgnoreCase)) : null; }

        // ---- a new key

        internal void Listen(string id) {
            var entry = Find(id);
            if (entry == null || !entry.Editable) return;
            if (string.Equals(listening, id, StringComparison.OrdinalIgnoreCase)) { Cancel(); return; }
            listening = id;
            refused = null;
            if (!string.IsNullOrWhiteSpace(search) && !entry.Matches(search)) search = "";
            Play(ForgeSound.Tab);
            Try(Draw);
            Host.Say("Listening for new key for " + entry.ModDisplayName + " › " + entry.Label + " (currently " + entry.DisplayKey + "). Press any key, " + (entry.NeverOff ? "" : "Backspace to unbind, ") + "or Esc to cancel.", null);
        }

        public void Cancel() {
            if (listening == null) return;
            listening = null;
            Play(ForgeSound.ToggleOff);
            Try(Draw);
            Host.Say("Hotkey change cancelled.", null);
        }

        // Every key press while Capture is not null. vk is the Windows key code, on Linux too; 0 for a key that has none.
        public void PressKey(int vk, bool ctrl, bool shift, bool alt) {
            var entry = Find(listening);
            if (entry == null) return;
            if (OnlyModifiers.Contains(vk)) {
                int side = vk == 16 ? 0xA0 : vk == 17 ? 0xA2 : vk == 18 ? 0xA4 : vk;  // without a side: the left one
                if (entry.TakesModifier(side)) Take(entry, side, false, false, false);
                return;
            }
            if (vk == Escape) { Cancel(); return; }
            if (vk == Backspace) { SetNoKey(entry); return; }
            Take(entry, vk, ctrl, shift, alt);
        }

        // Stops waiting without a word: the player went to another page.
        internal void Leave() {
            if (listening == null) return;
            listening = null;
            Try(Draw);
        }

        internal void Use(int vk) {
            var entry = Find(listening);
            if (entry != null) Take(entry, vk, false, false, false);
        }

        // "No key".
        void SetNoKey(KeybindEntry entry) {
            string message;
            try { message = Session.Save(() => Store.RebindKeyboard(entry, 0, false, false, false)).Message; } catch (Exception error) { Refuse(error.Message); return; }
            Change(ForgeSound.ToggleOff, "KEYBIND_CHANGE", () => entry.Id + " -> " + entry.DisplayKey, () => message);
        }

        void Take(KeybindEntry entry, int vk, bool ctrl, bool shift, bool alt) {
            if (vk <= 0) { Refuse("Unsupported key pressed."); return; }
            if (!entry.Takes(vk)) { Refuse(KeyMap.VkToDisplay(vk) + " does not work here."); return; }  // which ones do: Allowed
            string old = entry.DisplayKey, message;
            try {
                message = Session.Save(() => Store.RebindKeyboard(entry, vk, ctrl, shift, alt)).Message;
            } catch (Exception error) { Refuse(error.Message); return; }  // this mod does not take that key: wait for another one
            Change(ForgeSound.Resolve, "KEYBIND_CHANGE", () => entry.Id + " -> " + entry.DisplayKey, delegate {
                Mark(entry.Id, old, entry.DisplayKey);
                return message;
            });
        }

        void Refuse(string why) {
            refused = why;
            Play(ForgeSound.Warn);
            Try(Draw);
        }

        void Mark(string id, string old, string now) { if (!string.IsNullOrEmpty(id)) changed[id] = old + " → " + now; }

        // The window calls this some seconds after a change: the rows stop saying "Changed".
        public void ForgetChanges() {
            if (changed.Count == 0) return;
            changed.Clear();
            Try(Draw);
        }

        void Change(ForgeSound sound, string kind, Func<string> what, Func<string> save) {
            Try(delegate {
                listening = null;
                changed.Clear();
                string message = Session.Save(save);
                Play(sound);
                if (kind != null) Record(kind, what());
                Session.SyncSettings();
                Draw();
                Host.Say(message, null);
            });
        }

        internal void PickPad(KeybindEntry entry, string button) { Change(ForgeSound.Tab, "KEYBIND_CHANGE", () => entry.Id + " -> " + button, () => Store.RebindGamepad(entry, button).Message); }
        internal void TurnOff(KeybindEntry entry) { Change(ForgeSound.ToggleOff, "KEYBIND_OFF", () => entry.Id, () => Store.DisableEntry(entry).Message); }
        internal void Reset(KeybindEntry entry) { Change(ForgeSound.ToggleOff, "KEYBIND_RESET", () => entry.Id, () => Store.ResetEntry(entry).Message); }
        internal void ResetMod(string mod) { Change(ForgeSound.ToggleOff, "KEYBIND_RESET_MOD", () => mod, () => Store.ResetMod(mod).Message); }

        public void ResetAll() {
            if (!CanResetAll) return;
            Change(ForgeSound.ToggleOff, null, null, delegate {
                string message = Store.ResetAll().Message;
                Record("KEYBIND_RESET_ALL", message);
                return message;
            });
        }

        // Gives one of each clashing pair a free key.
        public void ResolveAll() {
            if (!CanResolve) return;
            Change(ForgeSound.Resolve, null, null, delegate {
                var result = Store.AutoResolveConflicts();
                Record("KEYBIND_AUTORESOLVE", result.Message);
                foreach (var c in result.ChangedEntries) Mark(c.EntryId, c.OldDisplay, c.NewDisplay);
                if (result.ChangedEntries.Count > 0) {  // so the new key can be seen
                    search = "";
                    Show(result.ChangedEntries[0].EntryId, true);
                }
                return result.Message;
            });
        }

        // The key a clash is with: the next row with the same one.
        internal void FollowClash(KeybindEntry entry) {
            var same = Store.Entries.Where(k => k.ConflictGroup == entry.ConflictGroup).ToList();
            if (entry.ConflictGroup > 0) Follow(new ForgeLink { Page = ForgeLink.Hotkeys, Target = Next(entry, same).Id });
        }

        static KeybindEntry Next(KeybindEntry entry, List<KeybindEntry> same) { return same[(same.IndexOf(entry) + 1) % same.Count]; }

        // ---- drawing

        void Draw() {
            readings = Session.KeyReadings;
            var entry = Find(listening);
            if (entry == null) listening = null;
            Capture = entry == null ? null : new HotkeyCapture(this) {
                Title = "Press the new key for " + entry.ModDisplayName + " › " + entry.Label,
                ErrorText = refused, Allowed = entry.KeysText, CanTurnOff = !entry.NeverOff, Offers = OffersOf(entry), Text = "Current key: " + entry.DisplayKey + "  ·  " + entry.IniDisplay + " [" + entry.Section + "] " + entry.Key
                    + (entry.ConflictGroup > 0 && entry.ConflictsWith.Count > 0 ? "  ·  Resolves conflict with: " + string.Join(", ", entry.ConflictsWith.ToArray()) : "")
            };
            int clashes = Ready ? Store.Conflicts.Count : 0;
            Badge = clashes > 0 ? clashes.ToString(CultureInfo.InvariantCulture) : null;
            BadgeTip = clashes > 0 ? clashes + (clashes == 1 ? " active shortcut conflict" : " active shortcut conflicts") : null;
            SummaryText = !Ready ? "0 shortcuts" : Store.Entries.Count(e => e.IsActive) + " active · " + clashes + (clashes == 1 ? " conflict" : " conflicts");
            SummaryTone = clashes > 0 ? Tone.Warn : Tone.Dim;
            CanResolve = clashes > 0;
            CanResetAll = Ready && Store.Entries.Any(e => e.Editable && e.IsModified);
            Conflicts = Ready ? Store.Conflicts.Select(ConflictOf).ToList() : new List<HotkeyConflict>();
            bool searching = !string.IsNullOrWhiteSpace(search);
            var shown = !Ready ? new List<KeybindEntry>() : Store.Entries.Where(e => (ShowDisabled || searching || (e.IsModEnabled && e.IsFeatureEnabled)) && e.Matches(search)).ToList();
            var groups = new List<HotkeyGroup>();
            foreach (var e in shown) {
                if (groups.Count == 0 || groups[groups.Count - 1].Name != e.ModDisplayName) groups.Add(GroupOf(e, groups.Count(g => g.Name == e.ModDisplayName)));
                groups[groups.Count - 1].Drawn.Add(RowOf(e));
            }
            foreach (var group in groups) group.Settle();
            HotkeyRow goal = null;
            if (goalId != null) goal = groups.SelectMany(g => g.Rows).FirstOrDefault(r => r.Id == goalId);
            Shown = goal;
            Groups = Keep(Groups, groups);  // the same list after a changed key: the window keeps its place
            EmptyText = !Ready ? "Choose the game folder to inspect mod shortcuts and resolve conflicts." : shown.Count > 0 ? null
                : searching ? "No shortcuts match \"" + search.Trim() + "\". Press Esc to clear."
                : "No active shortcuts found for enabled mods. Toggle Disabled mods: On to inspect inactive mods.";
            Tell();
        }

        // Keys that cannot be pressed while it waits, or mean something else then.
        IList<KeyOffer> OffersOf(KeybindEntry entry) {
            var list = new List<KeyOffer>();
            foreach (int vk in new[] { Escape, Backspace, 0xA4, 0xA5, 5, 6 })
                if (entry.Takes(vk) && (vk != Escape || entry.IsTripleTap)) list.Add(new KeyOffer(this, vk, vk == Escape ? "Use Esc" : vk == Backspace ? "Use Backspace" : KeyMap.VkToDisplay(vk)));
            return list;
        }

        HotkeyConflict ConflictOf(KeybindConflict clash) {
            var mods = clash.Entries.Select(e => e.ModDisplayName).Distinct().ToArray();
            string who = mods.Length == 1 ? mods[0] + " twice" : string.Join(", ", mods.Take(mods.Length - 1).ToArray()) + " and " + mods[mods.Length - 1];
            return new HotkeyConflict {
                Title = clash.DisplayKey + " is used by " + who,
                Text = "Pressing it sets off " + (clash.Entries.Count == 2 ? "both" : "all of them") + ". Change one here, or let Auto-resolve pick a free key.",
                Choices = clash.Entries.Select(e => new HotkeyChoice {
                    Text = e.Id == listening ? "Press a key\u2026" : "Change " + e.ModDisplayName, Enabled = e.Editable, Listening = e.Id == listening,
                    Tip = e.Editable ? "Click to rebind " + e.ModDisplayName + " · " + e.Label + " away from " + clash.DisplayKey : "This mod's shortcut is read-only — rebind the other mod instead",
                    Run = delegate { Show(e.Id, false); if (e.Format == KeybindFormat.Gamepad) { lit = true; Try(Draw); } else Listen(e.Id); }
                }).ToList()
            };
        }

        HotkeyGroup GroupOf(KeybindEntry e, int before) {
            HotkeyGroup group;
            string mod = e.ModDisplayName, key = mod + "\u001f" + before;
            if (!groupsByKey.TryGetValue(key, out group)) groupsByKey[key] = group = new HotkeyGroup(this, mod);
            group.FileText = string.IsNullOrWhiteSpace(e.IniDisplay) ? null : e.IniDisplay;
            group.Dim = !e.IsModEnabled;
            group.IsOverlay = string.Equals(e.ModKey, "ReShade", StringComparison.OrdinalIgnoreCase) || string.Equals(e.ModKey, "OptiScaler", StringComparison.OrdinalIgnoreCase);
            group.CanReset = Store.Entries.Any(k => k.Editable && k.IsModified && string.Equals(k.ModDisplayName, mod, StringComparison.OrdinalIgnoreCase));
            group.Drawn = new List<HotkeyRow>();
            return group;
        }

        HotkeyRow RowOf(KeybindEntry e) {
            HotkeyRow row;
            string id = e.Id ?? "";
            if (!rowsById.TryGetValue(id, out row)) rowsById[id] = row = new HotkeyRow(this, id);
            row.Entry = e;
            row.IsListening = id == listening;
            row.IsLit = lit && id == goalId;
            string change;
            row.ChangedText = changed.TryGetValue(id, out change) ? change : null;
            row.SetTag(e.ConflictGroup > 0 ? Next(e, Store.Entries.Where(k => k.ConflictGroup == e.ConflictGroup).ToList()) : null);
            row.Settle();
            return row;
        }
    }

    // A key to click instead of pressing it: "Use Esc", "Mouse 4".
    public sealed class KeyOffer {
        readonly HotkeysPage page;
        public string Text { get; private set; }
        public int Vk { get; private set; }
        internal KeyOffer(HotkeysPage page, int vk, string text) { this.page = page; Vk = vk; Text = text; }
        public void Use() { page.Use(Vk); }
    }

    // "Press the new key for ...": while it is there, key presses go to HotkeysPage.PressKey.
    public sealed class HotkeyCapture {
        readonly HotkeysPage page;
        internal HotkeyCapture(HotkeysPage page) { this.page = page; }
        public string Title { get; internal set; }
        public string Text { get; internal set; }
        public string ErrorText { get; internal set; }  // the last key was refused, and why; or null
        public string Allowed { get; internal set; }    // which keys work: "F1–F12, Insert, or Home"
        public IList<KeyOffer> Offers { get; internal set; }
        public bool CanTurnOff { get; internal set; }
        public void TurnOff() { page.PressKey(8, false, false, false); }
        public void Cancel() { page.Cancel(); }
    }

    // Two or more mods on one key.
    public sealed class HotkeyConflict {
        public string Title { get; internal set; }
        public string Text { get; internal set; }
        public IList<HotkeyChoice> Choices { get; internal set; }
    }

    public sealed class HotkeyChoice {
        public string Text { get; internal set; }
        public string Tip { get; internal set; }
        public bool Enabled { get; internal set; }
        public bool Listening { get; internal set; }
        public Action Run { get; internal set; }
    }

    // The keys of one mod.
    public sealed class HotkeyGroup : ViewObject {
        readonly HotkeysPage page;
        internal List<HotkeyRow> Drawn;
        internal HotkeyGroup(HotkeysPage page, string name) { this.page = page; Name = name; Rows = new HotkeyRow[0]; }
        public string Name { get; private set; }
        public string FileText { get; internal set; }  // may be null
        public bool Dim { get; internal set; }         // the mod is off
        public bool IsOverlay { get; internal set; }   // ReShade, OptiScaler
        public string OverlayText { get { return IsOverlay ? "Graphics overlay" : null; } }
        public string OverlayTip { get { return "Graphics overlay shortcut"; } }
        public string OffText { get { return Dim ? "Mod off" : null; } }
        public string OffTip { get { return "This mod is currently disabled in the Mods tab"; } }
        public bool CanReset { get; internal set; }
        public string ResetTip { get { return "Reset all modified shortcuts for " + Name + " back to defaults"; } }
        public IList<HotkeyRow> Rows { get; private set; }
        public void Reset() { if (CanReset) page.ResetMod(Name); }
        internal void Settle() {
            Rows = ForgePage.Keep(Rows, Drawn);
            RaiseIfChanged(FileText, Dim, IsOverlay, CanReset, string.Join("|", Rows.Select(r => r.Id).ToArray()));
        }
    }

    public sealed class HotkeyRow : ViewObject {
        readonly HotkeysPage page;
        internal KeybindEntry Entry;
        internal HotkeyRow(HotkeysPage page, string id) { this.page = page; Id = id; }

        public string Id { get; private set; }
        public string Name { get { return Entry.Label; } }
        public string Tip { get { return Entry.IniDisplay + "  [" + Entry.Section + "] " + Entry.Key + (string.IsNullOrWhiteSpace(Entry.Help) ? "" : " — " + Entry.Help); } }
        bool Clash { get { return Entry.ConflictGroup > 0; } }
        string SameAs { get { return "Same key as " + string.Join(", ", Entry.ConflictsWith.ToArray()); } }
        public string Help { get { return Clash ? SameAs : string.IsNullOrWhiteSpace(Entry.Help) ? null : Entry.Help; } }  // null: no second line
        public bool Dim { get { return !Entry.IsActive && !Entry.IsModEnabled; } }
        public bool CanEdit { get { return Entry.Editable; } }
        public bool IsListening { get; internal set; }
        public bool IsLit { get; internal set; }

        public string KeyText { get { return IsListening ? "Press key…" : Entry.DisplayKey; } }
        public string KeyTip { get { return CanEdit ? "Click to rebind shortcut" : "Read-only shortcut"; } }
        public Tone KeyTone { get { return IsListening ? Tone.Accent : ChangedText != null ? Tone.Good : Clash ? Tone.Warn : Entry.IsActive ? Tone.Normal : Tone.Dim; } }
        public string ListenText { get { return IsListening ? "Cancel" : "Rebind"; } }
        public string ListenTip { get { return IsListening ? (Entry.NeverOff ? "Press Esc to cancel" : "Press Esc to cancel or Backspace to unbind") : "Click then press any keyboard key (" + (Entry.NeverOff ? "" : "Backspace = Off, ") + "Esc = Cancel)"; } }
        public void Listen() { if (!IsPad) page.Listen(Id); }

        // A controller button is picked from a list instead.
        public bool IsPad { get { return Entry.Format == KeybindFormat.Gamepad && Entry.Editable; } }
        IList<string> PadValues {
            get {
                var list = KeyMap.GamepadChoices.ToList();
                if (KeyMap.NormalizeGamepad(Entry.RawValue).Length > 0 && !list.Contains(Entry.RawValue, StringComparer.OrdinalIgnoreCase)) list.Add(Entry.RawValue);
                return list;
            }
        }
        public IList<string> PadButtons { get { return PadValues.Select(b => KeybindStore.PadText(Entry, b)).ToList(); } }  // as KeyText shows them
        public int PadSelected { get { return PadValues.ToList().FindIndex(b => string.Equals(b, KeyMap.NormalizeGamepad(Entry.RawValue).Length == 0 ? "None" : Entry.RawValue, StringComparison.OrdinalIgnoreCase)); } }
        public void PickPad(int index) {
            var list = PadValues;
            if (IsPad && index >= 0 && index < list.Count && index != PadSelected) page.PickPad(Entry, list[index]);
        }

        public bool CanTurnOff { get { return CanEdit && Entry.IsActive && !Entry.NeverOff; } }
        public string TurnOffTip { get { return IsPad ? "Turn off / unbind this gamepad shortcut" : "Turn off / unbind this shortcut"; } }
        public void TurnOff() { if (CanTurnOff) page.TurnOff(Entry); }
        public bool CanReset { get { return CanEdit && Entry.IsModified; } }
        public string ResetTip { get { return "Reset to default (" + Entry.DefaultValue + ")"; } }
        public void Reset() { if (CanReset) page.Reset(Entry); }

        public string ChangedText { get; internal set; }  // "F10 → F9" after a change, until ForgetChanges
        public string TagText { get; private set; }       // the small label behind the name, or null
        public string TagTip { get; private set; }
        public Tone TagTone { get; private set; }
        public bool TagIsLink { get; private set; }       // a click goes to the other row with this key
        public void FollowTag() { if (TagIsLink) page.FollowClash(Entry); }

        internal void SetTag(KeybindEntry other) {
            TagIsLink = false;
            TagTone = Tone.Dim;
            TagText = TagTip = null;
            if (IsListening) { TagText = "Listening — press key"; TagTip = "Press any key now to bind " + Entry.ModDisplayName + " · " + Entry.Label; TagTone = Tone.Accent; }
            else if (ChangedText != null) { TagText = "Changed · " + ChangedText; TagTip = "Automatically updated to resolve shortcut conflict"; TagTone = Tone.Good; }
            else if (other != null) {
                TagText = "Conflict";
                TagTip = SameAs + ". Click to go to " + other.ModDisplayName + " (" + other.Label + ").";
                TagTone = Tone.Warn;
                TagIsLink = true;
            }
            else if (!Entry.IsModEnabled) { TagText = "Mod off"; TagTip = "Mod is turned off"; }
            else if (!Entry.IsFeatureEnabled) { TagText = "Feature off"; TagTip = "Hotkey toggle is disabled in INI"; }
            else if (Entry.Format == KeybindFormat.Gamepad) { TagText = "Gamepad"; TagTip = "Controller shortcut"; }
        }

        internal void Settle() { RaiseIfChanged(Name, Tip, Help, Dim, KeyText, KeyTone, IsPad, Entry.RawValue, CanEdit, CanTurnOff, CanReset, ResetTip, TagText, TagTip, IsLit); }
    }
}
