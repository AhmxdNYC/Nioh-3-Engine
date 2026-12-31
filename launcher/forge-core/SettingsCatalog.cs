using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // What our mods say about their settings in mod/settings/catalog.json, beside the rows of the settings page (SettingsStore reads those). The
    // file belongs to the mods, Mod Forge only carries a copy: no setting of a mod is named in this code. {"Nioh3Name": {...}}, all of it optional:
    //   "hotkeys"   {"name", "priority", "rows": [...]}: the shortcuts of a mod whose manifest declares none ([Hotkey]), and what a
    //               manifest cannot say about one (AddOwn in Keybinds.cs says what a row has)
    //   "profiles"  {"desktop": {"set": ["Section.Key=1"], "note": "what the player reads"}}: what a quick profile sets in it
    //   "pages"     a settings page that the mod describes whole: {"source", "id", "name", "group", "everyMs", "rows": [...]}; a row with "live"
    //               applies while the game runs, after "everyMs"; with "liveWhile" ("Section.Key") only as long as that one is on, else it says "otherwise"
    //   "live"      {"everyMs", "keys": ["Section.Key", "Section.*"]}: what the mod re-reads from its ini while the game runs
    //   "forgeUses" {"reportUrl": ["Section.Key", ...]}: settings that Mod Forge itself reads or writes, by what it uses them for; older names after it
    //   "reportAreas" {"stream": {...}}: what belongs to an area of a report (ReportIndex.cs): "settings" that say something about it, "tags": first
    //               words of log lines of any mod, "words": first words of the lines of this mod's own log, "X*" for every word that begins so. The order counts.
    //   "resetKeeps" ["Section.Key"]: what "Reset all mods" leaves alone: the switch for the whole mod, share codes, names, a recording that runs
    // and in a row of "settings" or of a page:
    //   "choiceLabels"      {"0": "0 — Off"}: the words for its choices
    //   "forgeExperimental" what "experimental" is in Mod Forge, when the menu in the game says something else
    //   "twin"      "Section.Key": this row is the same setting in other words; the choices of both stand in the same order
    // The copy inside the program counts, not a catalog.json in the game folder: that one can be older than Mod Forge.
    internal static class SettingsCatalog {
        static readonly Lazy<Dictionary<string, object>> file = new Lazy<Dictionary<string, object>>(() => Read("Shrine.catalog.json"));
        internal static Block ReadFile(string resource) { return new Block("", Read(resource)); }  // another file the program carries (ForgeNames)

        static Dictionary<string, object> Read(string resource) {
            using (var stream = typeof(SettingsCatalog).Assembly.GetManifestResourceStream(resource))
            using (var reader = new StreamReader(stream, Encoding.UTF8))
                return (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 }.DeserializeObject(reader.ReadToEnd());
        }

        // One block of the file: a mod, or a part of it.
        internal sealed class Block {
            readonly Dictionary<string, object> d;
            internal readonly string Stem;   // the mod it belongs to: "Nioh3Training"
            internal Block(string stem, object value) { Stem = stem; d = value as Dictionary<string, object> ?? new Dictionary<string, object>(); }

            object Get(string name) { object v; return d.TryGetValue(name, out v) ? v : null; }
            internal string Text(string name) { object v = Get(name); return v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : ""; }
            internal bool Flag(string name) { return Get(name) is bool && (bool)Get(name); }
            internal int Number(string name) { int n; return int.TryParse(Text(name), NumberStyles.Integer, CultureInfo.InvariantCulture, out n) ? n : 0; }
            internal IEnumerable<string> Names { get { return d.Keys; } }
            internal bool Has(string name) { return Get(name) != null; }
            internal Block Part(string name) { return new Block(Stem, Get(name)); }
            internal IEnumerable<Block> Rows(string name) { return (Get(name) as object[] ?? new object[0]).Select(o => new Block(Stem, o)); }
            internal IEnumerable<string> Texts(string name) { return (Get(name) as object[] ?? new object[0]).Select(o => Convert.ToString(o, CultureInfo.InvariantCulture)); }
        }

        static readonly Lazy<Block[]> mods = new Lazy<Block[]>(() => file.Value.Select(kv => new Block(kv.Key, kv.Value)).ToArray());
        internal static IEnumerable<Block> Mods { get { return mods.Value; } }

        // The mod whose ini has the row: "owner" of a row that stands on the page of another mod.
        static string StemOf(Block row) { return row.Has("owner") ? "Nioh3" + row.Text("owner") : row.Stem; }

        // The rows by "Nioh3Name\nSection.Key", and by the setting that they are the twin of. A page asks for each of its rows.
        static readonly Lazy<Dictionary<string, Block>> rows = new Lazy<Dictionary<string, Block>>(() => Index(r => r.Text("section") + "." + r.Text("key"))),
            twins = new Lazy<Dictionary<string, Block>>(() => Index(r => r.Text("twin")));
        static Dictionary<string, Block> Index(Func<Block, string> name) {
            var found = new Dictionary<string, Block>(StringComparer.OrdinalIgnoreCase);
            foreach (Block r in Mods.SelectMany(m => m.Rows("settings"))) {
                string at = StemOf(r) + "\n" + name(r);
                if (name(r).Length > 0 && !found.ContainsKey(at)) found.Add(at, r);
            }
            return found;
        }
        static Block Find(Lazy<Dictionary<string, Block>> all, string stem, string section, string key) {
            Block row;
            return all.Value.TryGetValue(stem + "\n" + section + "." + key, out row) ? row : null;
        }

        // The row of a setting, or null.
        internal static Block Row(string stem, string section, string key) {
            return Find(rows, stem, section, key);
        }

        // The row that says the same as this setting in other words, or null.
        internal static Block TwinOf(string stem, string section, string key) {
            return Find(twins, stem, section, key);
        }

        static volatile HashSet<string> installedKeeps = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        static readonly Lazy<HashSet<string>> defaultKeeps = new Lazy<HashSet<string>>(() =>
            new HashSet<string>(ModCatalog.DefaultResetKeeps.Select(k => k[0] + "\n" + k[1]), StringComparer.OrdinalIgnoreCase));
        internal static void SetInstalledKeeps(IEnumerable<KeyValuePair<string, string>> entries) {
            var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var e in entries ?? new KeyValuePair<string, string>[0])
                if (!string.IsNullOrEmpty(e.Key) && !string.IsNullOrEmpty(e.Value)) set.Add(e.Key + "\n" + e.Value);
            installedKeeps = set;
        }
        internal static bool KeepsAtReset(string stem, string section, string key) {
            string full = stem + "\n" + section + "." + key;
            return installedKeeps.Contains(full) || defaultKeeps.Value.Contains(full);
        }

        // The settings that Mod Forge uses for this, each as { "Section", "Key" }, the present name first. Never empty: a use that no mod declares is
        // a mistake in the build, and must not pass for "nothing set" (one of them says what a report has to leave out).
        internal static string[][] Uses(string what) {
            var keys = Mods.SelectMany(m => m.Part("forgeUses").Texts(what)).Select(Split).ToArray();
            if (keys.Length == 0) throw new InvalidDataException("No mod says which setting is " + what + ".");
            return keys;
        }

        // "Section.Key" -> { "Section", "Key" }
        internal static string[] Split(string full) {
            int dot = full.IndexOf('.');
            return dot > 0 ? new[] { full.Substring(0, dot), full.Substring(dot + 1) } : new[] { "", full };
        }
    }
}
