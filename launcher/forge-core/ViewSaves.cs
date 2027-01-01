using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // The Saves page: named saves (the ones of the game's own Saves page), backups of Mod Forge, and the files in the save folder.
    // Reading and copying happen beside the window's thread; while a copy runs no other one can be started.
    public sealed class SavesPage : ForgePage {
        readonly ForgeShell shell;
        readonly IForgeWindow window;
        readonly Action<Action> worker;
        int asked;
        bool read, busy, runs;
        LiveSavesSummary live = new LiveSavesSummary();
        string libraryRoot, active = "", putBack;

        internal SavesPage(ForgeShell shell, IForgeWindow window, Action<Action> worker) : base(shell.Session, window) {
            this.shell = shell;
            this.window = window;
            this.worker = worker;
            NewName = "";
            Slots = new List<SaveSlotRow>();
            Snapshots = new List<SnapshotRow>();
            LibrarySlots = new List<LibraryRow>();
        }

        // ---- what is on screen

        public bool Busy { get { return busy; } }           // a backup or a restore runs
        public string GameText { get { return runs ? "Nioh 3 is running. Now you can only make a backup." : "Nioh 3 is closed. You can change your saves."; } }
        public Tone GameTone { get { return runs ? Tone.Warn : Tone.Good; } }

        // Steam Cloud undid "Start a new save"; null: no.
        public string CloudText { get { return putBack == null ? null : "Steam Cloud put your old save back. It is kept as \"" + putBack + "\" too. Turn Steam Cloud off for Nioh 3, then press Start a new save again."; } }

        public string FolderText { get; private set; }
        public bool CanOpenFolder { get { return live.Exists; } }
        public IList<SaveSlotRow> Slots { get; private set; }
        public string NoSlotsText { get { return read && Slots.Count == 0 ? "There is no Nioh 3 save yet. Play once and save." : null; } }  // null: there are some

        public string NewName { get; set; }                 // the box beside "Back up now"
        public int NameLength { get { return 48; } }
        public bool CanTake { get { return live.Exists && !busy; } }
        public string SnapshotText { get; private set; }
        public IList<SnapshotRow> Snapshots { get; private set; }
        public string NoSnapshotsText { get { return read && Snapshots.Count == 0 ? "No backups yet." : null; } }

        public IList<LibraryRow> LibrarySlots { get; private set; }
        public string NoLibraryText { get; private set; }
        public bool CanOpenLibrary { get; private set; }
        public bool CanKeep { get { return live.Exists && CanRestore; } }
        public bool CanChange { get { return CanRestore; } }
        public string InUseText { get; private set; }      // null: there is no save
        public string KeepTip { get { return runs ? "Close Nioh 3 first" : "Keeps a full copy of the save you have now, under a name"; } }
        public string NewTip { get { return runs ? "Close Nioh 3 first" : "Keeps the save you have now as a named save, then starts an empty one. Your settings stay"; } }

        internal bool CanRestore { get { return !runs && !busy; } }
        internal bool GameRuns { get { return runs; } }

        // ---- reading

        public void Refresh() { Refresh(null); }

        void Refresh(Action then) {
            int mine = ++asked;
            worker(delegate {
                bool game = false, library = false;
                string root = null, wrong = null, name = "", cloud = null;
                var saves = new LiveSavesSummary();
                var snapshots = new List<SaveSnapshot>();
                var slots = new List<InGameLibrarySlot>();
                try {
                    game = LiveBridge.IsGameRunning();
                    saves = SaveSnapshotStore.InspectLiveSaves();
                    snapshots = SaveSnapshotStore.List();
                    slots = SaveSnapshotStore.ListInGameLibrarySlots();
                    root = SaveSnapshotStore.InGameLibraryRoot();
                    library = Directory.Exists(root);
                    name = SaveSnapshotStore.ActiveName();
                    cloud = SaveSnapshotStore.PutBackByCloud();
                } catch (Exception error) { wrong = error.Message; }
                window.Post(delegate {
                    if (mine == asked) {
                        read = true;
                        runs = game;
                        live = saves;
                        libraryRoot = root;
                        CanOpenLibrary = library;
                        active = name;
                        putBack = cloud;
                        Show(snapshots, slots);
                        if (wrong != null) Host.Say("Could not read the saves: " + wrong, null);
                    }
                    if (then != null) then();
                });
            });
        }

        void Show(List<SaveSnapshot> snapshots, List<InGameLibrarySlot> slots) {
            string where = string.IsNullOrEmpty(live.SaveRoot) ? "" : " (" + live.SaveRoot + ")";
            FolderText = live.Exists ? live.SaveRoot + "  ·  " + live.TotalFiles + " files  ·  " + SaveSnapshotStore.FormatKb(live.TotalBytes) : "Nioh 3 save folder not found yet" + where + ".";
            SnapshotText = "Only Mod Forge sees these. It also makes one by itself before it changes your save.";
            InUseText = live.Exists && live.Slots.Count > 0 ? "In use now: " + active + (slots.Any(l => l.IsActive) ? "" : " (not kept as a named save yet)") : null;
            NoLibraryText = slots.Count > 0 ? null : "No named saves yet.";
            Slots = KeepSame(Slots, live.Slots.Select(s => new SaveSlotRow(this, s)).ToList(), r => string.Join("\n", r.Folder, r.Text, r.Size, r.AccountText));
            Snapshots = KeepSame(Snapshots, snapshots.Select(s => new SnapshotRow(this, s)).ToList(), r => string.Join("\n", r.Folder, r.Name, r.Text));
            LibrarySlots = KeepSame(LibrarySlots, slots.Select(s => new LibraryRow(this, s)).ToList(), r => string.Join("\n", r.Folder, r.Name, r.Text, r.Active));
            Draw();
        }

        // Rows that stayed say it when the game or a copy locks them.
        void Draw() {
            foreach (var row in Snapshots) row.Settle();
            foreach (var row in LibrarySlots) row.Settle();
            Tell();
        }

        // ---- what a click does

        public void RefreshNow() {
            Play(ForgeSound.Tab);
            Refresh();
            Host.Say("Looked for your saves again.", null);
        }

        internal void OpenFolder(string folder) { shell.Follow(new ForgeLink { Page = ForgeLink.Folder, Target = folder }); }
        public void OpenSaves() { if (live.Exists) OpenFolder(live.SaveRoot); }
        public void OpenLibrary() {
            if (CanOpenLibrary) OpenFolder(libraryRoot);
            else Host.Say("There are no named saves yet.", null);
        }

        // Copies files beside the window's thread, then reads the page again and says what came of it. `kind` goes in the log; null: not.
        void Copy(Func<string> work, string kind, ForgeSound sound, Action then) {
            if (busy) return;
            busy = true;
            Draw();
            worker(delegate {
                string text = null;
                Exception wrong = null;
                try { text = work(); } catch (Exception error) { wrong = error; }
                window.Post(delegate {
                    busy = false;
                    if (wrong != null) Failed(wrong);
                    else {
                        Play(sound);
                        if (kind != null && text != null) Record(kind, text);
                        if (then != null) then();
                        if (text != null) Host.Say(text, null);  // null: there is a question first
                    }
                    Draw();
                    Refresh();  // also after an error: a part of it may be done
                });
            });
        }

        void Ask(string title, string text, string yes, Tone tone, Action then) {
            Host.Ask(new ForgeQuestion { Title = title, Text = text, Yes = yes, Tone = tone }, delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) then(); });
        }

        // ---- named saves

        void AskName(string title, string why, string yes, string name, Action<string> then) {
            Host.AskText(new ForgeTextQuestion { Title = title, Why = why, Label = "Name", Text = name, Hint = "For example: Ninja build", Yes = yes, MaxLength = SaveSnapshotStore.NameLength, Check = t => SaveSnapshotStore.NameProblem((t ?? "").Trim()) },
                delegate(string text) { if (text != null) then(text.Trim()); });
        }

        public void Keep() {
            if (!CanKeep) return;
            AskName("Keep the current save", "A full copy of your save under a name. You keep playing the current one.", "Keep", SaveSnapshotStore.NameProblem(active) == null ? active : "",
                name => Copy(() => SaveSnapshotStore.KeepAs(name).Message, "SAVELIB_KEEP", ForgeSound.ToggleOn, null));
        }

        public void StartNew() {
            if (!CanKeep) return;
            AskName("Start a new, empty save", "Your current save is kept as a named save first. Your settings stay.", "Next", "", delegate(string name) {
                if (!CanKeep) return;
                Ask("Start \"" + name + "\"?", "Your current save is kept as \"" + SaveSnapshotStore.KeptName() + "\". After that the game has no characters, until you make a new one.\n\n"
                    + "Turn Steam Cloud off first, or Steam can bring the old save back: in Steam right-click Nioh 3, Properties, General, Steam Cloud.\n\n"
                    + "Turn it on again when you have made your new character and closed the game. If Steam then asks which save to use, choose the one on this PC.", "Start new save", Tone.Warn,
                    () => Copy(() => SaveSnapshotStore.StartNew(name).Message, "SAVELIB_NEW", ForgeSound.ToggleOn, null));
            });
        }

        internal void Rename(InGameLibrarySlot s) {
            if (!CanRestore || s.IsActive) return;
            AskName("Rename \"" + s.Name + "\"", null, "Rename", s.Name, name => Copy(() => SaveSnapshotStore.RenameNamed(s, name).Message, "SAVELIB_RENAME", ForgeSound.ToggleOn, null));
        }

        internal void Delete(InGameLibrarySlot s) {
            if (!CanRestore || s.IsActive) return;
            Ask("Delete a named save", "Delete \"" + s.Name + "\"? It is gone for good, in the game too.\n\nThe save you play now stays.", "Delete", Tone.Danger,
                () => Copy(() => SaveSnapshotStore.DeleteNamed(s).Message, "SAVELIB_DELETE", ForgeSound.ToggleOff, null));
        }

        // ---- a zip that comes in

        public void Import() {
            if (busy) return;
            window.PickFiles(new ForgeFileQuestion { Title = "Import a backup", TypeName = "ZIP archive", Types = new[] { "zip" } }, delegate(IList<string> files) {
                if (files == null || files.Count == 0) return;
                SaveSnapshotStore.SaveImport import = null;
                bool asks = false;
                Copy(delegate {
                    import = SaveSnapshotStore.OpenZip(files[0]);
                    asks = import.OtherAccount || import.UnknownAccount;
                    return asks ? null : SaveSnapshotStore.FinishImport(import).Message;
                }, "SNAPSHOT_IMPORT", ForgeSound.ToggleOn, delegate {
                    if (asks) window.Post(() => AskImport(import));
                });
            });
        }

        void AskImport(SaveSnapshotStore.SaveImport import) {
            string text = import.OtherAccount
                ? "This save belongs to another Steam account (" + import.Account + "). Nioh 3 only opens saves of the account that made them, so it will not work with yours."
                : "This save belongs to the Steam account " + import.Account + ". It only works if you play with that account. There is no save on this PC yet to compare it with.";
            Host.Ask(new ForgeQuestion { Title = "Import \"" + import.Label + "\"?", Text = text + "\n\nIt becomes a backup. Your current save is not changed.", Yes = import.OtherAccount ? "Import anyway" : "Import", Tone = import.OtherAccount ? Tone.Warn : Tone.Normal },
                delegate(ForgeAnswer answer) {
                    if (answer == null || !answer.Yes || busy) { SaveSnapshotStore.DropImport(import); return; }
                    Copy(() => SaveSnapshotStore.FinishImport(import).Message, "SNAPSHOT_IMPORT", ForgeSound.ToggleOn, null);
                });
        }

        // ---- backups

        public void Take() {
            if (!CanTake) return;
            string name = NewName;
            Copy(() => SaveSnapshotStore.Create(name).Message, "SNAPSHOT_CREATE", ForgeSound.ToggleOn, delegate { NewName = ""; });
        }

        // In plain words, which slots go because the backup does not have them; null: none.
        static string Removes(Func<SaveSnapshotStore.LostSlots> what) {
            SaveSnapshotStore.LostSlots lost;
            try { lost = what(); } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }  // the restore says what is wrong
            var names = lost.Names.Select(SaveSlotRow.NameOf).Distinct().ToList();
            if (names.Count == 0) return null;
            string list = names.Count == 1 ? names[0] : string.Join(", ", names.Take(names.Count - 1).ToArray()) + " and " + names[names.Count - 1];
            return "This removes " + list + ", which " + (names.Count == 1 ? "is " : "are ") + (lost.AllNewer ? "newer than" : "not in") + " this copy. Your current save is backed up first.";
        }
        const string BackedUp = "Your current save is backed up first.";

        internal void Restore(SaveSnapshot s) {
            if (!CanRestore) return;
            string other = null;
            try { other = SaveSnapshotStore.OtherAccount(Path.Combine(s.FolderPath, "Savedata")); } catch (IOException) { } catch (UnauthorizedAccessException) { }
            string text = "Your save becomes this backup: \"" + s.Label + "\".\n\n" + (Removes(() => SaveSnapshotStore.LostBy(s)) ?? BackedUp);
            if (other != null) text = "This backup belongs to another Steam account (" + other + "). Nioh 3 will not open it with yours.\n\n" + text;
            Ask("Restore a backup", text, "Restore", other != null ? Tone.Warn : Tone.Normal, () => Copy(() => SaveSnapshotStore.Restore(s).Message, "SNAPSHOT_RESTORE", ForgeSound.ToggleOn, null));
        }

        internal void Export(SaveSnapshot s) {
            window.PickSave(new ForgeSaveQuestion { Title = "Export a backup", Name = s.Id + ".zip", TypeName = "ZIP archive", Type = "zip" }, delegate(string file) {
                if (file == null) return;
                Copy(delegate { SaveSnapshotStore.ExportZip(s, file); return "Exported the backup to " + Path.GetFileName(file) + "."; }, null, ForgeSound.ToggleOn, null);
            });
        }

        internal void Delete(SaveSnapshot s) {
            if (busy) return;
            Ask("Delete a backup", "Delete the backup \"" + s.Label + "\"?\n\nThe save you play now stays.", "Delete", Tone.Danger,
                () => Copy(delegate { SaveSnapshotStore.Delete(s); return "Deleted the backup \"" + s.Label + "\"."; }, "SNAPSHOT_DELETE", ForgeSound.ToggleOff, null));
        }

        internal void SwitchTo(InGameLibrarySlot s) {
            if (!CanRestore) return;
            string text = s.IsActive ? "Go back to \"" + s.Name + "\" as it was when you kept it?" : "Play \"" + s.Name + "\" from now on?";
            Ask(s.IsActive ? "Restore a named save" : "Switch the save", text + "\n\n" + (Removes(() => SaveSnapshotStore.LostBy(s)) ?? BackedUp), s.IsActive ? "Restore" : "Switch", Tone.Normal,
                () => Copy(() => SaveSnapshotStore.RestoreInGameLibrarySlot(s).Message, "SAVELIB_SWITCH", ForgeSound.ToggleOn, null));
        }

        internal static string When(DateTime time, string unknown) { return time > DateTime.MinValue ? time.ToString("yyyy-MM-dd HH:mm") : unknown; }
    }

    // One save slot of the game, as it is now.
    public sealed class SaveSlotRow {
        readonly SavesPage page;
        internal SaveSlotRow(SavesPage page, LiveSaveSlotInfo slot) {
            this.page = page;
            Folder = slot.FolderPath;
            Name = NameOf(slot.SlotName);
            Dim = slot.IsSystemOrAuto;
            Size = SaveSnapshotStore.FormatKb(slot.TotalBytes);
            Text = slot.SlotName + "  ·  " + slot.FileCount + (slot.FileCount == 1 ? " file" : " files") + "  ·  Last played " + SavesPage.When(slot.LastWriteLocal, "unknown time");
            if (!string.IsNullOrEmpty(slot.SteamId) && !string.Equals(slot.SteamId, slot.SlotName, StringComparison.OrdinalIgnoreCase)) AccountText = "ID " + slot.SteamId;
        }

        public string Folder { get; private set; }
        public string Name { get; private set; }
        public bool Dim { get; private set; }            // the game's own: settings and automatic copies
        public string Size { get; private set; }
        public string Text { get; private set; }
        public string AccountText { get; private set; }  // may be null
        public string AccountTip { get { return "Steam account folder"; } }
        public void Open() { page.OpenFolder(Folder); }

        internal static string NameOf(string slot) {
            const string recent = "RECENT_BACKUP_", save = "SAVEDATA";
            int number;
            if (string.IsNullOrEmpty(slot)) return "Save Slot";
            if (slot.Equals("SYSTEMSAVEDATA00", StringComparison.OrdinalIgnoreCase)) return "System Settings Save";
            if (slot.StartsWith(recent, StringComparison.OrdinalIgnoreCase)) return "Game Auto-Backup (" + slot.Substring(recent.Length) + ")";
            if (slot.StartsWith(save, StringComparison.OrdinalIgnoreCase) && slot.Length >= 10 && int.TryParse(slot.Substring(save.Length), out number)) return "Character Save Slot " + (number + 1);
            return slot;
        }
    }

    // A named backup.
    public sealed class SnapshotRow : ViewObject {
        readonly SavesPage page;
        readonly SaveSnapshot snapshot;
        internal SnapshotRow(SavesPage page, SaveSnapshot snapshot) {
            this.page = page;
            this.snapshot = snapshot;
            Text = snapshot.CreatedUtc + " UTC  ·  " + snapshot.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(snapshot.TotalBytes);
        }

        public string Folder { get { return snapshot.FolderPath; } }
        public string Name { get { return snapshot.Label; } }
        public string Text { get; private set; }
        public bool CanRestore { get { return page.CanRestore; } }
        public bool CanChange { get { return !page.Busy; } }  // Export and Delete
        public string RestoreTip { get { return page.GameRuns ? "Close Nioh 3 first" : "Your save becomes this backup. The current one is backed up first"; } }
        public string ExportTip { get { return "Saves this backup as a .zip, to keep it somewhere else or take it to another PC"; } }
        public string DeleteTip { get { return "Deletes this backup. The save you play now stays"; } }

        public void Restore() { page.Restore(snapshot); }
        public void Export() { page.Export(snapshot); }
        public void Open() { page.OpenFolder(Folder); }
        public void Delete() { page.Delete(snapshot); }
        internal void Settle() { RaiseIfChanged(CanRestore, CanChange, RestoreTip); }
    }

    // A named save: a slot of the library the game's own Saves page uses.
    public sealed class LibraryRow : ViewObject {
        readonly SavesPage page;
        readonly InGameLibrarySlot slot;
        internal LibraryRow(SavesPage page, InGameLibrarySlot slot) {
            this.page = page;
            this.slot = slot;
            Text = slot.FileCount + (slot.FileCount == 1 ? " file" : " files") + "  ·  " + SaveSnapshotStore.FormatKb(slot.TotalBytes) + "  ·  Last played " + SavesPage.When(slot.LastWriteLocal, "unknown");
        }

        internal string Folder { get { return slot.DataPath; } }
        public string Name { get { return slot.Name; } }
        public string Text { get; private set; }
        public bool Active { get { return slot.IsActive; } }
        public string ActiveTip { get { return "The save you play now came from this one"; } }
        public bool CanSwitch { get { return page.CanRestore; } }
        public bool CanChange { get { return page.CanRestore && !Active; } }  // Rename and Delete
        public string SwitchTip { get { return page.GameRuns ? "Close Nioh 3 first" + (Active ? "" : ", or switch in the game at the title screen") : Active ? "Goes back to this save as it was when you kept it. The current one is backed up first" : "Your save becomes this one. The current one is backed up first"; } }
        public string SwitchText { get { return Active ? "Restore" : "Switch"; } }       // on the one in use it is a way back, no switch
        public string SwitchName { get { return (Active ? "Restore the save " : "Switch to ") + Name; } }
        public string RenameTip { get { return Locked ?? "Gives this save another name"; } }
        public string DeleteTip { get { return Locked ?? "Deletes this named save. The save you play now stays"; } }
        string Locked { get { return page.GameRuns ? "Close Nioh 3 first" : Active ? "This save is in use. Switch to another one first" : null; } }

        public void Switch() { page.SwitchTo(slot); }
        public void Rename() { page.Rename(slot); }
        public void Delete() { page.Delete(slot); }
        internal void Settle() { RaiseIfChanged(CanSwitch, CanChange, SwitchTip, RenameTip, DeleteTip); }
    }
}
