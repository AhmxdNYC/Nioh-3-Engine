using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;

namespace Shrine {
    // The Mods page: the lists of the sidebar, groups that open and close, one line per mod. Reading is here; what a click does is in
    // ViewModActions.cs, the menus in ViewModMenus.cs, and what is under a mod's line in ViewModDetails.cs.
    // Slow work runs beside the window's thread, with BusyText set.
    public sealed partial class ModsPage : ForgePage {
        // Runs slow work beside the window's thread. A test, or a window that wants to wait, runs it right away.
        public Action<Action> Worker = work => ThreadPool.QueueUserWorkItem(delegate { work(); });

        // ---- read from the disk by Refresh
        List<Mod> mods = new List<Mod>();
        List<Category> categories = new List<Category>();  // null: the library layout cannot be read
        CompatReport compat = new CompatReport();
        Dictionary<string, List<ModProblem>> problems = new Dictionary<string, List<ModProblem>>(StringComparer.OrdinalIgnoreCase);
        int loaderNotices;   // problems with the loader files, not with one mod
        readonly List<string> clashing = new List<string>(), clashes = new List<string>();  // mods with two copies; these, the loader files and mods for an older game
        bool outfitsSeen;    // the outfit list was looked at once: open at the start while it is empty
        int readCount;       // which reading the details of a row belong to
        string readState;
        readonly HashSet<string> hiddenNotices = new HashSet<string>();

        // ---- what the player opened and picked
        string search = "", filter = "all", category;
        bool viewForcesOpen;  // a search or a filtered list opens its groups by itself
        readonly HashSet<string> openGroups = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<string> closedInView = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // closed again by hand in such a list
        readonly HashSet<string> closedParts = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<string> openDetails = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly HashSet<string> bodyTabs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // outfits whose Body tab was open last

        // ---- the objects on screen, kept for as long as the page lives
        readonly Dictionary<string, ModGroup> groupsByKey = new Dictionary<string, ModGroup>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, ModPart> partsByKey = new Dictionary<string, ModPart>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, ModRow> rowsByFile = new Dictionary<string, ModRow>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, int> detailsRead = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, NavItem> navByName = new Dictionary<string, NavItem>(StringComparer.OrdinalIgnoreCase);
        HashSet<string> passing = new HashSet<string>(StringComparer.OrdinalIgnoreCase);  // passes the search and filter, even in a closed group

        public ModsPage(ForgeSession session, IForgeHost host) : base(session, host) {
            Notices = new ModNotice[0];
            Groups = new ModGroup[0];
            Categories = new NavItem[0];
            Filters = new[] {
                new NavItem { Id = "all", Name = "All mods", Icon = "Layers" }, new NavItem { Id = "on", Name = "Active", Icon = "Check" },
                new NavItem { Id = "off", Name = "Disabled", Icon = "Ban" }, new NavItem { Id = "attention", Name = "Needs attention", Icon = "Warn" }
            };
            Session.Opened += Refresh;
            Draw();
        }

        public bool Ready { get { return Session.Ready; } }
        public string BusyText { get; private set; }       // "Bringing in mods...", or null
        public string Title { get; private set; }
        public string CountText { get; private set; }      // "9 of 21 active", or "3 of 21 mods" while something is filtered
        public string FooterText { get; private set; }
        public string EmptyText { get; private set; }      // said instead of an empty list, or null
        public string FixNote { get; private set; }        // what the last reading repaired in the loader files, or null
        public IList<NavItem> Filters { get; private set; }
        public IList<NavItem> Categories { get; private set; }
        public IList<ModNotice> Notices { get; private set; }
        public bool ShowNotices { get { return filter == "attention" && Notices.Count > 0; } }
        public IList<ModGroup> Groups { get; private set; }
        public string ClashingMods { get { return clashing.Count == 0 ? null : string.Join("; ", clashing.ToArray()); } }
        public string ClashText { get { return clashes.Count == 0 ? null : string.Join("; ", clashes.ToArray()); } }  // said at the launch button
        public bool CanPlay { get { return Ready; } }
        public string PlayTip { get; private set; }
        public bool CanInstall { get { return Ready && BusyText == null; } }
        public bool CanToggleAll { get; private set; }
        public string ToggleAllText { get; private set; }
        public string ToggleAllTip { get; private set; }
        public bool CanExpand { get; private set; }
        public string ExpandAllText { get; private set; }
        public bool CanShowDetails { get; private set; }
        public string AllDetailsText { get; private set; }
        public bool ShowDropBox { get; private set; }
        public string MenuKeyText { get; private set; }    // the key of the menu in the game ("F10 or Start ×3"); null when it is not installed
        public string MenuKeyTip { get; private set; }

        public string Search {
            get { return search; }
            set {
                value = value ?? "";
                if (value == search) return;
                search = value;
                closedInView.Clear();  // a group closed by hand must not hide what the next search finds
                Try(Draw);
                if (value.Length > 0 && Searched != null) Searched();
            }
        }
        internal event Action Searched;  // something is looked for: the shell brings this page onto the screen

        // all, on, off or attention
        public void SetFilter(string id) {
            id = (id ?? "").ToLowerInvariant();
            filter = Filters.Any(f => f.Id == id) ? id : "all";
            category = null;
            closedInView.Clear();
            ForgeAudio.Play(ForgeSound.Tab);
            Refresh();
        }

        public void SetCategory(string name) {
            filter = "all";
            category = name;
            closedInView.Clear();
            ForgeAudio.Play(ForgeSound.Tab);
            Refresh();
        }

        // Reads everything again. Does nothing while slow work runs: that ends with a reading of its own.
        public void Refresh() {
            if (BusyText != null) return;
            Try(delegate { Read(); Draw(); });
        }

        // A hotkey or a setting changed on another page, or in the game: its warning may be gone.
        public bool RefreshIfChanged() {
            if (!Ready || BusyText != null || State() == readState) return false;
            Refresh();
            return true;
        }

        string State() {
            return Session.DiskSignature() + "|" + (Session.Keybinds == null ? "" : string.Join(",", Session.Keybinds.Entries.Where(k => k.ConflictGroup > 0).Select(k => k.Id + "=" + k.CanonicalKey).ToArray()));
        }

        // ---- reading

        void Read() {
            readCount++;
            loaderNotices = 0;
            FixNote = null;
            var notices = new List<ModNotice>();
            var library = Session.Library;
            mods = library != null ? library.Read() : new List<Mod>();
            compat = new CompatReport();
            categories = new List<Category>();
            IList<Clash> loaderClashes = new Clash[0];
            if (library != null) {
                string twoLoaders = Session.Prefs.AutoFixLoader && !LiveBridge.IsGameRunning() ? ParkSecondLoader(library) : null;
                compat = ModCompat.InspectAll(library.Root, mods);
                if (Session.Prefs.AutoFixLoader) {
                    FixReport fix = ClashReport.Apply(library.Root);
                    if (fix != null) {
                        FixNote = fix.Text;
                        if (fix.Held) { loaderNotices++; notices.Add(new ModNotice { Title = "Loader settings left unchanged", Text = fix.Text }); }
                    }
                }
                if (twoLoaders != null) FixNote = string.IsNullOrEmpty(FixNote) ? twoLoaders : twoLoaders + " " + FixNote;
                AddCompatNotices(notices);
                loaderClashes = ClashReport.Read(library.Root).ToList();
                AddLoaderClashes(loaderClashes, notices);
            }
            foreach (Mod mod in mods.Where(m => m.Conflict))
                notices.Add(new ModNotice { Title = ModFacts.ClashTitle(mod), Text = "Both copies are in the folder. Turn one off, or launch anyway." });
            Notices = notices;
            clashing.Clear();
            clashing.AddRange(mods.Where(m => m.Conflict).Select(m => ModFacts.IsTwoCopies(m) ? Cut(Session.Shown(m)) + " (two copies)" : Cut(ModFacts.ClashTitle(m))));
            clashes.Clear();
            clashes.AddRange(clashing);
            clashes.AddRange(loaderClashes.Select(c => c.Left + " / " + c.Right));  // why is in the notice
            if (compat.EnabledOutdated.Count > 0) clashes.Add("May need an update: " + string.Join(", ", compat.EnabledOutdated.Select(x => Cut(Session.Names.Shown(x.ModName))).ToArray()));
            Session.SyncKeybinds();  // before the problems, so key conflicts are up to date
            readState = library != null ? State() : null;
            problems = new Dictionary<string, List<ModProblem>>(StringComparer.OrdinalIgnoreCase);
            foreach (var mod in mods) {
                var found = ProblemsOf(mod);
                if (found.Count > 0) problems[mod.Name] = found;
            }
            ReadMenuKey();
            if (library == null) return;
            if (!outfitsSeen && !mods.Any(m => m.PackId == OutfitsKey)) openGroups.Add(OutfitsKey);  // shows which outfits can be added
            outfitsSeen = true;
            try { Session.Icons.AutoPick(mods); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            try { categories = Arrangement.Read(library.Root, mods.OrderBy(m => m.Name, StringComparer.OrdinalIgnoreCase)); }
            catch (Exception error) {
                categories = null;
                Host.Say("Could not read library layout. " + error.Message, null);
            }
        }

        // One long name must not push the others out of sight at the launch button.
        static string Cut(string name) { return name.Length <= 48 ? name : name.Substring(0, 47).TrimEnd() + "\u2026"; }

        // Two Ultimate ASI Loaders (e.g. dinput8.dll + winmm.dll) load every .asi twice: keep dinput8.dll, park the rest.
        static string ParkSecondLoader(Library library) {
            try {
                string kept;
                var parked = ModCompat.FixDuplicateLoaders(library.Root, out kept);
                if (parked.Count > 0) return "Fixed: two ASI loaders. Kept " + kept + ", parked " + string.Join(", ", parked.ToArray()) + " as *.shrine-off (rename it back to undo).";
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
            return null;
        }

        // "Not now" lasts until the next launch.
        internal void ShowHiddenNotices() {
            if (hiddenNotices.Count == 0) return;
            hiddenNotices.Clear();
            Refresh();
        }

        void AddNotice(List<ModNotice> notices, string title, string why, string button, Action run) {
            string key = title + "|" + why;
            if (hiddenNotices.Contains(key)) return;
            notices.Add(new ModNotice { Title = title, Text = why, ButtonText = button, Run = run,
                Dismiss = delegate { hiddenNotices.Add(key); Refresh(); Host.Say("Hidden until the next launch.", null); } });
        }

        void AddCompatNotices(List<ModNotice> notices) {
            if (compat.EnabledOutdated.Count > 0) {
                bool one = compat.EnabledOutdated.Count == 1;
                AddNotice(notices, (one ? "A mod" : "Some mods") + " may not be compatible with your game version",
                    string.Join(", ", compat.EnabledOutdated.Select(x => Session.Names.Shown(x.ModName)).ToArray()) + (one ? " was" : " were")
                        + " made for an older game version. Check for an update, or turn " + (one ? "it" : "them") + " off if something acts up.",
                    one ? "Turn it off" : "Turn them off", TurnOffAllOutdated);
            }
            if (compat.DuplicateLoaders.Count > 0) {
                loaderNotices++;
                AddNotice(notices, "Duplicate ASI loader detected (" + string.Join(", ", compat.AllUalLoaders.ToArray()) + ")",
                    "Multiple Ultimate ASI Loaders can load every .asi twice and cause freezes or crashes. Click to safely park "
                        + string.Join(", ", compat.DuplicateLoaders.ToArray()) + " and keep " + compat.PrimaryLoader + ".",
                    "Remove extra loader", RemoveSecondLoader);
            }
        }

        void AddLoaderClashes(IList<Clash> found, List<ModNotice> notices) {
            foreach (Clash clash in found) {
                // the notice above, with its button, already says it
                if (compat.DuplicateLoaders.Count > 0 && clash.Why != null && clash.Why.IndexOf("Two ASI loaders", StringComparison.OrdinalIgnoreCase) >= 0) continue;
                loaderNotices++;
                notices.Add(new ModNotice { Title = clash.Left + " and " + clash.Right, Text = !string.IsNullOrWhiteSpace(clash.Why) ? clash.Why
                    : Session.Prefs.AutoFixLoader ? "Both are in the folder." : "Both are in the folder (Auto-fix ASI / dinput8 is Off)." });
            }
        }

        void ReadMenuKey() {
            string key = null, pad = null;
            MenuKeyText = Session.Keybinds == null ? null : Session.Keybinds.MenuKeys(out key, out pad);
            MenuKeyTip = null;
            if (MenuKeyText == null) return;
            string how = key != null && pad != null ? key + " in the game (" + pad + " on a controller)" : key != null ? key + " in the game" : pad != null ? pad + " on the controller in the game" : null;
            MenuKeyTip = (how == null ? "No key opens the menu in the game: pick one in Hotkeys, " : "Press " + how + " ") + "to change your mods while you play. Click to change the key.";
        }

        List<ModProblem> ProblemsOf(Mod item) {
            var list = new List<ModProblem>();
            Action details = delegate { RevealDetails(item.Name); };
            if (item.Conflict) {
                list.Add(new ModProblem { Text = "Two copies", Tip = ModFacts.ClashTitle(item) + ". Both copies are in the folder. Click to open this mod's details.", Go = details });
                return list;
            }
            if (!item.Enabled) return list;
            if (item.IsFeature && !item.ParentEnabled) {
                var parent = mods.FirstOrDefault(m => m.IsModule && string.Equals(m.ModuleKey, item.ParentModuleKey, StringComparison.OrdinalIgnoreCase));
                string name = parent != null ? Session.Shown(parent) : item.ParentModuleName ?? item.ParentModuleKey;
                list.Add(new ModProblem { Text = "Needs " + (item.ParentModuleKey ?? "host") + " on",
                    Tip = "This built-in feature runs inside " + name + ". Turn that on for it to work. Click to go to " + (parent != null ? name + "'s switch." : "this mod's details."),
                    Go = parent != null ? delegate { Reveal(parent.Name); } : details });
            }
            var clash = ModFacts.KeysOf(Session.Keybinds, item).FirstOrDefault(k => k.ConflictGroup > 0);
            if (clash != null)
                list.Add(new ModProblem { Text = clash.DisplayKey + " conflict", Tip = "Hotkey conflict with " + string.Join(", ", clash.ConflictsWith.ToArray()) + ". Click to go to this key on the Hotkeys page.",
                    Go = delegate { OpenHotkey(clash.Id); } });
            var disarmed = Session.Library.ReadDisarmedAtStart(item);
            if (disarmed != null)
                list.Add(new ModProblem { Text = "Starts off in-game", Tip = disarmed.IniName + " has enabled_at_start=0 — stays off in-game until you press " + disarmed.HotkeyLabel + ". Click to open this mod's details, where you can change that.", Go = details });
            var issue = compat.ForMod(item.Name);
            if (issue != null && issue.Kind != ModCompatKind.Ok)
                list.Add(new ModProblem { Text = issue.Badge, Tip = issue.Detail + " Click to open this mod's details.", Go = details });
            return list;
        }

        // ---- what is on screen. No reading from the disk here, except for details that are open.

        static readonly string OutfitsKey = Library.PackSlug(Library.OutfitPack);
        bool Filtering { get { return filter != "all"; } }
        bool Searching { get { return !string.IsNullOrWhiteSpace(search); } }
        static bool Active(Mod m) { return m.Enabled && !m.Conflict; }

        bool Passes(Mod m) {
            return Session.Names.Matches(m.Name, search, m.DisplayName, m.PackName)
                && (filter == "on" ? Active(m) : filter == "off" ? !m.Enabled && !m.Conflict : filter != "attention" || problems.ContainsKey(m.Name));
        }

        void Draw() {
            if (category != null && categories != null && !categories.Any(c => c.Name.Equals(category, StringComparison.OrdinalIgnoreCase))) category = null;
            viewForcesOpen = Searching || Filtering || category != null;
            passing = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var groups = !Ready ? new List<ModGroup>() : categories == null ? PlainList() : BuildGroups(Passes, Searching || Filtering);
            foreach (var group in groups) DrawGroup(group);
            Groups = Keep(Groups, groups);
            DrawNav();
            DrawTexts(groups);
            Tell();
        }

        void DrawTexts(List<ModGroup> groups) {
            int active = mods.Count(Active), notices = Notices.Count;
            var inList = category == null || categories == null ? mods
                : mods.Where(m => categories.First(c => c.Name.Equals(category, StringComparison.OrdinalIgnoreCase)).Mods.Contains(m.Name, StringComparer.OrdinalIgnoreCase)).ToList();
            int hits = Ready ? inList.Count(Passes) : 0;
            Title = category ?? (filter == "on" ? "Active" : filter == "off" ? "Disabled" : filter == "attention" ? "Needs attention" : "All mods");
            CountText = Searching || Filtering ? hits + " of " + inList.Count + " mods" : inList.Count(Active) + " of " + inList.Count + " active";
            FooterText = "Active: " + active + " / " + mods.Count + " mods";
            EmptyText = !Ready ? "Choose the game folder." : mods.Count == 0 ? "Nothing here yet. Drop a mod below."
                : hits > 0 || !(Searching || Filtering) ? null
                : Searching ? "No mods match \"" + search.Trim() + "\". Press Esc to clear the search."
                : filter == "attention" ? (loaderNotices > 0 ? "No single mod needs attention. See the notice above." : "All good. Nothing needs your attention.")
                : "No " + (filter == "on" ? "active" : "disabled") + " mods found.";
            PlayTip = notices > 0 ? "Launches with your mods. See Needs attention first: " + notices + (notices == 1 ? " notice there." : " notices there.") : "Launch with your mods";
            var usable = mods.Where(m => m.CanSwitch).ToList();
            bool anyOn = usable.Any(m => m.Enabled);
            CanToggleAll = Ready && usable.Count > 0;
            ToggleAllText = anyOn ? "Disable all mods" : "Enable all mods";
            ToggleAllTip = anyOn ? "Turn off all " + active + " enabled mods in one click" : "Turn on all " + usable.Count + " mods in one click";
            CanExpand = groups.Count > 0 && categories != null;
            ExpandAllText = CanExpand && groups.All(g => IsOpen(g.Key)) ? "Collapse all" : "Expand all";
            CanShowDetails = passing.Count > 0;
            AllDetailsText = CanShowDetails && AllDetailsShown ? "Hide details" : "Show details";
            // The drop box is under the closed list. With a group open the space is for its mods; dropping works anywhere.
            ShowDropBox = Ready && (categories == null || (!viewForcesOpen && !groups.Any(g => g.All.Count > 0 && IsOpen(g.Key))));
        }

        void DrawNav() {
            int attention = problems.Count + loaderNotices;
            foreach (var item in Filters) {
                item.Count = (item.Id == "all" ? mods.Count : item.Id == "on" ? mods.Count(Active) : item.Id == "off" ? mods.Count(m => !m.Enabled && !m.Conflict) : attention).ToString();
                item.Selected = category == null && filter == item.Id;
                item.Tone = item.Id == "attention" && attention > 0 ? Tone.Warn : Tone.Normal;
                item.Settle();
            }
            var list = new List<NavItem>();
            var files = new HashSet<string>(mods.Select(m => m.Name), StringComparer.OrdinalIgnoreCase);
            foreach (var c in categories ?? new List<Category>()) {
                NavItem item;
                if (!navByName.TryGetValue(c.Name, out item)) navByName[c.Name] = item = new NavItem();
                item.Id = item.Name = c.Name;
                item.Count = c.Mods.Count(files.Contains).ToString();
                item.Help = ModFacts.HelpFor(c.Name);
                item.Selected = c.Name.Equals(category, StringComparison.OrdinalIgnoreCase);
                item.Place = new DropPlace { Category = c.Name };
                item.Settle();
                list.Add(item);
            }
            Categories = Keep(Categories, list);
        }

        ModGroup Group(string key) {
            ModGroup group;
            if (!groupsByKey.TryGetValue(key, out group)) groupsByKey[key] = group = new ModGroup(this, key);
            group.PackId = null;
            return group;
        }

        // The library layout cannot be read: every mod in one list, and nothing to sort.
        List<ModGroup> PlainList() {
            var group = Group("");
            group.Name = "All mods";
            group.Icon = "Box";
            group.Category = null;
            group.All = mods;
            group.Mods = mods.Where(Passes).Select(m => new KeyValuePair<Mod, string>(m, null)).ToList();
            return group.Mods.Count > 0 ? new List<ModGroup> { group } : new List<ModGroup>();
        }

        // Packs are groups of their own. Mods without a pack go under their category; the built-in loose ones share "Other mods".
        List<ModGroup> BuildGroups(Func<Mod, bool> shown, bool hideEmpty) {
            var byFile = mods.ToDictionary(m => m.Name, StringComparer.OrdinalIgnoreCase);
            var list = new List<ModGroup>();
            var otherAll = new List<KeyValuePair<Mod, string>>();
            string outfits = OutfitsKey;
            Func<string, string, bool> same = (a, b) => a.Equals(b, StringComparison.OrdinalIgnoreCase);
            Action<string, string, string, string, string, IEnumerable<KeyValuePair<Mod, string>>> add = (key, name, icon, home, pack, all) => {
                var group = Group(key);
                group.Name = name;
                group.Icon = icon;
                group.Category = home;
                group.PackId = pack;
                group.All = all.Select(m => m.Key).ToList();
                group.Mods = all.Where(m => shown(m.Key)).ToList();
                if (group.Mods.Count > 0 || (!hideEmpty && !(category == null && key == Arrangement.Ungrouped))) list.Add(group);
            };
            foreach (var c in categories) {
                if (category != null && !same(c.Name, category)) continue;
                var here = c.Mods.Where(byFile.ContainsKey).Select(file => byFile[file]).ToList();
                var packs = here.Where(m => !string.IsNullOrEmpty(m.PackId)).GroupBy(m => m.PackId, StringComparer.OrdinalIgnoreCase).Where(g => g.Count() >= 2 || g.Key == outfits).ToList();
                foreach (var pack in packs)
                    add(pack.Key, pack.First().PackName ?? pack.Key, pack.Key == "pack:engine-fix" ? "Gear" : pack.Key == outfits ? "Kimono" : "Layers", c.Name, pack.Key,
                        pack.Select(m => new KeyValuePair<Mod, string>(m, c.Name)));
                var packed = new HashSet<Mod>(packs.SelectMany(p => p));
                var loose = here.Where(m => !packed.Contains(m)).Select(m => new KeyValuePair<Mod, string>(m, c.Name)).ToList();
                bool ungrouped = same(c.Name, Arrangement.Ungrouped), overlay = same(c.Name, Arrangement.DefaultOverlays), skins = same(c.Name, Arrangement.DefaultSkins);
                if (category == null && (ungrouped || overlay)) {
                    otherAll.AddRange(loose);
                    if (ungrouped) add(Arrangement.Ungrouped, "Other mods", "Box", Arrangement.Ungrouped, null, otherAll);
                    continue;
                }
                // The outfit list is always there, so that a player knows which outfits can be added.
                if (skins && !mods.Any(m => m.PackId == outfits)) add(outfits, Library.OutfitPack, "Kimono", c.Name, outfits, new KeyValuePair<Mod, string>[0]);
                if (skins && loose.Count == 0) continue;
                // An empty category of the player's own stays on screen: mods are dropped on it.
                bool builtIn = ungrouped || overlay || skins || same(c.Name, Arrangement.DefaultPacks);
                if (loose.Count == 0 && (here.Count > 0 || (builtIn && category == null))) continue;
                add(c.Name, c.Name, skins ? "Kimono" : overlay ? "Picture" : ungrouped ? "Box" : "Folder", c.Name, null, loose);
            }
            return list;
        }

        // The order of the parts of our own pack.
        List<KeyValuePair<string, List<KeyValuePair<Mod, string>>>> PartsOf(ModGroup group) {
            if (group.PackId == OutfitsKey) return OutfitOrigin.UnderHeadings(group.Mods, m => m.Key, !Searching && !Filtering);
            return group.Mods.GroupBy(m => group.PackId != null ? m.Key.SubPackId ?? "" : "", StringComparer.OrdinalIgnoreCase)
                .OrderBy(g => g.Key == "subpack:qol" ? 0 : g.Key == "subpack:hud" ? 1 : g.Key == "subpack:combat" ? 2 : g.Key.Length > 0 ? 3 : 4)
                .Select(g => new KeyValuePair<string, List<KeyValuePair<Mod, string>>>(g.Key, g.ToList())).ToList();
        }

        void DrawGroup(ModGroup group) {
            foreach (var m in group.Mods) passing.Add(m.Key.Name);
            bool plain = group.Category == null, outfits = group.PackId == OutfitsKey;
            string things = outfits ? "outfits" : "mods";
            int total = group.All.Count;
            var parts = PartsOf(group);
            group.CanOpen = !plain && parts.Count > 0;
            group.Open = plain || (IsOpen(group.Key) && parts.Count > 0);
            group.ActiveText = total == 0 ? "Drop " + things + " here" : group.All.Count(Active) + "/" + total + " active";
            group.ArrowText = group.Open ? "Hide " + things : "Show " + (total > 0 || !outfits ? total + " " : "") + things;
            group.Help = plain ? null : outfits ? ModFacts.HelpFor(Arrangement.DefaultSkins)
                : group.PackId == "pack:engine-fix" || group.PackId == "pack:side-mods" ? ModFacts.HelpFor(group.PackId)
                : ModFacts.HelpFor(group.PackId != null ? Arrangement.DefaultPacks : group.Category);
            group.NotShownReason = outfits ? OutfitOverlay.NotShownReason(Session.Root) : null;
            bool hidden = group.NotShownReason != null;
            group.Badge = hidden ? "Not shown in the game" : outfits ? "Auto addresses" : null;
            group.BadgeTip = hidden ? group.NotShownReason : outfits ? "Mod Forge converts each outfit's addresses for you. Just drop it in." : null;
            group.BadgeTone = hidden ? Tone.Warn : Tone.Normal;
            group.Warning = WarningOf(group, parts.SelectMany(p => p.Value).Select(m => m.Key));
            group.Drag = group.PackId != null && total > 0 ? new DragUnit { PackId = group.PackId, From = group.Category, Shown = group.Name } : null;
            group.Place = plain ? null : group.PackId != null && total > 0 ? new DropPlace { Category = group.Category, File = group.All[0].Name, PackId = group.PackId, IsPack = true }
                : new DropPlace { Category = group.Category };
            group.Parts = Keep(group.Parts, !group.Open ? new List<ModPart>() : parts.Select((p, i) => DrawPart(group, p, i == parts.Count - 1)).ToList());
            group.Settle();
        }

        ModProblem WarningOf(ModGroup group, IEnumerable<Mod> inOrder) {
            var warned = group.All.Where(m => problems.ContainsKey(m.Name)).ToList();
            if (warned.Count == 0) return null;
            var first = inOrder.FirstOrDefault(warned.Contains) ?? warned[0];  // the first one from the top of the open group
            return new ModProblem { Text = warned.Count + (warned.Count == 1 ? " warning" : " warnings"),
                Tip = string.Join(Environment.NewLine, warned.Take(8).Select(m => Session.Shown(m) + ": " + string.Join(", ", problems[m.Name].Select(p => p.Text).ToArray())).ToArray())
                    + Environment.NewLine + "Click to go to " + Session.Shown(first) + ".",
                Go = delegate { Reveal(first.Name); } };
        }

        ModPart DrawPart(ModGroup group, KeyValuePair<string, List<KeyValuePair<Mod, string>>> mine, bool last) {
            ModPart part;
            string id = group.Key + "\u001f" + mine.Key;
            if (!partsByKey.TryGetValue(id, out part)) partsByKey[id] = part = new ModPart(this, mine.Key);
            part.Members = mine.Value.Select(m => m.Key).ToList();
            part.Name = mine.Key.Length > 0 ? OutfitOrigin.NameOf(mine.Key) ?? part.Members[0].SubPackName ?? mine.Key : null;
            part.Empty = part.Members.Count == 0 ? OutfitOrigin.EmptyText(mine.Key) : null;
            part.ActiveText = part.Members.Count == 0 ? null : part.Members.Count(Active) + "/" + part.Members.Count + " active";
            part.Open = part.Name == null || !closedParts.Contains(mine.Key);
            part.Last = last;
            part.Rows = Keep(part.Rows, !part.Open ? new List<ModRow>() : DrawRows(mine.Value, group, last));
            part.Settle();
            return part;
        }

        static string CardKey(string card) { return "Card/" + card; }

        // One line per mod. The mods of one card (Card= in their manifests) are one line with one switch; opened, theirs are under it.
        List<ModRow> DrawRows(List<KeyValuePair<Mod, string>> entries, ModGroup group, bool last) {
            var lines = new List<Func<bool, ModRow>>();  // each is drawn once, when it is known which is the last
            var done = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var entry in entries) {
                var one = entry;
                string card = one.Key.Card;
                var shown = card == null ? null : entries.Where(e => card.Equals(e.Key.Card, StringComparison.OrdinalIgnoreCase)).OrderBy(e => Session.Shown(e.Key), StringComparer.OrdinalIgnoreCase).ToList();
                if (shown == null || shown.Count < 2) { lines.Add(end => DrawRow(one.Key, one.Value, group.PackId, end, false)); continue; }
                if (!done.Add(card)) continue;
                // a search may hide some of them: the switch is still for all
                var members = group.All.Where(m => card.Equals(m.Card, StringComparison.OrdinalIgnoreCase)).OrderBy(m => Session.Shown(m), StringComparer.OrdinalIgnoreCase).ToList();
                lines.Add(end => DrawCard(card, members, one.Value, group.PackId, end));
                if (openDetails.Contains(CardKey(card))) foreach (var e in shown) { var inside = e; lines.Add(end => DrawRow(inside.Key, inside.Value, group.PackId, end, true)); }
            }
            return lines.Select((line, i) => line(last && i == lines.Count - 1)).ToList();
        }

        ModRow DrawCard(string card, List<Mod> members, string home, string insidePack, bool last) {
            ModRow row;
            string key = CardKey(card);
            if (!rowsByFile.TryGetValue(key, out row)) rowsByFile[key] = row = new ModRow(this, key);
            row.Members = members;
            row.Name = card;
            int on = members.Count(Active);
            row.Tip = string.Join(", ", members.Select(Session.Shown).ToArray()) + ". This switch is for all of them; each has its own inside.";
            row.On = on > 0;
            row.Conflict = false;  // two copies of one of them: its own line says so
            row.SwitchText = on > 0 ? "On" : "Off";
            row.CardText = on + " of " + members.Count + " on";
            row.Dim = on == 0;
            row.DetailsOpen = openDetails.Contains(key);
            row.Problems = row.DetailsOpen ? new List<ModProblem>() : members.Where(m => problems.ContainsKey(m.Name)).SelectMany(m => problems[m.Name]).ToList();
            row.Category = home;
            row.InsidePack = insidePack;
            row.Last = last;
            row.Place = home != null ? new DropPlace { Category = home, File = members[0].Name, PackId = insidePack } : null;
            row.Settle();
            return row;
        }

        ModRow DrawRow(Mod item, string home, string insidePack, bool last, bool inCard) {
            ModRow row;
            if (!rowsByFile.TryGetValue(item.Name, out row)) rowsByFile[item.Name] = row = new ModRow(this, item.Name);
            row.Item = item;
            row.Name = Session.Shown(item);
            row.Tip = item.Name + (string.IsNullOrWhiteSpace(item.Description) ? "" : Environment.NewLine + item.Description);
            row.On = Active(item);
            row.Conflict = item.Conflict;
            row.WhyOff = item.WhyOff;
            row.SwitchText = item.Conflict ? "Conflict" : item.Enabled ? "On" : "Off";
            row.Dim = !item.Enabled && !item.Conflict;
            List<ModProblem> mine;
            row.Problems = problems.TryGetValue(item.Name, out mine) ? mine : new List<ModProblem>();
            row.Category = home;
            row.InsidePack = insidePack;
            row.InCard = inCard;
            row.Last = last;
            row.Drag = home != null ? new DragUnit { File = item.Name, PackId = item.PackId, Shown = row.Name } : null;
            row.Place = home != null ? new DropPlace { Category = home, File = item.Name, PackId = insidePack } : null;
            row.DetailsOpen = openDetails.Contains(item.Name);
            int read;
            if (!row.DetailsOpen) row.Details = null;
            else if (row.Details == null || !detailsRead.TryGetValue(item.Name, out read) || read != readCount) {
                row.Details = DetailsOf(row);
                detailsRead[item.Name] = readCount;
            }
            row.Settle();
            return row;
        }
    }
}
