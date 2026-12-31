using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // The Saves page: the game's save folder, named backups of it, and the slots of the in-game Save Manager.
    // Reading and copying happen beside the window's thread; while a copy runs no other one can be started.
    public sealed class SavesPage : ForgePage {
        readonly ForgeShell shell;
        readonly IForgeWindow window;
        readonly Action<Action> worker;
        int asked;
        bool read, busy, runs;
        LiveSavesSummary live = new LiveSavesSummary();
        string libraryRoot;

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
        public string GameText { get { return runs ? "Nioh 3 running · Restore locked (backup OK)" : "Nioh 3 closed · Safe to backup & restore"; } }
        public Tone GameTone { get { return runs ? Tone.Warn : Tone.Good; } }

        public string FolderText { get; private set; }
        public bool CanOpenFolder { get { return live.Exists; } }
        public IList<SaveSlotRow> Slots { get; private set; }
        public string NoSlotsText { get { return read && Slots.Count == 0 ? "No Nioh 3 save slots found yet. Launch Nioh 3 once to create a save." : null; } }  // null: there are some

        public string NewName { get; set; }                 // the box beside "Take snapshot"
        public int NameLength { get { return 48; } }
        public bool CanTake { get { return live.Exists && !busy; } }
        public string SnapshotText { get; private set; }
        public IList<SnapshotRow> Snapshots { get; private set; }
        public string NoSnapshotsText { get { return read && Snapshots.Count == 0 ? "No named snapshots yet. Type a label (e.g. Pre-DLC2, Before Respec) and click Take snapshot." : null; } }

        public IList<LibraryRow> LibrarySlots { get; private set; }
        public string NoLibraryText { get; private set; }
        public bool CanOpenLibrary { get; private set; }

        internal bool CanRestore { get { return !runs && !busy; } }
        internal bool GameRuns { get { return runs; } }

        // ---- reading

        public void Refresh() { Refresh(null); }

        void Refresh(Action then) {
            int mine = ++asked;
            worker(delegate {
                bool game = false, library = false;
                string root = null, wrong = null;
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
                } catch (Exception error) { wrong = error.Message; }
                window.Post(delegate {
                    if (mine == asked) {
                        read = true;
                        runs = game;
                        live = saves;
                        libraryRoot = root;
                        CanOpenLibrary = library;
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
            SnapshotText = "Backups stored in " + SaveSnapshotStore.SnapshotRoot() + " · Restoring always takes an automatic safety backup first.";
            NoLibraryText = slots.Count > 0 ? null : "No in-game Save Manager slots yet" + (string.IsNullOrEmpty(libraryRoot) ? "" : " (" + libraryRoot + ")") + ". Slots created in-game under Mod Menu -> Save files appear here automatically.";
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
            Host.Say("Refreshed Nioh 3 save slots and snapshots.", null);
        }

        internal void OpenFolder(string folder) { shell.Follow(new ForgeLink { Page = ForgeLink.Folder, Target = folder }); }
        public void OpenSaves() { if (live.Exists) OpenFolder(live.SaveRoot); }
        public void OpenLibrary() {
            if (CanOpenLibrary) OpenFolder(libraryRoot);
            else Host.Say("In-game Save Manager library will appear after launching Nioh 3 with the Saves mod on.", null);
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
                        if (kind != null) Record(kind, text);
                        if (then != null) then();
                        Host.Say(text, null);
                    }
                    Draw();
                    Refresh();  // also after an error: a part of it may be done
                });
            });
        }

        void Ask(string title, string text, string yes, Tone tone, Action then) {
            Host.Ask(new ForgeQuestion { Title = title, Text = text, Yes = yes, Tone = tone }, delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) then(); });
        }

        public void Take() {
            if (!CanTake) return;
            string name = NewName;
            Copy(() => SaveSnapshotStore.Create(name).Message, "SNAPSHOT_CREATE", ForgeSound.ToggleOn, delegate { NewName = ""; });
        }

        // In plain words, which slots go because the backup does not have them; null: none.
        static string Removes(SaveSnapshot s) {
            SaveSnapshotStore.LostSlots lost;
            try { lost = SaveSnapshotStore.LostBy(s); } catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }  // the restore says what is wrong
            var names = lost.Names.Select(SaveSlotRow.NameOf).Distinct().ToList();
            if (names.Count == 0) return null;
            string list = names.Count == 1 ? names[0] : string.Join(", ", names.Take(names.Count - 1).ToArray()) + " and " + names[names.Count - 1];
            return "This removes " + list + ", which " + (names.Count == 1 ? "is " : "are ") + (lost.AllNewer ? "newer than" : "not in") + " this backup. Your current saves are backed up first.";
        }

        internal void Restore(SaveSnapshot s) {
            if (!CanRestore) return;
            Ask("Restore save snapshot", "Restore save snapshot \"" + s.Label + "\"?\n\n" + (Removes(s) ?? "Your current live Nioh 3 saves will be backed up automatically first before restoring."), "Restore", Tone.Normal,
                () => Copy(() => SaveSnapshotStore.Restore(s).Message, "SNAPSHOT_RESTORE", ForgeSound.ToggleOn, null));
        }

        internal void Export(SaveSnapshot s) {
            window.PickSave(new ForgeSaveQuestion { Title = "Export Save Snapshot", Name = s.Id + ".zip", TypeName = "ZIP archive", Type = "zip" }, delegate(string file) {
                if (file == null) return;
                Copy(delegate { SaveSnapshotStore.ExportZip(s, file); return "Exported save snapshot to " + Path.GetFileName(file) + "."; }, null, ForgeSound.ToggleOn, null);
            });
        }

        internal void Delete(SaveSnapshot s) {
            if (busy) return;
            Ask("Delete backup snapshot", "Delete backup snapshot \"" + s.Label + "\"?\n\nYour live Nioh 3 saves are not affected.", "Delete", Tone.Danger,
                () => Copy(delegate { SaveSnapshotStore.Delete(s); return "Deleted backup snapshot \"" + s.Label + "\"."; }, "SNAPSHOT_DELETE", ForgeSound.ToggleOff, null));
        }

        internal void SwitchTo(InGameLibrarySlot s) {
            if (!CanRestore) return;
            Ask("Switch save slot", "Switch live Nioh 3 saves to library slot \"" + s.Name + "\"?\n\nYour current live saves will be backed up automatically first.", "Switch slot", Tone.Normal,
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
            Text = slot.SlotName + "  ·  " + slot.FileCount + (slot.FileCount == 1 ? " file" : " files") + "  ·  Updated " + SavesPage.When(slot.LastWriteLocal, "unknown time");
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
        public string RestoreTip { get { return page.GameRuns ? "Close Nioh 3 before restoring saves" : "Restore this snapshot into Nioh 3's Savedata folder (takes an automatic safety backup first)"; } }
        public string ExportTip { get { return "Export this save snapshot as a portable .zip archive"; } }
        public string DeleteTip { get { return "Delete this snapshot backup (does not touch your live game saves)"; } }

        public void Restore() { page.Restore(snapshot); }
        public void Export() { page.Export(snapshot); }
        public void Open() { page.OpenFolder(Folder); }
        public void Delete() { page.Delete(snapshot); }
        internal void Settle() { RaiseIfChanged(CanRestore, CanChange, RestoreTip); }
    }

    // A slot of the in-game Save Manager.
    public sealed class LibraryRow : ViewObject {
        readonly SavesPage page;
        readonly InGameLibrarySlot slot;
        internal LibraryRow(SavesPage page, InGameLibrarySlot slot) {
            this.page = page;
            this.slot = slot;
            Text = slot.FileCount + " files  ·  " + SaveSnapshotStore.FormatKb(slot.TotalBytes) + "  ·  " + SavesPage.When(slot.LastWriteLocal, "unknown");
        }

        internal string Folder { get { return slot.DataPath; } }
        public string Name { get { return slot.Name; } }
        public string Text { get; private set; }
        public bool Active { get { return slot.IsActive; } }
        public string ActiveTip { get { return "Currently active in-game Save Manager slot"; } }
        public bool CanSwitch { get { return page.CanRestore; } }
        public string SwitchTip { get { return page.GameRuns ? "Close Nioh 3 before switching save slots from Mod Forge (or switch live at the title screen in-game)" : "Load this in-game library slot into Nioh 3's Savedata folder (takes an automatic safety backup first)"; } }

        public void Switch() { page.SwitchTo(slot); }
        internal void Settle() { RaiseIfChanged(CanSwitch, SwitchTip); }
    }
}
