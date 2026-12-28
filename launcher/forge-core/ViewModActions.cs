using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // What a click on the Mods page does.
    public sealed partial class ModsPage {
        // Does `work`, then what it returns: the drawing and the message, on the window's thread. With a `busy` text the work runs
        // beside that thread and nothing else can change the mods meanwhile. When it fails, the page shows what is really there.
        int refusals;  // a list that shows a choice nobody made has to be drawn again: it makes the open details new ones

        void Do(string busy, Func<Action> work) {
            if (BusyText != null) { refusals++; Try(Draw); Host.Say("Wait a moment: " + char.ToLowerInvariant(BusyText[0]) + BusyText.Substring(1), null); return; }
            if (!Ready) { Host.Say("Choose the game folder first.", null); return; }
            if (busy == null) {
                Finish(Work(work));
                return;
            }
            BusyText = busy;
            Tell();
            Worker(delegate {
                Action then = Work(work);
                Host.Post(delegate { BusyText = null; Finish(then); Tell(); });
            });
        }

        Action Work(Func<Action> work) {
            try { return work(); }
            catch (Exception error) { return delegate { refusals++; Refresh(); Failed(error); }; }
        }

        void Finish(Action then) { if (then != null) Try(then); }

        // An outfit is built into the game's files again when it is switched: that takes a while.
        static string BusyWith(IEnumerable<Mod> members, string text) { return members.Any(m => m.IsSkin) ? text : null; }

        static string Joined(List<string> notes, string between) { return notes == null || notes.Count == 0 ? "" : string.Join(between, notes.ToArray()); }

        // ---- on and off

        internal void Toggle(ModRow row) {
            if (row.IsCard) { Switch(row.Members, row.Name, !row.On); return; }
            var item = row.Item;
            if (!item.CanSwitch || !Ready) return;
            if (item.IsModule && item.Enabled) ConfirmDependents(new[] { item }, row.Name, delegate { ToggleNow(item); });
            else ToggleNow(item);
        }

        void ToggleNow(Mod item) {
            string name = Session.Shown(item);
            Forget(new[] { item });
            Do(BusyWith(new[] { item }, (item.Enabled ? "Turning off " : "Turning on ") + name + "..."), delegate {
                var library = Session.Library;
                library.LastDepChanges = new List<string>();
                bool on = library.Toggle(item);
                var also = library.LastDepChanges;
                Record(item.IsFeature ? "FEATURE_TOGGLE" : "MOD_TOGGLE", item.Name + " -> " + (on ? "ON" : "OFF") + (also != null && also.Count > 0 ? "; " + Joined(also, "; ") : ""));
                return delegate {
                    Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                    if (item.IsFeature) Session.SyncSettings();
                    Refresh();
                    bool live = item.IsFeature && item.FeatureLive && LiveBridge.IsGameRunning();
                    Host.Say(name + (on ? (live ? " enabled — applied live in-game." : " enabled — ready for launch.") : (live ? " disabled — applied live in-game." : " disabled.")) + RestartNote(new[] { item })
                        + (also != null && also.Count > 0 ? " " + Joined(also, "; ") + "." : ""), null);
                    Session.RaiseModsChanged();
                };
            });
        }

        // While the game runs: which of these mods only start and stop with it (no LiveToggle=1 in their manifest).
        string RestartNote(IList<Mod> members) {
            var wait = members.Where(m => m.IsModule && !m.IsFeature && !m.LiveSwitch).ToList();
            if (wait.Count == 0 || !LiveBridge.IsGameRunning()) return "";
            return " Restart the game to apply" + (members.Count == 1 ? "." : wait.Count > 4 ? " all of it." : " it to " + string.Join(", ", wait.Select(Session.Shown).ToArray()) + ".");
        }

        public void SwitchGroup(ModGroup group, bool on) { SwitchMany(group.All, group.Name, on); }
        public void SwitchPart(ModPart part, bool on) { SwitchMany(part.Members, part.Name, on); }

        // Turn all on, Turn all off: a card's own switch (Switch) turns on everything in it.
        void SwitchMany(List<Mod> members, string name, bool on) {
            if (!on) { Switch(members, name, false); return; }
            Switch(members.Where(m => !StaysOff(m)).ToList(), name, true, members);
        }

        // `all`: the members with those that are left out because they stay off; the message counts them.
        void Switch(List<Mod> members, string name, bool on, List<Mod> all = null) {
            if (!Ready) return;
            Action go = delegate {
                Forget(members);
                Do(BusyWith(members, (on ? "Turning on " : "Turning off ") + name + "..."), delegate {
                    int changed = Session.Library.TogglePack(members, on);
                    var also = Session.Library.LastDepChanges;
                    string notes = Joined(also, "; ");
                    int left = all == null ? 0 : CountStaysOff(all);
                    Record("PACK_TOGGLE", name + " -> " + (on ? "ON" : "OFF") + " (" + changed + ")" + (notes.Length > 0 ? "; " + notes : ""));
                    return delegate {
                        if (members.Any(m => m.IsFeature)) Session.SyncSettings();
                        Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                        Refresh();
                        Host.Say(name + " turned " + (on ? "On" : "Off") + " (" + changed + " module" + (changed == 1 ? "" : "s") + ")." + (notes.Length > 0 ? " " + notes + "." : "") + LeftNote(left) + RestartNote(members), null);
                        Session.RaiseModsChanged();
                    };
                });
            };
            if (on) go(); else ConfirmDependents(members.Where(m => m.Enabled).ToList(), name, go);
        }

        // Off by default, also a switch inside a mod ("Hide game HUD"): only its own switch turns it on.
        static bool StaysOff(Mod m) { return !m.Enabled && (m.IsFeature ? !m.FeatureDefault : m.IsModule && m.OptIn); }
        static string LeftNote(int left) { return left == 0 ? "" : " " + left + (left == 1 ? " mod that is off by default stays off." : " mods that are off by default stay off."); }
        int CountStaysOff(List<Mod> members) {
            var names = new HashSet<string>(members.Select(m => m.Name), StringComparer.OrdinalIgnoreCase);
            return Session.Library.Read().Count(m => m.CanSwitch && StaysOff(m) && names.Contains(m.Name));
        }

        // What the last "Disable all mods" turned off comes back with "Enable all mods", also what is off by default. A mod that was
        // switched by hand since then is no longer part of it.
        bool WasOn(Mod m) { return Session.Prefs.TurnedOff.Count > 0 && ForgePath.Same(Session.Prefs.TurnedOffIn, Session.Root) && Session.Prefs.TurnedOff.Contains(m.Name, StringComparer.OrdinalIgnoreCase); }
        void Remember(List<string> names) {
            Session.Prefs.TurnedOff = names;
            Session.Prefs.TurnedOffIn = Session.Root;
            Session.Prefs.Save(Session.SettingsPath);
        }
        void Forget(IEnumerable<Mod> switched) {
            var names = switched.Where(WasOn).Select(m => m.Name).ToList();
            if (names.Count > 0) Remember(Session.Prefs.TurnedOff.Except(names, StringComparer.OrdinalIgnoreCase).ToList());
        }

        // How many mods "Enable all mods" (on) or "Disable all mods" would switch now. `gameRuns`: then outfits stay as they are.
        internal int CountToSwitch(bool on, bool gameRuns) { return !Ready ? 0 : mods.Count(m => m.CanSwitch && m.Enabled != on && !(on && StaysOff(m) && !WasOn(m)) && !(gameRuns && m.IsSkin)); }
        internal bool AnyStaysOff { get { return mods.Any(m => m.CanSwitch && StaysOff(m) && !WasOn(m)); } }

        public void EnableAll() { SwitchAll(true); }
        public void DisableAll() { SwitchAll(false); }

        void SwitchAll(bool on) {
            var list = mods.Where(m => m.CanSwitch).ToList();
            if (Ready && list.Count == 0) { Host.Say("No mods to switch.", null); return; }
            Do(BusyWith(list, on ? "Turning on all mods..." : "Turning off all mods..."), delegate {
                var library = Session.Library;
                int changed = 0;
                // explicit states: a Toggle on a list read before an earlier switch took others with it could flip a mod back
                var done = new List<string>();
                foreach (var m in library.BulkMods().OrderBy(m => on && WasOn(m)))  // those last: of two outfits for one armor the later one wins
                    if (m.Enabled != on && !(on && StaysOff(m) && !WasOn(m)) && library.SetEnabled(m, on)) { changed++; done.Add(m.Name); }
                if (on) Remember(new List<string>()); else if (done.Count > 0) Remember(done);
                var also = on ? library.FixUnmetRequires() : new List<string>();  // one that stays off, but that another mod needs
                changed += also.Count;
                int left = on ? CountStaysOff(list) : 0;
                bool outfitsStay = LiveBridge.IsGameRunning() && list.Any(m => m.IsSkin && m.Enabled != on);
                Record("TOGGLE_ALL_MODS", (on ? "ALL_ON" : "ALL_OFF") + " count=" + changed + (left > 0 ? " left_off=" + left : ""));
                return delegate {
                    Play(on ? ForgeSound.ToggleOn : ForgeSound.ToggleOff);
                    Refresh();
                    Host.Say((on ? "Enabled " : "Disabled ") + changed + (changed == 1 ? " mod." : " mods.") + (also.Count > 0 ? " " + Joined(also, "; ") + "." : "")
                        + LeftNote(left)
                        + (outfitsStay ? " Outfits stay as they are while Nioh 3 runs." : ""), null);
                    Session.RaiseModsChanged();
                };
            });
        }

        // Report #304: turning off a mod that others need asks first and names them. They go off with it, so nothing is left on
        // that silently does nothing.
        void ConfirmDependents(IList<Mod> turningOff, string what, Action go) {
            List<Mod> deps;
            try { deps = Session.Library.DependentsTurnedOffBy(turningOff); } catch { deps = new List<Mod>(); }
            if (deps.Count == 0) { go(); return; }
            var going = turningOff.Where(m => m.IsModule).Select(m => m.ModuleKey).Concat(deps.Select(d => d.ModuleKey)).ToList();
            Func<string, string> named = key => {
                var m = mods.FirstOrDefault(x => x.IsModule && x.ModuleKey.Equals(key, StringComparison.OrdinalIgnoreCase));
                return m != null ? Session.Shown(m) : Library.BuiltInModuleName(key) ?? key;
            };
            string list = string.Join(", ", deps.Select(Session.Shown).ToArray());
            string text = string.Join("\n", deps.Select(d => Session.Shown(d) + " needs "
                    + string.Join(" and ", (d.Requires ?? new string[0]).Where(r => going.Contains(r, StringComparer.OrdinalIgnoreCase)).Select(named).ToArray()) + " to work.").ToArray())
                + "\n\nTurning off " + what + " also turns off " + list + ".\n\nTurn " + (deps.Count == 1 ? "it" : "them") + " off too?";
            Record("DEPS_CONFIRM", what + " -> " + list);
            Host.Ask(new ForgeQuestion { Title = "Turn off " + what + "?", Text = text, Yes = deps.Count == 1 ? "Turn both off" : "Turn them off" },
                delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) go(); });
        }

        // ---- fixes

        void TurnOffAllOutdated() {
            Do(null, delegate {
                int off = 0;
                foreach (var bad in compat.EnabledOutdated.ToList()) {
                    var target = Session.Library.Read().FirstOrDefault(m => m.Name.Equals(bad.ModName, StringComparison.OrdinalIgnoreCase) && Active(m));
                    if (target != null) { Session.Library.Toggle(target); off++; }
                }
                if (off > 0) Record("COMPAT_DISABLE_OUTDATED", "disabled=" + off);
                return delegate {
                    Refresh();
                    if (off == 0) return;
                    Play(ForgeSound.ToggleOff);
                    Host.Say("Turned off " + off + " mod" + (off == 1 ? "" : "s") + " made for an older game version.", null);
                    Session.RaiseModsChanged();
                };
            });
        }

        void TurnOffOutdated(Mod item) {
            Do(null, delegate {
                Session.Library.Toggle(item);
                Record("COMPAT_DISABLE_OUTDATED", item.Name);
                return delegate {
                    Play(ForgeSound.ToggleOff);
                    Refresh();
                    Host.Say("Turned off " + Session.Shown(item) + ".", null);
                    Session.RaiseModsChanged();
                };
            });
        }

        void RemoveSecondLoader() {
            Do(null, delegate {
                string kept;
                var parked = ModCompat.FixDuplicateLoaders(Session.Root, out kept);
                return delegate {
                    Refresh();
                    if (parked.Count == 0) return;
                    Play(ForgeSound.ToggleOff);
                    Host.Say("Safely parked extra ASI loader (" + string.Join(", ", parked.ToArray()) + " -> *.shrine-off); kept " + kept + " active.", null);
                    Session.RaiseModsChanged();
                };
            });
        }

        void OpenTrials(Mod item) {
            Do(null, delegate {
                string dir = Session.Library.OpenTrialsFolder(item);
                return delegate { Host.Open(new ForgeLink { Page = ForgeLink.Folder, Target = dir }); };
            });
        }

        void EnableAtStart(Library.DisarmedAtStartInfo info) {
            Do(null, delegate {
                Library.EnableModAtStart(Session.Root, info.IniPath, info.Section);
                Record("ENABLE_AT_START", info.IniName + " -> enabled_at_start=1");
                return delegate {
                    Play(ForgeSound.ToggleOn);
                    Refresh();
                    Host.Say("Set enabled_at_start=1 in " + info.IniName + " — it will now start active in-game.", null);
                };
            });
        }

        // ---- opening, closing and finding

        bool IsOpen(string key) { return viewForcesOpen ? !closedInView.Contains(key) : openGroups.Contains(key); }

        void SetOpen(string key, bool open) {
            if (viewForcesOpen) { if (open) closedInView.Remove(key); else closedInView.Add(key); }
            else if (open) openGroups.Add(key);
            else openGroups.Remove(key);
        }

        public void FlipGroup(ModGroup group) {
            if (!group.CanOpen) return;
            SetOpen(group.Key, !IsOpen(group.Key));
            Play(ForgeSound.Tab);
            Try(Draw);
        }

        public void FlipPart(ModPart part) {
            if (part.Name == null) return;
            if (!closedParts.Remove(part.Key)) closedParts.Add(part.Key);
            Play(ForgeSound.Tab);
            Try(Draw);
        }

        // From the launch button: every notice, also those that were put off.
        public void ShowClashes() {
            hiddenNotices.Clear();
            Search = "";
            SetFilter("attention");
        }

        // Expand all, or Collapse all when every group is open.
        public void ExpandAll() {
            bool open = !Groups.All(g => IsOpen(g.Key));
            foreach (var group in Groups) SetOpen(group.Key, open);
            Try(Draw);
        }

        bool AllDetailsShown { get { return passing.All(openDetails.Contains) && Groups.All(g => IsOpen(g.Key) || categories == null) && closedParts.Count == 0; } }

        // The details of every mod in the list at once, with the groups open so that they are seen. Again: all closed; the groups stay.
        public void ShowAllDetails() {
            bool open = !AllDetailsShown;
            if (!open) openDetails.ExceptWith(passing);
            else {
                openDetails.UnionWith(passing);
                openDetails.UnionWith(mods.Where(m => m.Card != null).Select(m => CardKey(m.Card)));
                closedParts.Clear();
                foreach (var group in Groups) SetOpen(group.Key, true);
            }
            Play(ForgeSound.Tab);
            Try(Draw);
        }

        public void ShowDetails(string file, bool open) {
            if (open) openDetails.Add(file); else openDetails.Remove(file);
            Try(Draw);
        }

        // Shows these mods in the list: groups open, and nothing hidden by the search or the filter. The window scrolls to them and
        // lights them up; the first one matters most when they do not all fit.
        public void Reveal(params string[] files) {
            if (!Ready || files.Length == 0) return;
            Play(ForgeSound.Tab);
            if (files.Any(f => !passing.Contains(f))) {
                filter = "all";
                category = null;
                search = "";
                viewForcesOpen = false;
            }
            Try(delegate {
                if (categories != null)
                    foreach (var group in BuildGroups(m => true, false))
                        foreach (var m in group.All.Where(m => files.Contains(m.Name, StringComparer.OrdinalIgnoreCase))) {
                            SetOpen(group.Key, true);
                            closedParts.Remove(m.SubPackId ?? "");
                            if (m.Card != null) openDetails.Add(CardKey(m.Card));
                        }
                Draw();
            });
            Host.Open(new ForgeLink { Page = ForgeLink.Mods, Files = files });
        }

        public void RevealDetails(string file) {
            openDetails.Add(file);
            Reveal(file);
        }

        void OpenHotkey(string id) { Follow(new ForgeLink { Page = ForgeLink.Hotkeys, Target = id }); }

        // ---- names, icons and categories

        public void Rename(string file, string name) {
            Do(null, delegate { Session.Names.Set(file, name); return (Action)Refresh; });
        }

        internal void AskName(ModRow row) {
            string own = Session.Names.HasCustom(row.File) ? Session.Names.Shown(row.File) : "";
            Host.AskText(new ForgeTextQuestion { Title = "Rename", Label = "Name", Text = own, Hint = new Names(null).Shown(row.File, row.Item.DisplayName), Yes = "Save", MaxLength = 80,
                Why = "Only the name in Mod Forge changes. Leave it empty for the mod's own name." }, delegate(string name) { if (name != null) Rename(row.File, name); });
        }

        public void SetIcon(string file, string icon) {
            string name = mods.Where(m => m.Name.Equals(file, StringComparison.OrdinalIgnoreCase)).Select(Session.Shown).FirstOrDefault() ?? file;
            bool clear = string.IsNullOrWhiteSpace(icon);
            Do(null, delegate {
                Session.Icons.Set(file, icon ?? "");
                return delegate { Play(clear ? ForgeSound.ToggleOff : ForgeSound.Tab); Refresh(); Host.Say((clear ? "Cleared icon for " : "Updated icon for ") + name + ".", null); };
            });
        }

        internal void AskIcon(ModRow row) {
            Host.PickIcon(new ForgeIconQuestion { Title = "Choose icon · " + row.Name, Current = Session.Icons.Get(row.File), Groups = ModIcons.Library },
                delegate(string icon) { if (icon != null) SetIcon(row.File, icon); });
        }

        // False: it was not made, and the message says why.
        public bool AddCategory(string title) {
            title = (title ?? "").Trim();
            bool done = false;
            Do(null, delegate {
                Arrangement.Add(Session.Library, title);
                done = true;
                return delegate { Refresh(); Host.Say("Drag a mod onto " + title + " to add it.", null); };
            });
            return done;
        }

        // ---- sorting

        // Asked for every move of the mouse: nothing is read here.
        public bool CanDrop(DragUnit unit, DropPlace place) {
            if (unit == null || place == null || BusyText != null) return false;
            if (place.PackId == null || place.IsPack) return true;
            return unit.File != null && string.Equals(unit.PackId, place.PackId, StringComparison.OrdinalIgnoreCase);
        }

        public void Drop(DragUnit unit, DropPlace place, bool below) {
            if (CanDrop(unit, place)) Move(unit, place.Category, place.File, below);
        }

        void Move(DragUnit unit, string to, string beside, bool below) {
            Do(null, delegate {
                bool moved = unit.File != null ? Arrangement.Move(Session.Library, unit.File, to, beside, below) : Arrangement.MovePack(Session.Library, unit.PackId, unit.From, to, beside, below);
                if (!moved) return null;  // dropped on itself
                return delegate { Refresh(); Host.Say(unit.Shown + " moved to " + to + ".", null); };
            });
        }

        // ---- packs

        public void NewPack() { AskPack(null); }

        void AskPack(string old) {
            if (!Ready) { Host.Say("Choose the game folder first.", null); return; }
            if (mods.Count < 2) {
                Play(ForgeSound.Warn);
                Host.Say("Install at least 2 mods before creating a Mod Pack.", null);
                return;
            }
            bool edit = !string.IsNullOrWhiteSpace(old);
            Play(ForgeSound.Tab);
            var list = new List<ForgePackMod>();
            foreach (var m in mods) {
                bool isIn = edit && string.Equals(m.PackName, old, StringComparison.OrdinalIgnoreCase);
                string text = Session.Shown(m), detail = text.Equals(m.Name, StringComparison.OrdinalIgnoreCase) ? "" : "(" + m.Name + ")";
                if (!string.IsNullOrEmpty(m.PackName) && !isIn) detail += (detail.Length > 0 ? "  " : "") + "[in: " + m.PackName + "]";
                list.Add(new ForgePackMod { File = m.Name, Text = text, Detail = detail.Length > 0 ? detail : null, IsIn = isIn });
            }
            Host.EditPack(new ForgePackQuestion { Title = edit ? "Edit custom mod pack" : "Create custom mod pack", Name = edit ? old : "", Yes = edit ? "Save pack" : "Create pack", Mods = list,
                Why = "Group 2 or more installed mods into one collapsible pack card with a shared On/Off switch.",
                CanUngroup = edit, UngroupTip = edit ? "Remove the pack grouping (no mod files are deleted)" : null, Check = PackError },
                delegate(ForgePackAnswer answer) {
                    if (answer == null) return;
                    if (answer.Ungroup) Ungroup(old); else SavePack(edit ? old : null, answer.Name, answer.Files);
                });
        }

        static string PackError(string name, IList<string> files) {
            return string.IsNullOrWhiteSpace(name) ? "Enter a pack name." : files == null || files.Count < 2 ? "Select at least 2 mods for the Mod Pack." : null;
        }

        // `old` is null for a new pack.
        public void SavePack(string old, string name, IList<string> files) {
            string error = PackError(name, files);
            if (error != null) { Host.Say(error, null); return; }
            name = name.Trim();
            Do(null, delegate {
                var library = Session.Library;
                library.SaveCustomPackExact(old, name, files.ToList());
                // all of them in one category, so they stay one card
                try {
                    var home = old == null ? null : Arrangement.Read(library.Root, library.Read()).FirstOrDefault(c => c.Mods.Contains(files[0], StringComparer.OrdinalIgnoreCase));
                    string to = old == null ? Arrangement.DefaultPacks : home != null ? home.Name : Arrangement.Ungrouped;
                    foreach (string file in old == null ? files : files.Skip(1)) Arrangement.Move(library, file, to, null, false);
                } catch { }
                Record(old != null ? "PACK_EDIT" : "PACK_CREATE", name + " (" + files.Count + " mods)");
                return delegate {
                    Play(ForgeSound.ForgeImport);
                    Refresh();
                    Host.Say((old != null ? "Updated" : "Created") + " Mod Pack \"" + name + "\" with " + files.Count + " mods.", null);
                };
            });
        }

        public void Ungroup(string name) {
            Do(null, delegate {
                Session.Library.UngroupCustomPack(name);
                Record("PACK_UNGROUP", name);
                return delegate { Play(ForgeSound.ToggleOff); Refresh(); Host.Say("Ungrouped Mod Pack \"" + name + "\" (all mods kept).", null); };
            });
        }

        // ---- in and out

        // Library.ImportDrop holds the routing: every kind of file is accepted, unknown layouts are mirrored into the game folder, and
        // only safety refusals end up in Errors.
        public void Import(IList<string> paths) { Import(paths, delegate { }); }
        // `after` runs once the files are not needed any more, also when nothing was brought in.
        internal void Import(IList<string> paths, Action after) {
            bool starts = Ready && paths != null && paths.Count > 0 && BusyText == null;
            try { ImportNow(paths, starts ? after : delegate { }); }
            finally { if (!starts) after(); }
        }

        void ImportNow(IList<string> paths, Action after) {
            if (!Ready) { Host.Say("Choose the game folder before importing mods.", null); return; }
            if (paths == null || paths.Count == 0) return;
            Do("Bringing in " + (paths.Count == 1 ? "a mod" : paths.Count + " files") + "...", delegate {
                var library = Session.Library;
                int outfitsBefore;
                DropResult drop;
                try {
                    outfitsBefore = RdbSkins.ReadAll(library.Root).Count();
                    drop = library.ImportDrop(paths.ToArray(), Session.Prefs.AutoFixLoader);
                } finally { after(); }
                bool newOutfit = RdbSkins.ReadAll(library.Root).Count() > outfitsBefore;
                return delegate {
                    if (newOutfit) openGroups.Add(Library.PackSlug(Library.OutfitPack));  // show the new one
                    if (drop.AddedAsi.Count > 0) openGroups.Add(Arrangement.Ungrouped);
                    Refresh();
                    TellImport(drop);
                    Session.RaiseModsChanged();
                };
            });
        }

        internal void TellImport(DropResult drop) {
            var errors = drop.Errors;
            var lines = new List<string>(drop.Notes);
            if (drop.AddedAsi.Count > 0)
                lines.Add("Added " + drop.AddedAsi.Count + " ASI mod" + (drop.AddedAsi.Count == 1 ? "" : "s") + " (starts Off — click Off → On below to enable): " + string.Join(", ", drop.AddedAsi.ToArray()));
            lines.AddRange(drop.Soft.Select(s => "Note: " + s));
            lines.AddRange(errors.Select(e => "Skipped: " + e));
            string summary = drop.WithTrials(drop.LastNote != null && drop.AddedAsi.Count == 0 && errors.Count == 0 ? drop.LastNote
                : drop.Mods == 0 ? "Nothing was added."
                : drop.Mods + (drop.Mods == 1 ? " mod brought in, off until you turn it on." : " mods brought in, off until you turn them on."));
            if (errors.Count == 0) Host.Say(summary, null);
            else Host.Say(summary + " " + errors.Count + " skipped. " + errors[0], string.Join(Environment.NewLine, errors.ToArray()));
            if (lines.Count == 0) return;
            Play(errors.Count > 0 ? ForgeSound.Warn : ForgeSound.ForgeImport);
            Host.ShowImport(new ImportNotice { Lines = lines, Tone = errors.Count > 0 ? Tone.Warn : drop.AnyAutoFix ? Tone.Accent : Tone.Good,
                Title = drop.Ok == 0 && errors.Count > 0 ? "Could not import dropped item"
                    : errors.Count > 0 ? "Imported with " + errors.Count + " skipped item" + (errors.Count == 1 ? "" : "s")
                    : drop.OnlyTrials ? "Added to " + TrialFile.Shown
                    : drop.AnyAutoFix ? "Auto-fixed for coexistence & imported (starts Off)" : "Imported cleanly (starts Off — toggle On when ready)" });
        }

        public void Delete(ModRow row) {
            var item = row.Item;
            if (!Ready || item.IsFeature) return;
            Play(ForgeSound.Warn);
            if (LiveBridge.IsGameRunning()) { Host.Say("Close Nioh 3 before deleting mod files.", null); return; }
            string name = row.Name, config = Session.Library.CompanionConfigPath(item);
            int extra = Session.Library.PackFileCount(item);
            Host.Ask(new ForgeQuestion { Title = "Delete mod", Tone = Tone.Danger, Yes = "Delete mod",
                Text = "Permanently remove \"" + name + "\" from your Nioh 3 folder?\n\nFile: " + item.Name + (item.Enabled ? " (currently On)" : " (currently Off)")
                    + (extra == 0 ? "" : ", and " + extra + (extra == 1 ? " file" : " files") + " that came with it")
                    + (item.IsModule ? " — removes the module subfolder." : " — cannot be undone without re-importing the mod."),
                OptionText = string.IsNullOrEmpty(config) ? null : "Also delete companion config file (" + System.IO.Path.GetFileName(config) + ")" },
                delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) DeleteNow(item, name, answer.Option && !string.IsNullOrEmpty(config)); });
        }

        void DeleteNow(Mod item, string name, bool withConfig) {
            Do("Deleting " + name + "...", delegate {
                var removed = Session.Library.Delete(item, withConfig);
                Record("MOD_DELETE", item.Name + " removed=" + string.Join(",", removed.ToArray()));
                return delegate {
                    try { Session.Names.Set(item.Name, ""); } catch { }
                    try { Session.Icons.Forget(item.Name); } catch { }
                    openDetails.Remove(item.Name);
                    Play(ForgeSound.ToggleOff);
                    Refresh();
                    Host.Say("Deleted " + name + " (" + string.Join(", ", removed.ToArray()) + ").", null);
                    Session.RaiseModsChanged();
                };
            });
        }
    }
}
