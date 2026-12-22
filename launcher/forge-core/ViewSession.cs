using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // The game folder that is open, and everything read from it. All pages share one.
    public sealed class ForgeSession {
        public readonly string SettingsPath;   // the file with the chosen game folder
        public readonly ForgePrefs Prefs;
        public readonly Names Names = new Names(null);
        public readonly ModIcons Icons = new ModIcons();
        public Library Library { get; private set; }
        public SettingsStore Settings { get; private set; }
        public KeybindStore Keybinds { get; private set; }
        public bool Ready { get { return Library != null; } }
        public string Root { get { return Library != null ? Library.Root : null; } }

        public event Action Opened;        // another game folder
        public event Action ModsChanged;   // a mod was switched, added or deleted: pages other than Mods may show old facts
        public event Action SettingsChanged;  // a setting was saved: keys may be other ones now

        public ForgeSession(string settingsPath) {
            SettingsPath = settingsPath;
            Prefs = ForgePrefs.Load(settingsPath);
        }

        // Opens a game folder; `remember` keeps it for the next start. An error leaves the folder that was open.
        public void Open(string path, bool remember) {
            var candidate = new Library(EngineLayout.FindGame(path) ?? path);  // picking Nioh3Engine\ means the game above it
            LegacyAsiRepair.Run(candidate.Root);  // what an older version left there; also shader files a deleted mod changed
            RdbSkins.OpenFolder(candidate.Root);  // before the list: it says which outfits are on
            int count = candidate.Read().Count;
            var settings = new SettingsStore(candidate.Root);
            var keybinds = new KeybindStore(candidate.Root);
            if (remember) {
                Directory.CreateDirectory(Path.GetDirectoryName(SettingsPath));
                string temp = SettingsPath + "." + Guid.NewGuid().ToString("N");
                try {
                    AtomicIo.WriteBeside(temp, SettingsPath, candidate.Root);
                    AtomicIo.PutInPlace(temp, SettingsPath);
                } finally {
                    if (File.Exists(temp)) File.Delete(temp);
                }
            }
            Names.Bind(candidate.Root);
            Icons.Bind(candidate.Root);
            Library = candidate;
            SaveSnapshotStore.GameFolder = candidate.Root;  // the saves always belong to the same game as the mods
            Settings = settings;
            Keybinds = keybinds;
            LaunchGuard.WriteForgePath(candidate.Root, ForgePlatform.ExePath());
            SyncKeybinds();
            settingsSeen = keysSeen = DiskSignature();
            ActivityLog.Record(candidate.Root, "SELECT_FOLDER", "mods=" + count + " persist=" + remember);
            if (Opened != null) Opened();
        }

        // How often the settings and the keys were read again. The rows of a page belong to one reading: after another one it draws again.
        internal int SettingsReadings { get; private set; }
        internal int KeyReadings { get; private set; }
        // How the disk was when they were read. Only a reading sets these: a page that is drawn again still shows the old values.
        long settingsSeen, keysSeen;
        internal bool SettingsAreOld { get { return DiskSignature() != settingsSeen; } }
        internal bool KeysAreOld { get { return DiskSignature() != keysSeen; } }

        // Mod Forge's own change of a file is known already, unless somebody else changed one before it.
        internal T Save<T>(Func<T> save) {
            long before = DiskSignature();
            T result = save();
            long after = DiskSignature();
            if (settingsSeen == before) settingsSeen = after;
            if (keysSeen == before) keysSeen = after;
            return result;
        }

        internal void SyncKeybinds() {
            if (Keybinds == null || Settings == null) return;
            KeyReadings++;
            keysSeen = DiskSignature();
            try { Keybinds.Reload(Library, Settings); } catch { }
        }

        internal void SyncSettings() {
            if (Settings == null) return;
            SettingsReadings++;
            settingsSeen = DiskSignature();
            try { Settings.Reload(); } catch { }
        }

        internal void RaiseSettingsChanged() { if (SettingsChanged != null) SettingsChanged(); }
        internal void RaiseModsChanged() { if (ModsChanged != null) ModsChanged(); }

        // Changes when one of the settings files changed, or a mod's file came, went or is another one. The game's own menu writes the
        // same settings files, and a player may copy a mod in by hand.
        public long DiskSignature() {
            if (Library == null) return 0;
            var paths = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
            paths.Add(EngineLayout.At(Library.Root, Library.EngineIni));
            if (Settings != null)
                foreach (var c in Settings.Categories)
                    if (!string.IsNullOrEmpty(c.IniPath)) paths.Add(c.IniPath);
            if (Keybinds != null)
                foreach (var k in Keybinds.Entries)
                    if (!string.IsNullOrEmpty(k.IniPath)) paths.Add(k.IniPath);
            AddModFiles(paths);
            long sig = paths.Count;
            foreach (string p in paths) {
                try {
                    sig = unchecked(sig * 31 + p.GetHashCode());  // a mod that is off is the same file with another name
                    var fi = new FileInfo(p);
                    sig = unchecked(sig * 31 + (fi.Exists ? fi.LastWriteTimeUtc.Ticks ^ fi.Length : 0));
                } catch { }
            }
            return sig;
        }

        static readonly string[] ModFiles = { ".asi", ".dll", ".shrine-off", ".addon64", ".addon" };
        void AddModFiles(ICollection<string> paths) {
            string root = Library.Root;
            var folders = EngineLayout.Roots(root).ToList();
            folders.AddRange(new[] { "plugins", "scripts", "update" }.Select(d => EngineLayout.At(root, d)));
            foreach (string group in Library.ModuleDirs.Concat(new[] { RdbSkins.SkinsFolder })) {
                string dir = EngineLayout.At(root, group);
                folders.Add(dir);
                try { if (Directory.Exists(dir)) foreach (string sub in Directory.GetDirectories(dir)) { folders.Add(sub); paths.Add(sub); } } catch (IOException) { } catch (UnauthorizedAccessException) { }
            }
            foreach (string dir in folders)
                try {
                    if (!Directory.Exists(dir)) continue;
                    foreach (string file in Directory.GetFiles(dir)) if (ModFiles.Contains(Path.GetExtension(file).ToLowerInvariant())) paths.Add(file);
                } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        public string Shown(Mod mod) { return Names.Shown(mod.Name, mod.DisplayName); }
    }
}
