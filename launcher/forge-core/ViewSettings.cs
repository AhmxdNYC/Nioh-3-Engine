using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Shrine {
    // The Settings page: the mods on the left, and one line per setting of the page that is picked. Changes are saved at once.
    public sealed class SettingsPage : ForgePage {
        const string Loose = "Installed Mods";   // mods with one page of their own: no group around it
        const string AllSections = "__ALL__";

        string search = "", selected, openMod, openSection;  // openSection: the one that is picked on a page with section buttons
        readonly Dictionary<string, string> sectionOf = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, int> pictureOf = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, SettingsNav> navById = new Dictionary<string, SettingsNav>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, SettingRow> rowsById = new Dictionary<string, SettingRow>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, SettingsGroup> groupsByKey = new Dictionary<string, SettingsGroup>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, string> errors = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);  // what was wrong with the last input of a row
        internal bool GameRuns;                  // asked once per drawing: listing the running programs for every row is slow
        int readings;

        public SettingsPage(ForgeSession session, IForgeHost host) : base(session, host) {
            Nav = new SettingsNav[0];
            Sections = new NavItem[0];
            Groups = new SettingsGroup[0];
            session.Opened += delegate { WriteMoved(); selected = null; openMod = null; Try(Draw); };
            session.ModsChanged += delegate { Try(Draw); };
            Draw();
        }

        public bool Ready { get { return Session.Ready && Session.Settings != null; } }
        public bool Advanced { get; private set; }
        public string AdvancedText { get { return Advanced ? "Advanced: On" : "Advanced: Off"; } }
        public string Title { get; private set; }
        public string IniText { get; private set; }       // the file these settings are in, or how many matches a search has
        public string CountText { get; private set; }
        public string EmptyText { get; private set; }     // said instead of a list, or null
        public string OffNote { get; private set; }       // why these settings do nothing in the game now (then the rows are dim), or null
        public bool CanReset { get; private set; }
        public string ResetText { get { return openSection != null ? "Reset section" : "Reset page"; } }
        public string ResetTip { get { return openSection != null ? "Reset the settings of " + openSection + " to default, also the advanced ones" : "Reset every setting of this page to default, also the advanced ones"; } }
        public bool CanResetPage { get { return CanReset && openSection != null; } }  // ResetPage does more than Reset
        public IList<SettingsNav> Nav { get; private set; }
        public IList<NavItem> Sections { get; private set; }  // the buttons over a long page; empty when there are none
        public IList<SettingsGroup> Groups { get; private set; }
        public bool CanOpenFile { get; private set; }     // the settings file is there
        public ChartView Chart { get; private set; }      // pages that are pictures; null for the others

        public string Search {
            get { return search; }
            set {
                value = value ?? "";
                if (value == search) return;
                search = value;
                Try(Draw);
            }
        }

        public void SetAdvanced(bool on) { Advanced = on; Try(Draw); }

        // Reads the files again: the game's own menu and the Hotkeys page write the same ones.
        public void Refresh() { Try(delegate { errors.Clear(); Session.SyncSettings(); Draw(); }); }

        public bool RefreshIfChanged() {
            if (!Ready || (!Session.SettingsAreOld && Session.SettingsReadings == readings)) return false;
            Refresh();
            return true;
        }

        // Goes to a page by its id (ForgeLink.Target).
        public void Select(string id) {
            var hit = Ready ? Session.Settings.Categories.FirstOrDefault(c => c.Id == id) : null;
            selected = id;
            search = "";
            if (hit != null && !IsLoose(hit)) openMod = hit.Group;
            Try(Draw);
        }

        // Makes sure the row of a setting is on screen (ForgeLink.Files): its page and section, and Advanced when it is one of those.
        // The window scrolls to it and lights it up.
        public void Reveal(string rowId) {
            string[] part = (rowId ?? "").Split('\u001f');
            var page = Ready && part.Length == 3 ? Session.Settings.Categories.FirstOrDefault(c => c.Id == part[0]) : null;
            var item = page == null ? null : page.Items.FirstOrDefault(i => IdOf(page, i) == rowId);
            if (item == null) return;
            if (item.Experimental) Advanced = true;
            string section;
            if (!sectionOf.TryGetValue(page.Id, out section) || section != AllSections) sectionOf[page.Id] = SettingsStore.SectionOf(item);
            Select(page.Id);
        }

        public void OpenFile() {
            var page = Current();
            if (page != null && CanOpenFile) Host.Open(new ForgeLink { Page = ForgeLink.Document, Target = page.IniPath });
        }

        SettingCategory Current() { return Ready ? Session.Settings.Categories.FirstOrDefault(c => c.Id == selected) : null; }

        public void PickSection(string id) {
            if (selected == null) return;
            sectionOf[selected] = id;
            Play(ForgeSound.Tab);
            Try(Draw);
        }

        // Resets what the button says: the open section, or the page when it has no section buttons or shows all of them.
        public void Reset() { if (CanReset) AskReset(openSection); }
        public void ResetPage() { if (CanReset) AskReset(null); }

        void AskReset(string section) {
            var page = Current();
            if (page == null) return;
            var plan = SettingsStore.PlanReset(page, section, Shows);
            if (plan.Items.Count == 0) { Host.Say(plan.NothingText, null); return; }
            Host.Ask(new ForgeQuestion { Title = plan.Title, Text = plan.Text, Yes = "Reset " + plan.Items.Count + (plan.Items.Count == 1 ? " setting" : " settings"), Tone = Tone.Danger }, delegate(ForgeAnswer answer) {
                if (answer != null && answer.Yes) Change(null, ForgeSound.ToggleOff, "SETTING_RESET", plan.Name, () => Session.Settings.Reset(plan));
            });
        }

        // Every mod at once, from the More menu. SettingsResetAll says what is left alone.
        public void ResetAllMods() {
            if (!Ready) { Host.Say("Choose the game folder first.", null); return; }
            Refresh();  // the game's own menu writes the same files
            ResetAllPlan plan;
            try { plan = SettingsResetAll.Plan(Session.Settings, Session.Library, Session.Keybinds); }
            catch (Exception error) { Failed(error); return; }
            if (plan.Count == 0) { Host.Say("All mods already have their default settings.", null); return; }
            Host.Ask(new ForgeQuestion { Title = "Reset all mods?", Text = plan.Text, Yes = "Reset " + plan.CountText, Tone = Tone.Danger }, delegate(ForgeAnswer answer) {
                if (answer == null || !answer.Yes) return;
                Change(null, ForgeSound.ToggleOff, "SETTING_RESET_ALL", plan.CountText + " of " + plan.ModsText, delegate {
                    try { return SettingsResetAll.Run(Session.Settings, plan); } finally { Session.SyncSettings(); }
                });
            });
        }

        // ---- the list on the left

        static bool IsLoose(SettingCategory c) { return string.Equals(c.Group, Loose, StringComparison.OrdinalIgnoreCase); }
        bool Searching { get { return !string.IsNullOrWhiteSpace(search); } }
        bool Shows(SettingItem item) { return item.Shown(Advanced) && (!Searching || item.Matches(search)); }
        static bool HasPictures(SettingCategory c) { return c.ChartFiles != null && c.ChartFiles.Count > 0; }
        int CountOf(SettingCategory c) { return HasPictures(c) ? c.ChartFiles.Count : c.Items.Count(Shows); }

        bool ShowsPage(SettingCategory c) {
            if (c.Items.Any(Shows)) return true;
            if (!HasPictures(c)) return false;
            string word = search.Trim();
            return !Searching || (c.Group ?? "").IndexOf(word, StringComparison.OrdinalIgnoreCase) >= 0 || c.ChartFiles.Any(f => f.Item1.IndexOf(word, StringComparison.OrdinalIgnoreCase) >= 0);
        }

        internal void Pick(SettingsNav nav) {
            Play(ForgeSound.Tab);
            search = "";
            if (nav.HasPages) {
                bool close = string.Equals(openMod, nav.Name, StringComparison.OrdinalIgnoreCase);
                openMod = close ? "" : nav.Name;
                if (!close && !nav.PageIds.Contains(selected)) selected = nav.PageIds[0];
            } else {
                if (nav.IsMod) openMod = "";
                selected = nav.PageIds[0];
            }
            Try(Draw);
        }

        SettingsNav NavOf(string id, string name, List<SettingCategory> pages, bool isMod) {
            SettingsNav nav;
            if (!navById.TryGetValue(id, out nav)) navById[id] = nav = new SettingsNav(this, id);
            nav.IsMod = isMod;
            nav.Name = name;
            nav.PageIds = pages.Select(c => c.Id).ToList();
            nav.HasPages = isMod && pages.Count > 1;
            nav.Count = pages.Sum(c => CountOf(c)).ToString(CultureInfo.InvariantCulture);
            nav.Open = nav.HasPages && (Searching || string.Equals(openMod, name, StringComparison.OrdinalIgnoreCase));
            nav.Selected = !Searching && !nav.HasPages && nav.PageIds[0] == selected;
            nav.HasSelected = !Searching && nav.PageIds.Contains(selected);
            nav.Pages = Keep(nav.Pages, nav.Open ? pages.Select(c => NavOf("page:" + c.Id, c.Name, new List<SettingCategory> { c }, false)).ToList() : new List<SettingsNav>());
            nav.Settle();
            return nav;
        }

        // ---- drawing

        void Draw() {
            Title = "Settings";
            IniText = "";
            CountText = "0 settings";
            EmptyText = OffNote = openSection = null;
            CanReset = CanOpenFile = false;
            Chart = null;
            var groups = new List<SettingsGroup>();
            var sections = new List<NavItem>();
            var nav = new List<SettingsNav>();
            if (!Ready) EmptyText = "Choose the game folder to view and edit mod settings.";
            else {
                readings = Session.SettingsReadings;
                GameRuns = LiveBridge.IsGameRunning();
                var pages = Session.Settings.Categories.Where(ShowsPage).ToList();
                if (pages.Count > 0 && !Searching && !pages.Any(c => c.Id == selected)) selected = pages[0].Id;
                var current = pages.FirstOrDefault(c => c.Id == selected);
                if (openMod == null && current != null && !IsLoose(current)) openMod = current.Group;
                foreach (var mod in pages.GroupBy(c => IsLoose(c) ? c.Name : c.Group, StringComparer.OrdinalIgnoreCase)) nav.Add(NavOf("mod:" + mod.Key, mod.Key, mod.ToList(), true));
                int total = Session.Settings.Categories.Sum(c => c.Items.Count(i => i.Shown(Advanced)));
                if (Searching) DrawHits(groups, total);
                else if (current != null) DrawPage(current, groups, sections, total);
            }
            Nav = Keep(Nav, nav);
            Sections = sections;
            Groups = Keep(Groups, groups);  // the same list after a changed value: the window keeps its place
            Tell();
        }

        void DrawHits(List<SettingsGroup> groups, int total) {
            int hits = 0;
            List<Mod> mods = null;
            try { mods = Session.Library.Read(); } catch { }
            foreach (var page in Session.Settings.Categories) {
                var rows = page.Items.Where(Shows).Select(i => RowOf(page, i)).ToList();
                hits += rows.Count;
                if (rows.Count > 0) groups.Add(GroupOf("hits:" + page.Id, page.Group + " › " + page.Name + "  (" + page.IniDisplay + ")", Tone.Dim, ModFacts.OffNote(page, mods), rows));
            }
            Title = "Search results for \"" + search.Trim() + "\"";
            IniText = hits + (hits == 1 ? " match" : " matches");
            CountText = hits + " of " + total + " settings";
            if (hits == 0) EmptyText = "No settings match \"" + search.Trim() + "\". Try toggling Advanced: On or press Esc to clear.";
        }

        void DrawPage(SettingCategory page, List<SettingsGroup> groups, List<NavItem> sections, int total) {
            Title = IsLoose(page) ? page.Name : page.Group + "  ›  " + page.Name;
            IniText = page.IniDisplay;
            // report #304: settings of a mod that is off, or that needs a mod that is off, do nothing in the game
            try { OffNote = ModFacts.OffNote(page, Session.Library.Read()); } catch { OffNote = null; }
            CanOpenFile = !string.IsNullOrEmpty(page.IniPath) && File.Exists(page.IniPath);
            if (HasPictures(page)) {
                CountText = page.ChartFiles.Count + (page.ChartFiles.Count == 1 ? " chart" : " charts");
                DrawChart(page);
                return;
            }
            var items = page.Items.Where(Shows).ToList();
            var shown = items;
            var names = items.Select(SettingsStore.SectionOf).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            string section = null;
            if (names.Count >= 2 && items.Count > 24) {  // a long page (17 weapons in one file) gets a button per section
                if (!sectionOf.TryGetValue(page.Id, out section) || (section != AllSections && !names.Contains(section, StringComparer.OrdinalIgnoreCase))) sectionOf[page.Id] = section = names[0];
                foreach (string name in names) sections.Add(new NavItem { Id = name, Name = name, Selected = name.Equals(section, StringComparison.OrdinalIgnoreCase) });
                sections.Add(new NavItem { Id = AllSections, Name = "All (" + items.Count + ")", Selected = section == AllSections });
                if (section != AllSections) shown = items.Where(i => SettingsStore.SectionOf(i).Equals(section, StringComparison.OrdinalIgnoreCase)).ToList();
            }
            CountText = shown.Count + " shown · " + (section != null ? items.Count + " in file · " : "") + total + " total";
            CanReset = shown.Any(i => i.Kind != SettingKind.Manual);
            bool all = section == AllSections;
            openSection = all ? null : section;
            if (shown.Count == 0) return;
            foreach (var part in all ? shown.GroupBy(SettingsStore.SectionOf, StringComparer.OrdinalIgnoreCase).ToList() : shown.GroupBy(i => "").ToList())
                groups.Add(GroupOf("page:" + page.Id + "\u001f" + (all ? part.Key : section), all ? part.Key : null, Tone.Accent, OffNote, part.Select(i => RowOf(page, i)).ToList()));
        }

        SettingsGroup GroupOf(string key, string title, Tone tone, string offNote, List<SettingRow> rows) {
            SettingsGroup group;
            if (!groupsByKey.TryGetValue(key, out group)) groupsByKey[key] = group = new SettingsGroup();
            group.Title = title;
            group.Tone = tone;
            group.OffNote = offNote;
            group.Rows = Keep(group.Rows, rows);
            group.Settle();
            return group;
        }

        void DrawChart(SettingCategory page) {
            int index;
            if (!pictureOf.TryGetValue(page.Id, out index) || index < 0 || index >= page.ChartFiles.Count) index = 0;
            Chart = new ChartView {
                Pictures = page.ChartFiles.Select((f, i) => new NavItem { Id = i.ToString(CultureInfo.InvariantCulture), Name = f.Item1, Selected = i == index }).ToList(), Picture = page.ChartFiles[index].Item2, ErrorText = File.Exists(page.ChartFiles[index].Item2) ? null : "The picture " + ForgePath.Name(page.ChartFiles[index].Item2) + " is not there any more.",
                OnOpen = delegate(string file) { Host.Open(new ForgeLink { Page = ForgeLink.Document, Target = file }); },
                OnPick = delegate(int i) { pictureOf[page.Id] = i; Play(ForgeSound.Tab); Try(Draw); }
            };
        }

        static string IdOf(SettingCategory page, SettingItem item) { return page.Id + "\u001f" + item.Section + "\u001f" + item.Key; }

        SettingRow RowOf(SettingCategory page, SettingItem item) {
            string id = IdOf(page, item);
            SettingRow row;
            if (!rowsById.TryGetValue(id, out row)) rowsById[id] = row = new SettingRow(this, id);
            row.Item = item;
            string error;
            row.ErrorText = errors.TryGetValue(id, out error) ? error : null;
            row.HotkeyId = Session.Keybinds == null ? null : Session.Keybinds.Entries.Where(k => string.Equals(k.IniPath, item.IniPath, StringComparison.OrdinalIgnoreCase)
                && string.Equals(k.Section, item.Section, StringComparison.OrdinalIgnoreCase) && string.Equals(k.Key, item.Key, StringComparison.OrdinalIgnoreCase)).Select(k => k.Id).FirstOrDefault();
            row.Settle();
            return row;
        }

        // Saves something, then shows and says how it went. What is wrong with an input stays under its row until the next try.
        internal void Change(SettingRow row, ForgeSound sound, string kind, string what, Func<SaveOutcome> save) {
            if (moving != null && (row == null || moving.Row != row.Id || kind != Moving)) WriteMoved();
            if (row != null) errors.Remove(row.Id); else errors.Clear();
            string message;
            try {
                message = Session.Save(save).Message;
                Play(sound);
                if (kind == Moving) Moved(row, what); else if (kind != null) Record(kind, what);
            } catch (Exception error) {
                if (row != null) errors[row.Id] = error.Message;
                Try(Draw);
                Failed(error);
                return;
            }
            Try(delegate { Draw(); Session.RaiseSettingsChanged(); });
            Host.Say(message, null);
        }

        // A slider or a number with + and -: many small changes, one line in the activity log when it has stood still for a second.
        internal const string Moving = "MOVING";
        sealed class MovedNumber { public string Row, Root, From, To; public DateTime At; }
        MovedNumber moving;

        void Moved(SettingRow row, string what) {
            moving = moving ?? new MovedNumber { Row = row.Id, Root = Session.Root, From = row.LogBefore };
            moving.To = what;
            moving.At = DateTime.UtcNow;
        }

        internal void Tick(DateTime now) { if (moving != null && (now - moving.At).TotalSeconds >= 1) WriteMoved(); }

        internal void WriteMoved() {
            var done = moving;
            moving = null;
            if (done != null && done.To != done.From) ActivityLog.Record(done.Root, "SETTING_CHANGE", done.To);
        }

        internal void Refuse(SettingRow row, string why) {
            errors[row.Id] = why;
            Play(ForgeSound.Warn);
            Try(Draw);
        }

        internal ForgeSession Opened { get { return Session; } }
    }

    // A mod in the list on the left, or one of its pages.
    public sealed class SettingsNav : ViewObject {
        readonly SettingsPage page;
        internal IList<string> PageIds;
        internal bool IsMod;
        internal SettingsNav(SettingsPage page, string id) { this.page = page; Id = id; Pages = new SettingsNav[0]; }
        public string Id { get; private set; }
        public string Name { get; internal set; }
        public string Count { get; internal set; }
        public bool HasPages { get; internal set; }     // opens and closes; a click on the others shows them
        public bool Open { get; internal set; }
        public bool Selected { get; internal set; }
        public bool HasSelected { get; internal set; }  // it, or one of its pages
        public IList<SettingsNav> Pages { get; internal set; }  // only filled while it is open
        public void Pick() { page.Pick(this); }
        internal void Settle() { RaiseIfChanged(Name, Count, HasPages, Open, Selected, HasSelected, string.Join("|", Pages.Select(p => p.Id).ToArray())); }
    }

    public sealed class SettingsGroup : ViewObject {
        internal SettingsGroup() { Rows = new SettingRow[0]; }
        public string Title { get; internal set; }    // null: only the rows
        public Tone Tone { get; internal set; }
        public string OffNote { get; internal set; }  // these settings do nothing now, and why: dim its rows; or null
        public IList<SettingRow> Rows { get; internal set; }
        internal void Settle() { RaiseIfChanged(Title, OffNote, string.Join("|", Rows.Select(r => r.Id).ToArray())); }
    }

    // A page of pictures (the Skill Mod's charts). How far it is zoomed in is the window's own business.
    public sealed class ChartView {
        internal Action<int> OnPick;
        internal Action<string> OnOpen;
        internal string Picture;
        public IList<NavItem> Pictures { get; internal set; }
        public string FilePath { get { return Picture; } }
        public string ErrorText { get; internal set; }     // why there is no picture, or null
        public Stream OpenPicture() { return new FileStream(Picture, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); }
        public void OpenFile() { OnOpen(Picture); }          // in the PC's own picture viewer
        public void Pick(int index) { if (index >= 0 && index < Pictures.Count) OnPick(index); }
    }

    // One setting. Kind says which control it gets, and which of the members below count.
    public sealed class SettingRow : ViewObject {
        readonly SettingsPage page;
        internal SettingItem Item;
        internal SettingRow(SettingsPage page, string id) { this.page = page; Id = id; }

        public string Id { get; private set; }
        public string Name { get { return Item.Label; } }
        string FileKey { get { return "[" + Item.Section + "] " + Item.Key; } }
        public string Tip { get { return FileKey + (string.IsNullOrWhiteSpace(Item.Help) ? "" : " — " + Item.Help); } }
        public string Help { get { return page.Advanced ? Tip : string.IsNullOrWhiteSpace(Item.Help) ? null : Item.Help; } }  // null: no second line
        public SettingKind Kind { get { return Item.Kind; } }

        bool Live { get { return Item.Apply == ApplyMode.Live; } }
        public string TagText { get { return Live ? "LIVE" : page.GameRuns ? "NEXT LAUNCH" : null; } }
        public string TagTip { get { return Live ? Item.ApplyNote + " while Nioh 3 is running" : "Game is running — takes effect on next launch"; } }
        public Tone TagTone { get { return Live ? Tone.Good : Tone.Dim; } }
        public bool IsAdvanced { get { return Item.Experimental; } }
        public string AdvancedTip { get { return "Advanced / experimental setting"; } }

        public bool CanChange { get { return Kind != SettingKind.Manual; } }
        public string WhyNot { get { return CanChange ? null : HotkeyId != null ? "This key is changed on the Hotkeys page." : "Mod Forge only shows this one. Change it in " + Item.IniDisplay + "."; } }
        internal string HotkeyId;
        public string LinkText { get { return HotkeyId != null ? "Open in Hotkeys" : null; } }  // where it is changed too, or null
        public void FollowLink() { if (HotkeyId != null) page.Follow(new ForgeLink { Page = ForgeLink.Hotkeys, Target = HotkeyId }); }
        public string ErrorText { get; internal set; }    // what was wrong with the last input; the old value stays. Or null

        // Toggle
        public bool On { get { return Item.IsToggleOn(); } }
        public void Toggle() {
            if (Kind != SettingKind.Toggle) return;
            bool on = On;
            Save(on ? Item.ToggleFalseRaw ?? "0" : Item.ToggleTrueRaw ?? "1", on ? ForgeSound.ToggleOff : ForgeSound.ToggleOn, "SETTING_CHANGE");
        }

        // Choice. A value that is not in the list is shown as the last one.
        List<SettingChoice> All {
            get {
                var list = Item.Choices.ToList();
                if (!string.IsNullOrEmpty(Item.Value) && !list.Any(c => string.Equals(c.Raw, Item.Value, StringComparison.OrdinalIgnoreCase))) list.Add(new SettingChoice { Raw = Item.Value, Label = Item.Value });
                return list;
            }
        }
        public IList<string> Values { get { return All.Select(c => c.Label).ToList(); } }
        public int Selected { get { return All.FindIndex(c => string.Equals(c.Raw, Item.Value, StringComparison.OrdinalIgnoreCase)); } }  // -1: nothing
        public void Pick(int index) {
            var all = All;
            if (Kind == SettingKind.Choice && index >= 0 && index < all.Count && index != Selected) Save(all[index].Raw, ForgeSound.Tab, "SETTING_CHANGE");
        }

        // A colour: what it looks like now, as ForgeColors says (0xRRGGBB or None). Its three sliders are parts of it.
        public int Swatch { get { return Item.Swatch; } }
        public bool IsPart { get { return Item.ColorOf != null; } }

        // Number
        public double Min { get { return Item.Lo; } }
        public double Max { get { return Item.Hi; } }
        public double Step { get { return Item.Step > 0 ? Item.Step : 1; } }
        double Fit(double value) { return Math.Max(Item.Lo, Math.Min(Item.Hi, value)); }
        public double Number {
            get {
                double now;
                if (!double.TryParse(Item.Value, NumberStyles.Float, CultureInfo.InvariantCulture, out now)) double.TryParse(Item.DefaultValue, NumberStyles.Float, CultureInfo.InvariantCulture, out now);
                return Fit(now);
            }
        }
        public string TextOf(double value) { return SettingsStore.FormatNumber(Item, value); }  // while a slider is being dragged
        public void SetNumber(double value) {
            if (Kind == SettingKind.Number && value == Number) RaiseChanged();  // let go where it was: a value the slider cannot show stays too
            else Put(value);
        }
        void Put(double value) {
            if (Kind != SettingKind.Number) return;
            string text = TextOf(Fit(value));
            if (text != Item.Value) Save(text, ForgeSound.Tab, SettingsPage.Moving);
            RaiseChanged();  // also when nothing changed: the slider goes back to where the value is
        }
        public void StepBy(int steps) { SetNumber(Number + steps * Step); }

        // Text, and what every kind shows as text
        public string Text { get { return Kind == SettingKind.Number && !Item.KindGuessed ? TextOf(Number) : Kind == SettingKind.Text || Kind == SettingKind.Number ? Item.Value ?? "" : Item.DisplayValue(); } }
        public string TextTip { get { return Kind == SettingKind.Text ? "Type a new value and press Enter or click away to save" : Kind == SettingKind.Manual ? "Edit directly in " + Item.IniDisplay : null; } }
        public void SetText(string text) {  // a number can be typed too
            text = (text ?? "").Trim();
            double typed = 0;
            bool number = Kind == SettingKind.Number && SettingsStore.IsNumber(text.Replace(',', '.'), out typed);
            if (number) text = text.Replace(',', '.');
            if (Kind == SettingKind.Text || Kind == SettingKind.Number && Item.KindGuessed) { if (text != (Item.Value ?? "").Trim()) Save(text, ForgeSound.Tab, "SETTING_CHANGE"); }
            else if (number) { Item.Reach(typed); Put(typed); }
            else if (Kind == SettingKind.Number) page.Refuse(this, "\"" + text + "\" is not a number." + Range);
            RaiseChanged();  // the box goes back to the value there is
        }

        string Range {  // what is stated of it
            get {
                return Item.LoGuessed && Item.HiGuessed ? "" : Item.HiGuessed ? " It starts at " + TextOf(Min) + "." : Item.LoGuessed ? " It ends at " + TextOf(Max) + "."
                    : " It goes from " + TextOf(Min) + " to " + TextOf(Max) + ".";
            }
        }

        public bool CanReset { get { return Kind != SettingKind.Manual && Item.IsModified; } }
        public string ResetTip { get { return "Reset " + Item.Label + " to default (" + Item.DefaultValue + ")"; } }
        public void Reset() {
            var item = Item;
            if (CanReset) page.Change(this, ForgeSound.ToggleOff, "SETTING_RESET_ITEM", item.Section + "." + item.Key + "=" + item.DefaultValue, () => page.Opened.Settings.ResetItem(item));
        }

        internal string LogBefore { get; private set; }  // the line for the value before the last change
        void Save(string value, ForgeSound sound, string kind) {
            var item = Item;
            string name = item.Section + "." + item.Key + "=";
            LogBefore = name + item.Value;
            page.Change(this, sound, kind, name + value, () => page.Opened.Settings.SetValue(item, value));
        }

        internal void Settle() { RaiseIfChanged(Name, Help, Tip, Kind, Swatch, IsPart, TagText, TagTip, IsAdvanced, Item.Value, Text, Min, Max, Step, CanReset, ResetTip, ErrorText, HotkeyId, string.Join("|", Values.ToArray())); }
    }
}
