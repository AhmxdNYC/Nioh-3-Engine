using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Mod Forge knows no mod and no group by name: the manifests say the headings, their order, their older names and the share codes
    // (ModCatalog.cs ModGroups; the menu in the game reads the same keys: mod/tools/menu/tests/page_data_test.cpp).
    static partial class Verify {
        const string SidePack = "Pack=Engine Fix Side Mods\r\n";

        static void GroupTests(string temp) {
            string list = ShippedMods.DefaultGroups, old = ShippedMods.DefaultOldGroups, shipped = "[Mod]\r\nName=Menu\r\nDll=Nioh3Menu.dll\r\nGroups=" + list + "\r\nOldGroups=" + old + "\r\n";
            Check(OurLines("Groups").Contains(list) && OurLines("OldGroups").Contains(old), "what Mod Forge builds from manifests matches what our manifests say");
            var g = new FakeGame(temp, "groups");
            g.Put("Nioh3Engine.asi", "ENGINE");
            Action<string, string> mod = (name, more) => { g.Put("Mods/" + name + "/" + name + ".dll", "DLL"); g.Put("Mods/" + name + "/manifest.ini", "[Mod]\r\nName=" + name + "\r\nDll=" + name + ".dll\r\n" + more); };
            Action<string> menu = text => { g.Put(ModCatalog.MenuDir + "/Nioh3Menu.dll", "DLL"); g.Put(ModCatalog.MenuDir + "/manifest.ini", text); };
            Func<string, Mod> of = name => new Library(g.Dir).Read().Single(m => m.Name == name);
            Func<string> order = () => {  // the headings of the pack, from the top, as the Mods page shows them
                var session = new ForgeSession(Path.Combine(temp, "groups-state", "folder.txt"));
                session.Prefs.LaunchWithGame = false;
                var page = new ModsPage(session, new FakeHost()) { Worker = work => work() };
                var over = LiveBridge.GameRunningOverride;
                LiveBridge.GameRunningOverride = () => false;
                try {
                    session.Open(g.Dir, true);
                    var pack = GroupOf(page, "Engine Fix Side Mods");
                    if (!pack.Open) page.FlipGroup(pack);
                    return string.Join(" > ", GroupOf(page, "Engine Fix Side Mods").Parts.Select(p => p.Name).ToArray());
                } finally { LiveBridge.GameRunningOverride = over; }
            };

            mod("AMode", SidePack + "Category=Modes\r\n");
            mod("BHit", SidePack + "Category=Combat & Gameplay\r\n");
            mod("CBar", SidePack + "Category=HUD & Meters\r\n");
            mod("DNice", SidePack + "Category=QoL & Visuals\r\n");
            Check(() => order() == "QoL & Visuals > Overlays > Combat & Gameplay > Modes", "without the menu's manifest the headings stand in the order Mod Forge brings along: " + order());
            menu(shipped);
            Check(() => order() == "QoL & Visuals > Overlays > Combat & Gameplay > Modes", "with it they stand in the same order");

            // a made-up mod under a made-up heading
            mod("Zed", SidePack + "Category=Card Games\r\nGroups=Overlays,Card Games,Combat & Gameplay\r\nCodes=ZZ|Zed deck|Zed > My decks; bad ;QQQ|x|y\r\n");
            Check(() => order() == "QoL & Visuals > Overlays > Card Games > Combat & Gameplay > Modes", "a mod of a new heading that says where it belongs is shown there: " + order());
            Check(() => of("Mods/Zed").SubPackId == "subpack:card-games" && of("Mods/Zed").SubPackName == "Card Games", "and the heading has an id of its own");
            mod("Zed", SidePack + "Category=Card Games\r\n");
            Check(() => order() == "QoL & Visuals > Overlays > Combat & Gameplay > Modes > Card Games", "without a place it stands among the others");
            mod("Zed", SidePack + "[Row]\r\nType=page\r\nLabel=Decks\r\nCategory=Modes\r\n[Row]\r\nCategory=Overlays\r\nType=page\r\nLabel=Bar\r\n");
            Check(() => of("Mods/Zed").SubPackId == "subpack:modes", "a mod that says no Category has that of its first page");
            Check(() => !new SettingsStore(g.Dir).Categories.Any(c => c.Id == "Manifest:Zed"), "and its pages are no settings");
            mod("Zed", SidePack + "Category=Modes\r\n[Row]\r\nType=page\r\nLabel=Bar\r\nCategory=Overlays\r\n");
            Check(() => of("Mods/Zed").SubPackId == "subpack:modes", "its own Category comes first");
            mod("Zed", SidePack + "Category=Engine Fix Side Mods\r\n");
            Check(() => of("Mods/Zed").SubPackName == null && of("Mods/Zed").SubPackId == null, "a heading that is called like the pack itself is none");

            // a mod moves, a heading gets another name: only what the manifests say changes
            Directory.Delete(g.At("Mods/Zed"), true);
            mod("BHit", SidePack + "Category=Modes\r\n");
            Check(() => of("Mods/BHit").SubPackId == "subpack:modes" && order() == "QoL & Visuals > Overlays > Modes", "a mod with another Category moves there: " + order());
            menu(shipped.Replace("Groups=" + list, "Groups=" + list.Replace("Overlays", "Screen")).Replace("OldGroups=" + old, "OldGroups=" + old.Replace(">Overlays", ">Screen") + ",Overlays>Screen"));
            Check(() => of("Mods/CBar").SubPackName == "Screen" && order() == "QoL & Visuals > Screen > Modes", "a heading with a new name is shown by it, also where a manifest says the old one: " + order());
            Check(() => of("Mods/CBar").SubPackId == "subpack:hud", "and is the same heading as before");
            menu(shipped.Replace("Groups=" + list, "Groups=" + list.Replace("QoL & Visuals,Overlays", "Overlays,QoL & Visuals")));
            Check(() => order() == "Overlays > QoL & Visuals > Modes", "another order is taken from the manifest too");

            // the same as the menu makes of several lists (page_data_test.cpp)
            var three = ModGroups.Slug("x", "A & B");
            Check(three == "x:a-b" && ModGroups.Slug("x", "&") == "x", "ids of headings are plain letters");

            CodeKindTests(g, mod, menu, shipped);
            OldSampleTests(temp);
            menu(shipped);
            new Library(g.Dir).Read();
        }

        // What all manifests in the repo say for a key of [Mod].
        static string[] OurLines(string key) {
            string top = Path.GetDirectoryName(Path.GetDirectoryName(FindRepoFile("mod/settings/catalog.json")));
            return Directory.GetDirectories(top).Concat(Directory.GetDirectories(Path.Combine(top, "tools"))).Select(d => Path.Combine(d, "manifest.ini")).Where(File.Exists).SelectMany(File.ReadAllLines)
                .Where(l => l.StartsWith(key + "=", StringComparison.Ordinal)).Select(l => l.Substring(key.Length + 1).Trim()).ToArray();
        }

        // Codes=: a code in the wrong place is named by what the mod that has it says.
        static void CodeKindTests(FakeGame g, Action<string, string> mod, Action<string> menu, string shipped) {
            var said = OurLines("Codes").SelectMany(l => l.Split(';')).OrderBy(c => c, StringComparer.Ordinal).ToArray();
            Check(said.Length > 6 && said.SequenceEqual(ShippedMods.DefaultCodes.Split(';').OrderBy(c => c, StringComparer.Ordinal)), "the kinds of codes Mod Forge builds from manifests match our manifests");
            Func<string, string> told = text => { string why; OutfitCode.Read(text, out why); return why; };
            menu(shipped);
            mod("Zed", "Codes=ZZ|Zed deck|Zed > My decks; bad ;QQQ|x|y;BR|Rush|Rush > Codes\r\n");
            new Library(g.Dir).Read();
            Check(() => told("N3ZZ1-abc") == "This is a Zed deck code. Paste it in the game: Zed > My decks.", "a code of a new mod is named: " + told("N3ZZ1-abc"));
            Check(() => told("N3BR1-abc") == "This is a Rush code. Paste it in the game: Rush > Codes.", "what an installed mod says comes before what Mod Forge brings along");
            Check(() => told("N3CT1-abc") == "This is a Combo Trials code. Paste it in the game: Combo Trials > Play a trial.", "the kinds of mods that are not installed are known too");
            Check(() => told("N3QQQ1-abc").StartsWith("There is no code for Outfits"), "a line that is no kind is left out");
            File.Delete(g.At("Mods/Zed/manifest.ini"));
            new Library(g.Dir).Read();
            Check(() => told("N3ZZ1-abc").StartsWith("There is no code for Outfits"), "and is gone with its mod");
        }

        // Written by Mod Forge 2.0.28 as it was before the names moved into the data (8f57ffa4a). They have to be read the same for good.
        const string OldPacksFile = "{\n  \"My Pack\": [\"Mods/Weather\", \"Mods/DpsMeter\", \"cancel.asi\", \"Feature/EngineFix/ControllerDisplay\"]\n}\n";
        const string OldLayoutFile = @"[{""Name"":""Mod Packs"",""Mods"":[]},{""Name"":""Skins"",""Mods"":[]},{""Name"":""Graphics & Overlays"",""Mods"":[]},{""Name"":""Favourites"",""Mods"":[""Mods/Weather"",""Other.asi""]},{""Name"":""Uncategorized"",""Mods"":[]}]";
        const string OldProfileFile = "{\"schema\":1,\"name\":\"Old one\",\"description\":\"\",\"modules\":{\"cancel.asi\":false,\"Feature/EngineFix/ControllerDisplay\":true,\"DpsMeter\":false,\"Weather\":false,\"StyleMeter\":true},"
            + "\"settings\":[{\"mod\":\"SkillMod\",\"section\":\"general\",\"key\":\"menu_key\",\"value\":\"ctrl+F6\",\"id\":\"SkillMod:general.menu_key\"},{\"mod\":\"Nioh3EngineFix\",\"section\":\"Menu\",\"key\":\"Glow\",\"value\":\"0\"}]}";
        static void OldSampleTests(string temp) {
            var g = new FakeGame(temp, "old-samples");
            g.Put("Nioh3Engine.asi", "ENGINE");
            foreach (string m in new[] { "Weather", "DpsMeter", "StyleMeter", "EngineFix" }) g.Module(m);
            g.Menu("[Menu]\r\nGlow=1\r\n");
            g.Put("cancel.asi", "C");
            g.Put("Other.asi", "O");
            g.Put("Nioh3SkillMod.asi", "S");
            g.Put("Nioh3SkillMod/SkillMod.yaml", "general:\n  menu_key: F5\n");
            g.Put(".shrine-packs.json", OldPacksFile);
            g.Put("shrine-layout.json", OldLayoutFile);
            var library = new Library(g.Dir);
            var mods = library.Read();
            Check(() => string.Join(",", mods.Where(m => m.PackId == "pack:my-pack").Select(m => m.Name).OrderBy(n => n, StringComparer.Ordinal).ToArray()) == "Feature/Menu/ControllerDisplay,Mods/DpsMeter,Mods/Weather,cancel.asi",
                "an old pack file: the same mods, and the switch that has moved to another mod since");
            Check(() => string.Join(",", Arrangement.Read(g.Dir, mods).Single(c => c.Name == "Favourites").Mods.ToArray()) == "Mods/Weather,Other.asi,cancel.asi,Feature/Menu/ControllerDisplay,Mods/DpsMeter",
                "an old layout file: the same mods in the player's category, with the rest of the pack that Weather is in");
            string file = Path.Combine(temp, "old-profile.json");
            File.WriteAllText(file, OldProfileFile);
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                ProfileStore.Apply(ProfileStore.ImportFromFile(g.Dir, file), library, new SettingsStore(g.Dir));
            } finally { LiveBridge.GameRunningOverride = over; }
            mods = library.Read();
            Func<string, bool> on = name => mods.Single(m => m.Name == name).Enabled;
            Check(() => !on("cancel.asi") && !on("Mods/DpsMeter") && !on("Mods/Weather") && on("Mods/StyleMeter") && on("Feature/Menu/ControllerDisplay"), "an old profile: the same mods and switches: "
                + string.Join(", ", mods.Where(m => m.Enabled).Select(m => m.Name).ToArray()));
            Check(() => g.Get("Nioh3SkillMod/SkillMod.yaml").Contains("ctrl+F6"), "and the same settings, also in the Skill Mod's file");
        }
    }
}
