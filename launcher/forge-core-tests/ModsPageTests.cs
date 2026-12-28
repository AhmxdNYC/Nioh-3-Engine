using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // A window that only writes down what it was asked. Answer says yes to questions.
        sealed class FakeHost : IForgeWindow {
            public string Said, SaidTip;
            public ForgeLink Opened;
            public ImportNotice Notice;
            public ForgeQuestion Asked;
            public ForgeAnswer Answer = new ForgeAnswer { Yes = true };
            public ForgeTextQuestion TextAsked;
            public ForgePackQuestion PackAsked;
            public ForgePackAnswer Pack;
            public string Text;
            public void Post(Action action) { action(); }
            public void Say(string text, string tip) { Said = text; SaidTip = tip; }
            public void Open(ForgeLink link) { Opened = link; }
            public void ShowImport(ImportNotice notice) { Notice = notice; }
            public void Ask(ForgeQuestion question, Action<ForgeAnswer> then) { Asked = question; then(Answer); }
            public void AskText(ForgeTextQuestion question, Action<string> then) { TextAsked = question; then(Text); }
            public string Folder;
            public IList<string> Files;
            public ForgeText Shown;
            public ReportForm Report;
            public bool Closed;
            public void PickFolder(string title, Action<string> then) { then(Folder); }
            public void PickFiles(ForgeFileQuestion question, Action<IList<string>> then) { then(Files); }
            public string SaveTo, Copied, CopyError;
            public ForgeSaveQuestion SaveAsked;
            public void PickSave(ForgeSaveQuestion question, Action<string> then) { SaveAsked = question; then(SaveTo); }
            public void Copy(string text, Action<string> then) { Copied = text; then(CopyError); }
            public void ShowText(ForgeText text) { Shown = text; }
            public void ShowReport(ReportForm form) { Report = form; }
            public void Close() { Closed = true; }
            public void PickIcon(ForgeIconQuestion question, Action<string> then) { then(Text); }
            public void EditPack(ForgePackQuestion question, Action<ForgePackAnswer> then) { PackAsked = question; then(Pack); }
        }

        static ModGroup GroupOf(ModsPage page, string name) { return page.Groups.FirstOrDefault(g => g.Name == name); }
        static ModRow RowOf(ModsPage page, string file) { return page.Groups.SelectMany(g => g.Parts).SelectMany(p => p.Rows).FirstOrDefault(r => r.File == file); }
        static ForgeMenuItem ItemOf(IList<ForgeMenuItem> menu, string text) { return menu.FirstOrDefault(i => i.Text == text); }

        static void ModsPageTests(string temp) {
            string backups = SaveSnapshotStore.GameFolder;
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;  // whatever else runs on this PC
                var g = new FakeGame(temp, "mods-page");
                g.Put("Nioh3Engine.asi", "ENGINE");
                foreach (string name in new[] { "EngineFix", "BossRush", "Training" }) g.Module(name);
                g.Put("alpha.asi", "A");
                g.Put("beta.asi.shrine-off", "B");
                var host = new FakeHost();
                var session = new ForgeSession(Path.Combine(temp, "mods-page-state", "folder.txt"));
                session.Prefs.LaunchWithGame = false;
                var page = new ModsPage(session, host) { Worker = work => work() };
                int changes = 0;
                page.Changed += () => changes++;
                Check(!page.Ready && !page.CanInstall && page.EmptyText == "Choose the game folder." && page.Groups.Count == 0, "mods page without a game folder says to choose one");
                page.Import(new[] { "x.zip" });
                Check(host.Said == "Choose the game folder before importing mods.", "an install without a game folder is refused");

                session.Open(g.Dir, true);
                Check(File.ReadAllText(session.SettingsPath) == session.Root && SaveSnapshotStore.GameFolder == session.Root, "opening a folder remembers it, and the saves belong to the same game");
                Check(page.Ready && page.CanInstall && changes == 1, "opening a folder reads the mods page once");
                PageListTests(page, host, session, g);
                PageSortTests(page, host);
                PageCardTests(temp);
                PageSlowTests(page, host, g, temp);
            } finally { SaveSnapshotStore.GameFolder = backups; LiveBridge.GameRunningOverride = over; }
        }

        // The mods whose manifests we ship with one Card= are one line with one switch; opened, each has its own. Only
        // Training is one now, so Boss Rush and the Style Meter stand in for a second one here.
        static void PageCardTests(string temp) {
            var g = new FakeGame(temp, "mods-card");
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string source in new[] { "BossRush=bossrush", "StyleMeter=stylemeter", "Training=Nioh3Training", "ComboTrials=combotrials", "Carnage=carnage" }) {
                string name = source.Split('=')[0];
                g.Module(name);
                string text = File.ReadAllText(FindRepoFile("mod/" + source.Split('=')[1] + "/manifest.ini"), System.Text.Encoding.UTF8);
                g.Put(ModCatalog.ShippedFind(name).Dir + "/manifest.ini", name == "StyleMeter" || name == "BossRush" ? text.Replace("Category=Combat & Gameplay", "Category=Modes").Replace("Category=Modes", "Category=Modes\nCard=Bosses") : text);
            }
            var host = new FakeHost();
            var session = new ForgeSession(Path.Combine(temp, "mods-card-state", "folder.txt"));
            session.Prefs.LaunchWithGame = false;
            var page = new ModsPage(session, host) { Worker = work => work() };
            session.Open(g.Dir, true);
            foreach (var closed in page.Groups.Where(x => !x.Open).ToList()) closed.Flip();
            Func<List<ModRow>> rows = () => page.Groups.SelectMany(x => x.Parts).SelectMany(p => p.Rows).ToList();
            Func<string, bool> on = name => new Library(g.Dir).Read().First(m => m.ModuleKey == name).Enabled;
            Func<string> all = () => string.Join(", ", rows().Select(r => r.Name + (r.IsCard ? "=" + r.CardText : "")).ToArray());
            Func<string, ModRow> cardOf = name => rows().FirstOrDefault(r => r.IsCard && r.Name == name);
            var bosses = cardOf("Bosses");
            var training = cardOf("Training");
            Check(bosses != null && training != null && bosses.CardText.EndsWith(" of 2 on") && training.CardText.EndsWith(" of 2 on") && rows().Count == 3, "Boss Rush and one more are one line, Training and Combo Trials another: " + all());
            if (bosses == null || training == null) return;
            bosses.FlipDetails();
            training.FlipDetails();
            Check(string.Join(", ", rows().Where(r => r.InCard).Select(r => r.Name).ToArray()) == "Boss Rush, Style Meter, Training, Combo Trials" && !rows().First(r => !r.IsCard && !r.InCard).InCard, "opened, each has its own under it: " + all());
            if (bosses.On) bosses.Toggle();
            Check(!bosses.On && bosses.CardText == "0 of 2 on" && !on("StyleMeter") && !on("BossRush") && on("Training") && on("Carnage"), "its switch turns both off and nothing else");
            bosses.Toggle();
            Check(bosses.On && bosses.CardText == "2 of 2 on" && on("StyleMeter") && on("BossRush") && !host.Said.Contains("Restart"), "and both on: " + host.Said);
            var over = LiveBridge.GameRunningOverride;
            LiveBridge.GameRunningOverride = () => true;
            try {
                rows().First(r => r.Name == "Boss Rush").Toggle();
                Check(bosses.On && bosses.CardText == "1 of 2 on" && !on("BossRush") && on("StyleMeter") && !host.Said.Contains("Restart"), "one of them alone; Boss Rush goes off while the game runs: " + host.Said);
                rows().First(r => r.Name == "Training" && r.InCard).Toggle();
                Check(!on("Training") && on("ComboTrials") && host.Said.Contains("Restart the game to apply."), "Training says that it needs a restart: " + host.Said);
                if (training.On) training.Toggle();
                training.Toggle();
                Check(training.On && host.Said.Contains("Restart the game to apply it to Training."), "the card names the ones that wait for a restart: " + host.Said);
            } finally { LiveBridge.GameRunningOverride = over; }
            page.Search = "rush";
            Check(rows().Count == 1 && rows()[0].Name == "Boss Rush" && !rows()[0].InCard, "a search for one of them shows that one: " + all());
            page.Search = "";
        }

        static void PageListTests(ModsPage page, FakeHost host, ForgeSession session, FakeGame g) {
            var other = GroupOf(page, "Other mods");
            Check(other != null && other.ActiveText == "1/2 active" && other.ArrowText == "Show 2 mods" && !other.Open && other.Parts.Count == 0 && page.ShowDropBox, "loose mods share one closed group: " + string.Join(", ", page.Groups.Select(x => x.Name).ToArray()));
            other.Flip();
            var row = RowOf(page, "alpha.asi");
            Check(other.Open && other.ArrowText == "Hide mods" && row != null && row.On && row.SwitchText == "On" && !page.ShowDropBox && RowOf(page, "beta.asi").Last, "an open group shows its mods");

            int raised = 0, quiet = 0;
            row.PropertyChanged += (s, e) => raised++;
            RowOf(page, "beta.asi").PropertyChanged += (s, e) => quiet++;
            row.Toggle();
            Check(!row.On && row.SwitchText == "Off" && host.Said.EndsWith(" disabled.") && File.Exists(g.At("alpha.asi.shrine-off")), "the switch turns a mod off, says so, and the same row shows it");
            Check(ReferenceEquals(row, RowOf(page, "alpha.asi")) && ReferenceEquals(other, GroupOf(page, "Other mods")) && raised == 1 && quiet == 0, "only the row that changed says so (" + raised + ", " + quiet + ")");
            var parts = other.Parts;
            page.Refresh();
            Check(ReferenceEquals(parts, other.Parts) && raised == 1, "reading again without a change keeps every list");

            page.Search = "alpha";
            Check(page.Groups.Count == 1 && page.CountText.StartsWith("1 of ") && page.Groups[0].Open && page.EmptyText == null, "a search opens the groups with a hit");
            page.Search = "nothing like it";
            Check(page.Groups.Count == 0 && page.EmptyText == "No mods match \"nothing like it\". Press Esc to clear the search.", "a search without a hit says so");
            page.Reveal("alpha.asi");
            Check(page.Search == "" && RowOf(page, "alpha.asi") != null && host.Opened.Page == ForgeLink.Mods && host.Opened.Files[0] == "alpha.asi", "going to a hidden mod clears the search and opens its group");
            page.SetFilter("on");
            Check(page.Title == "Active" && RowOf(page, "alpha.asi") == null && page.Filters.Single(f => f.Selected).Id == "on", "the Active list leaves out mods that are off");
            page.SetFilter("all");

            row.FlipDetails();
            Check(row.Details != null && row.Details.TypeText == "ASI" && row.Details.MetaText.EndsWith("1 KB"), "details: type, file and size (" + (row.Details == null ? "none" : row.Details.MetaText) + ")");
            page.Rename("alpha.asi", "My mod");
            Check(row.Name == "My mod" && row.Details.MetaText.StartsWith("alpha.asi"), "a new name shows at once, with the file in the details");
            host.Text = null;
            ItemOf(row.Menu(), "Rename").Run();
            Check(host.TextAsked.Text == "My mod" && row.Name == "My mod", "closing the rename question keeps the name");
            host.Text = "";
            ItemOf(row.Menu(), "Rename").Run();
            Check(row.Name != "My mod" && row.Name == host.TextAsked.Hint, "an empty name brings back the mod's own");
            row.FlipDetails();
            Check(row.Details == null && ItemOf(row.Menu(), "Delete...").Tone == Tone.Danger && RowOf(page, "beta.asi").Problems.Count == 0, "closed details are gone from the row");
        }

        static void PageSortTests(ModsPage page, FakeHost host) {
            Check(page.AddCategory("Mine") && GroupOf(page, "Mine") != null && GroupOf(page, "Mine").ActiveText == "Drop mods here", "a new category is an empty group to drop mods on");
            Check(!page.AddCategory("Mine") && host.Said.Length > 0, "the same category twice is refused");
            var row = RowOf(page, "alpha.asi");
            var mine = page.Categories.First(c => c.Name == "Mine");
            Check(page.CanDrop(row.Drag, mine.Place) && !page.CanDrop(row.Drag, new DropPlace { Category = "X", File = "y", PackId = "pack:z" }), "a mod goes to a category, not into another pack");
            page.Drop(row.Drag, mine.Place, false);
            Check(host.Said.EndsWith(" moved to Mine.") && mine.Count == "1" && GroupOf(page, "Mine").ActiveText == "0/1 active", "a dropped mod is in its new category");
            host.Pack = new ForgePackAnswer { Name = "Duo", Files = new[] { "alpha.asi", "beta.asi" } };
            page.NewPack();
            var duo = GroupOf(page, "Duo");
            Check(duo != null && duo.PackId != null && duo.ActiveText == "0/2 active" && host.PackAsked.Check("", host.Pack.Files) == "Enter a pack name." && host.PackAsked.Check("A", new string[0]) != null, "a new pack is a group of its own");
            ItemOf(duo.Menu(), "Turn all on").Run();
            Check(duo.ActiveText == "2/2 active" && host.Said == "Duo turned On (2 modules).", "a pack turns on as a whole");
            host.Pack = new ForgePackAnswer { Ungroup = true };
            ItemOf(duo.Menu(), "Edit, rename or ungroup...").Run();
            Check(GroupOf(page, "Duo") == null && host.PackAsked.CanUngroup, "ungrouping keeps the mods and drops the pack");
        }

        // Slow work runs beside the window's thread: here it is held back, to look at the page meanwhile.
        static void PageSlowTests(ModsPage page, FakeHost host, FakeGame g, string temp) {
            string drop = Path.Combine(temp, "gamma.asi");
            File.WriteAllText(drop, "G");
            Action work = null;
            page.Worker = w => work = w;
            page.Import(new[] { drop });
            Check(page.BusyText == "Bringing in a mod..." && !page.CanInstall && !File.Exists(g.At("gamma.asi.shrine-off")), "an install says that it is busy");
            page.EnableAll();
            Check(host.Said == "Wait a moment: bringing in a mod...", "nothing else changes the mods meanwhile");
            work();
            Check(page.BusyText == null && page.CanInstall && File.Exists(g.At("gamma.asi.shrine-off")) && host.Notice != null && host.Notice.Tone == Tone.Good, "after the install the page is free again and shows what came in");
            page.SetFilter("all");
            page.Reveal("gamma.asi");
            var row = RowOf(page, "gamma.asi");
            page.Worker = w => w();
            host.Answer = new ForgeAnswer();
            page.Delete(row);
            Check(File.Exists(g.At("gamma.asi.shrine-off")) && host.Asked.Tone == Tone.Danger, "no to the delete question deletes nothing");
            host.Answer.Yes = true;
            page.Delete(row);
            Check(!File.Exists(g.At("gamma.asi.shrine-off")) && RowOf(page, "gamma.asi") == null && host.Said.StartsWith("Deleted "), "yes deletes the mod and its row");
            page.Import(new[] { Path.Combine(temp, "not-there.zip") });
            Check(page.BusyText == null && page.CanInstall, "a failed install does not leave the page busy (" + host.Said + ")");
        }
    }
}
