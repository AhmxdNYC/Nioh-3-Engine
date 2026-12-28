using System;
using System.Collections.Generic;
using System.Linq;

// What Mod Forge knows about our modules. The mods' own manifest.ini files are the source: Library reads the installed ones and
// hands them to SetInstalled, and Shipped is the same data put in at build time, for a mod that is not installed or
// whose manifest cannot be read (an old install, a report from another PC). Adding a mod needs no edit here.
// Linux twin: linux/mod_catalog.py. Self-contained: tests/reportindex_cli.cs builds it with ShippedMods, SettingsCatalog.cs and ReportIndex.cs alone.
namespace Shrine {
    public sealed class ModInfo {
        public string Name, Dll, Dir;            // [Mods] key; file name; "Mods/X", "Performance/X" or "Mods/Tools/X"
        public int Order = 10000;                // the loader's order (10000 = none given)
        public bool Hidden;                      // a tool or helper: no card
        public string DisplayName = "", Description = "", Category = "", ReportArea = "";
        public int IniPollMs;                    // the mod re-reads its ini about this often (0 = at start only)
        public string ProfileGroup = "";         // "gameplay", "performance" or "": which quick-profile group switches it
        public bool DefaultOn = true;            // false: off until the player turns it on, pack switches leave it off
        public string Stem { get { int dot = (Dll ?? "").LastIndexOf('.'); return dot > 0 ? Dll.Substring(0, dot) : Dll ?? ""; } }
    }

    public static class ModCatalog {
        // The pack Mod Forge shows one of our mods, or one of its features (Name/Id), in while the player has made no other; null = none.
        public static string DefaultPackOf(string name) {
            var pack = DefaultPacks.FirstOrDefault(p => p.Skip(1).Contains(name, StringComparer.OrdinalIgnoreCase))
                ?? DefaultPacks.FirstOrDefault(p => name.IndexOf('/') > 0 && p.Skip(1).Contains(name.Substring(0, name.IndexOf('/')) + "/*", StringComparer.OrdinalIgnoreCase));
            return pack != null ? pack[0] : null;
        }

        // ShippedMods is made from the mods' manifests when Mod Forge is built (release/gen_modules.py --forge-cs) and is in no commit:
        // a mod that is added, changed or removed needs no edit here, and none may be made by hand (release/tests/test_forge_no_copies.py).
        public static readonly ModInfo[] Shipped = ShippedMods.Mods;
        // launcher/forge-core/default_packs.ini: a pack's name, then what is in it (Name of a mod, Name/Id of one of its features, Name/* of all)
        static readonly string[][] DefaultPacks = ShippedMods.DefaultPacks;
        // Earlier mods of ours that another one took the place of (ship.ini Replaces=): { old, new }, and the files that are moved out
        public static readonly string[][] Replaced = ShippedMods.Replaced;
        public static readonly string[] Retired = ShippedMods.Retired;
        public static readonly string[][] DefaultResetKeeps = ShippedMods.DefaultResetKeeps;

        static volatile ModInfo[] all = Shipped;
        static volatile Dictionary<string, string> areas = AreaMap(Shipped);

        // Shipped modules with the installed manifests laid over them, in load order.
        public static ModInfo[] All { get { return all; } }

        public static void SetInstalled(IEnumerable<ModInfo> installed) {
            var byName = new Dictionary<string, ModInfo>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in Shipped) byName[m.Name] = m;
            foreach (var m in installed ?? new ModInfo[0]) if (!string.IsNullOrEmpty(m.Name)) byName[m.Name] = m;
            all = byName.Values.OrderBy(m => m.Order).ThenBy(m => m.Name, StringComparer.OrdinalIgnoreCase).ToArray();
            areas = AreaMap(all);
        }

        // module name and file name, with and without "Nioh3" (CamKi: camki, nioh3camkiprobe, camkiprobe) -> report area
        static Dictionary<string, string> AreaMap(ModInfo[] mods) {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in mods) {
                if (string.IsNullOrEmpty(m.ReportArea)) continue;
                foreach (string n in new[] { m.Name, m.Stem, m.Stem.StartsWith("Nioh3", StringComparison.OrdinalIgnoreCase) ? m.Stem.Substring(5) : m.Stem })
                    if (n != "" && !map.ContainsKey(n)) map[n] = m.ReportArea;
            }
            // an earlier mod of ours: the area of the one that took its place
            foreach (string[] r in Replaced) foreach (string n in new[] { r[0], "Nioh3" + r[0] })
                if (!map.ContainsKey(n)) map[n] = map.ContainsKey(r[1]) ? map[r[1]] : "core";
            return map;
        }

        public static ModInfo Find(string name) {
            return string.IsNullOrEmpty(name) ? null : All.FirstOrDefault(m => m.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
        }
        public static ModInfo ShippedFind(string name) {
            return string.IsNullOrEmpty(name) ? null : Shipped.FirstOrDefault(m => m.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
        }

        // A module of ours by its file name without extension ("Nioh3CamKiProbe" -> CamKi), or null.
        public static ModInfo ShippedByStem(string stem) {
            return Shipped.FirstOrDefault(m => m.Stem.Equals(stem ?? "", StringComparison.OrdinalIgnoreCase));
        }
        // Its folder ("Nioh3Training" -> "Mods/Training"), or null.
        public static string DirOfStem(string stem) {
            var m = ShippedByStem(stem);
            return m != null ? m.Dir : null;
        }
        public static readonly string MenuStem = ForgeNames.Menu.Stem, MenuDir = ForgeNames.Menu.Dir;  // the in-game menu, as mod/shared/menu_ini.h has it
        public static string SuiteName { get { return ForgeNames.Say("suite"); } }  // what the updates page calls all of it
        public static bool IsOurStem(string stem) { return DirOfStem(stem) != null; }

        public static IEnumerable<string> InProfileGroup(string group) {
            return All.Where(m => !m.Hidden && m.ProfileGroup == group).Select(m => m.Name);
        }

        // Report area of a module by its name or file name (AreaMap), or null.
        public static string AreaOf(string mod) {
            string a;
            return !string.IsNullOrEmpty(mod) && areas.TryGetValue(mod, out a) ? a : null;
        }

        // "Mods.StyleMeter": the on / off switches that matter for a report area.
        public static IEnumerable<string> SwitchesOf(string area) {
            return All.Where(m => !m.Hidden && m.ReportArea == area && area != "core").Select(m => "Mods." + m.Name);
        }
    }

    // Every name of a mod, a group, an old file or somebody else's tool that Mod Forge needs: "names" in launcher/shrine/rules.json, of which the
    // program carries a copy. The code asks for them by what they are for; launcher/shrine/tests/test_setting_names.py refuses a name in the code.
    // Linux twin: NAMES in linux/mod_catalog.py. The copy inside the program counts, not a rules.json beside it: that one can be older.
    internal static class ForgeNames {
        static readonly SettingsCatalog.Block all = SettingsCatalog.ReadFile("Shrine.rules.json").Part("names");

        // A module Mod Forge does something with: its [Mods] key, its file name without extension, how a sentence calls it, its folder.
        internal sealed class Role {
            public string Name, Stem, Shown, Dir;
            public bool Is(string name) { return Name.Equals(name, StringComparison.OrdinalIgnoreCase); }
        }

        static T Said<T>(string what, bool there, T value) {
            if (!there) throw new System.IO.InvalidDataException("rules.json has no " + what + " under \"names\".");
            return value;
        }
        internal static SettingsCatalog.Block Part(string what) { return Said(what, all.Has(what), all.Part(what)); }
        internal static string Text(string what) { return Said(what, all.Has(what), all.Text(what)); }
        internal static string[] Texts(string what) { return Said(what, all.Has(what), all.Texts(what).ToArray()); }
        internal static SettingsCatalog.Block[] Rows(string what) { return Said(what, all.Has(what), all.Rows(what).ToArray()); }
        // A sentence with a name in it.
        internal static string Say(string what) { return Said("texts/" + what, Part("texts").Has(what), Part("texts").Text(what)); }
        // "old": "new", in the order of the file
        internal static KeyValuePair<string, string>[] Pairs(string what) {
            var part = Part(what);
            return part.Names.Select(n => new KeyValuePair<string, string>(n, part.Text(n))).ToArray();
        }
        internal static Dictionary<string, string> Map(string what) { return Pairs(what).ToDictionary(p => p.Key, p => p.Value, StringComparer.OrdinalIgnoreCase); }
        internal static HashSet<string> Set(string what) { return new HashSet<string>(Texts(what), StringComparer.OrdinalIgnoreCase); }

        static Role RoleOf(string what) {
            var r = Part(what);
            return new Role { Name = r.Text("name"), Stem = r.Text("stem"), Shown = r.Text("shown"), Dir = r.Text("dir") };
        }
        internal static readonly Role Main = RoleOf("main"), Menu = RoleOf("menu"), Reports = RoleOf("reports"), Trials = RoleOf("trials"), Outfits = RoleOf("outfits"),
            Shaders = RoleOf("shaders"), Combos = RoleOf("combos"), Sections = RoleOf("sections"), SkillMod = RoleOf("skillMod");
    }

    // The headings our mods stand under, their order and their older names, as the installed manifests say it: Groups=, OldGroups= and Codes= in [Mod]
    // (mod/shared/n3manifest.h). The rules are those of the menu in the game (mod/tools/menu/menu/page_data_calc.h), so that both show the same.
    // While no installed mod has the whole list (the menu is missing, or from an older release), the copy in rules.json says it.
    public sealed class ModGroups {
        public sealed class Says {  // what one manifest says about it
            public readonly List<string> Groups = new List<string>(), OldGroups = new List<string>(), Codes = new List<string>();
        }
        readonly List<string> list = new List<string>();
        readonly List<KeyValuePair<string, string>> old = new List<KeyValuePair<string, string>>();
        readonly Dictionary<string, string[]> codes = new Dictionary<string, string[]>(StringComparer.Ordinal);
        readonly List<string> codeIds = new List<string>();
        const string Others = "*";  // every heading that is in nobody's list

        static bool Same(string a, string b) { return string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }
        static IEnumerable<string> Split(string text, char by) { return (text ?? "").Split(by).Select(s => s.Trim()).Where(s => s.Length > 0); }
        static List<string> Headings(IEnumerable<string> values) { return values.SelectMany(v => Split(v, ',')).Select(v => v.Split('|')[0].Trim()).ToList(); }
        int At(string name) { return list.FindIndex(n => Same(n, name)); }

        ModGroups(IEnumerable<Says> installed) {
            var all = (installed ?? new Says[0]).ToList();
            var said = all.Select(m => Headings(m.Groups)).ToList();
            var whole = said.FirstOrDefault(g => g.Contains(Others));
            list.AddRange(whole ?? Headings(new[] { ShippedMods.DefaultGroups }));
            foreach (var more in said.Where(g => !g.Contains(Others))) Merge(more);
            foreach (string pair in all.SelectMany(m => m.OldGroups).Concat(whole == null ? new[] { ShippedMods.DefaultOldGroups } : new string[0]).SelectMany(v => Split(v, ','))) {
                int to = pair.IndexOf('>');
                if (to > 0 && to < pair.Length - 1) old.Add(new KeyValuePair<string, string>(pair.Substring(0, to).Trim(), pair.Substring(to + 1).Trim()));
            }
            foreach (string code in all.SelectMany(m => m.Codes).Concat(new[] { ShippedMods.DefaultCodes }).SelectMany(v => Split(v, ';'))) {
                var f = code.Split('|').Select(p => p.Trim()).ToArray();
                if (f.Length != 3 || f[0].Length != 2 || f[1].Length == 0 || f[1].Length >= 40 || f[2].Length == 0 || f[2].Length >= 96 || codes.ContainsKey(f[0])) continue;
                codes[f[0]] = f;
                codeIds.Add(f[0]);
            }
        }

        // Another mod's list: a heading that is not there yet comes after the one before it, else before the one after it, else among the others.
        void Merge(List<string> more) {
            for (int i = 0; i < more.Count; i++) {
                if (At(more[i]) >= 0) continue;
                int to = i > 0 ? At(more[i - 1]) + 1 : 0;
                for (int k = i + 1; to == 0 && k < more.Count; k++) if (At(more[k]) >= 0) { to = At(more[k]); break; }
                if (to == 0) { to = At(Others); if (to < 0) to = list.Count; }
                list.Insert(to, more[i]);
            }
        }

        // The name a heading has now.
        public string Now(string name) {
            foreach (var o in old) if (Same(o.Key, name)) return o.Value;
            return name;
        }
        // Its place; a heading that is in nobody's list has the place of the others.
        public int Rank(string name) {
            int at = At(Now(name)), others = At(Others);
            return at >= 0 ? at : others >= 0 ? others : list.Count;
        }
        // What the lists call a heading, whatever its name is now: "subpack:..." by the first name it had.
        public string IdOf(string name) {
            if (string.IsNullOrWhiteSpace(name)) return "";
            string now = Now(name.Trim());
            var ids = ForgeNames.Part("groups").Part("ids");
            string mine = ids.Names.FirstOrDefault(n => Same(n, now)) ?? ids.Names.FirstOrDefault(n => Same(Now(n), now));
            return mine != null ? ids.Text(mine) : Slug("subpack", now);
        }
        // The kinds of share codes, each { two letters, name, where it is pasted }.
        public IEnumerable<string[]> Codes { get { return codeIds.Select(id => codes[id]); } }

        internal static string Slug(string kind, string name) {
            string s = System.Text.RegularExpressions.Regex.Replace(name.Trim().ToLowerInvariant(), @"[^a-z0-9]+", "-").Trim('-');
            return s.Length == 0 ? kind : kind + ":" + s;
        }

        static volatile ModGroups current = new ModGroups(null);
        public static ModGroups Current { get { return current; } }
        public static void SetInstalled(IEnumerable<Says> installed) { current = new ModGroups(installed); }
    }
}
