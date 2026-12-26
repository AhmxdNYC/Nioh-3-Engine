using System;
using System.Collections.Generic;
using System.Linq;

// What Mod Forge knows about our modules. The mods' own manifest.ini files are the source: Library reads the installed ones and
// hands them to SetInstalled, and Shipped is the same data put in at build time, for a mod that is not installed or
// whose manifest cannot be read (an old install, a report from another PC). Adding a mod needs no edit here.
// Linux twin: linux/mod_catalog.py. Self-contained: tests/reportindex_cli.cs builds it with ShippedMods and ReportIndex.cs alone.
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
        public const string MenuStem = "Nioh3Menu", MenuDir = "Mods/Tools/Menu";  // the in-game menu, as mod/shared/menu_ini.h has it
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
}
