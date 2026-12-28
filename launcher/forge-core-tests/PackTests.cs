using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Which group a mod is shown in: the player's own pack, else forge-core/default_packs.ini, else the Pack= of an older mod by someone else.
    static partial class Verify {
        static void PackTests(string temp) {
            string top = Path.GetDirectoryName(Path.GetDirectoryName(Path.GetDirectoryName(FindRepoFile("launcher/forge-core/default_packs.ini"))));
            var manifests = Directory.GetDirectories(Path.Combine(top, "mod")).Concat(Directory.GetDirectories(Path.Combine(top, "mod", "tools"))).Select(d => Path.Combine(d, "manifest.ini")).Where(File.Exists)
                .Select(File.ReadAllText).ToList();
            var real = new FakeGame(temp, "packs-real");
            var bare = new FakeGame(temp, "packs-bare");  // no manifests: an install that lost them
            foreach (var g in new[] { real, bare }) g.Put("Nioh3Engine.asi", "ENGINE");  // and no settings files, as before the first start
            foreach (var m in ModCatalog.Shipped.Where(m => !m.Hidden || m.Name == "Menu")) {  // the menu is a tool, its switches are cards
                string manifest = manifests.Single(t => t.Split('\n').Any(l => l.Trim() == "Name=" + m.Name));
                foreach (var g in new[] { real, bare }) g.Put(m.Dir + "/" + m.Dll, "DLL");
                real.Put(m.Dir + "/manifest.ini", manifest);
            }
            var mods = new Library(real.Dir).Read();
            Func<string, Mod> of = name => mods.Single(m => m.Name == name);
            Check(mods.Where(m => m.PackId == "pack:engine-fix").Select(m => m.ModuleKey).OrderBy(k => k).SequenceEqual(new[] { "Diagnostics", "EngineFix", "FpsShaders", "FramePacing", "Streaming" })
                && mods.Where(m => m.PackId == "pack:engine-fix").All(m => m.PackName == "Nioh 3 Engine Fix" && m.SubPackName == null), "Engine Fix and its four parts are one pack, without a heading inside");
            Check(of("Mods/StyleMeter").PackName == "Engine Fix Side Mods" && of("Mods/StyleMeter").SubPackId == "subpack:combat" && of("Mods/Training").SubPackId == "subpack:modes" && of("Mods/DpsMeter").SubPackName == "Overlays",
                "a side mod is in the side pack, under the category of its manifest");
            Check(mods.Where(m => m.IsFeature).All(m => m.PackId == "pack:side-mods" && !string.IsNullOrEmpty(m.SubPackName)) && of("Feature/Menu/ControllerDisplay").SubPackId == "subpack:hud",
                "the switches of the menu and of Engine Fix are shown with the side mods");
            Func<IEnumerable<Mod>, string> where = list => string.Join("\n", list.Where(m => !m.IsFeature).Select(m => m.Name + "|" + m.PackId + "|" + m.SubPackId).ToArray());
            Check(where(new Library(bare.Dir).Read()) == where(mods), "without its manifest a mod stays in its group");

            real.Put("Mods/New/New.dll", "DLL");
            real.Put("Mods/New/manifest.ini", "[Mod]\r\nName=New\r\nDisplayName=New Mod\r\nDll=New.dll\r\nIni=New.ini\r\nCategory=HUD & Meters\r\n[Feature]\r\nId=Glow\r\nSection=A\r\nKey=B\r\n");
            foreach (string name in new[] { "Old", "Older" }) {
                real.Put("Mods/" + name + "/" + name + ".dll", "DLL");
                real.Put("Mods/" + name + "/manifest.ini", "[Mod]\r\nName=" + name + "\r\nDll=" + name + ".dll\r\nPack=Their Pack\r\nSubPack=Their Part\r\n");
            }
            real.Put("Mods/Weather/manifest.ini", "[Mod]\r\nName=Weather\r\nDll=Nioh3Weather.dll\r\nPack=Their Pack\r\n");
            mods = new Library(real.Dir).Read();
            Check(of("Mods/New").PackId == null && of("Mods/New").PackName == null && of("Mods/New").SubPackId == "subpack:hud" && of("Mods/New").Enabled && of("Feature/New/Glow").PackId == null,
                "a mod in no list is read like any other, in no pack");
            Check(of("Mods/New").SubPackId == of("Mods/DpsMeter").SubPackId, "a manifest with the old name of a group is in the same group");
            Check(of("Mods/Old").PackName == "Their Pack" && of("Mods/Old").SubPackName == "Their Part", "an older mod's Pack= and SubPack= still group it");
            Check(of("Mods/Weather").PackId == "pack:side-mods", "a manifest cannot take a mod of ours out of its pack");

            string backups = SaveSnapshotStore.GameFolder;
            var over = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var session = new ForgeSession(Path.Combine(temp, "packs-state", "folder.txt"));
                session.Prefs.LaunchWithGame = false;
                var page = new ModsPage(session, new FakeHost()) { Worker = work => work() };
                session.Open(real.Dir, true);
                // default_packs.ini may leave out a mod of ours too
                var inNone = ModCatalog.Shipped.Where(m => !m.Hidden && ModCatalog.DefaultPackOf(m.Name) == null).Select(m => m.Dir).Concat(new[] { "Feature/New/Glow", "Mods/New" }).OrderBy(n => n);
                Check(GroupOf(page, "Nioh 3 Engine Fix").All.Count == 5 && GroupOf(page, "Engine Fix Side Mods") != null && GroupOf(page, "Their Pack").All.Count == 2
                    && GroupOf(page, "Other mods").All.Select(m => m.Name).OrderBy(n => n).SequenceEqual(inNone), "a mod in no pack is shown under Other mods: "
                    + string.Join(", ", page.Groups.Select(x => x.Name + " " + x.All.Count).ToArray()));

                session.Library.SaveCustomPackExact(null, "My Pack", new[] { "Mods/New", "Mods/Weather", "Mods/Old" });
                mods = session.Library.Read();
                Check(new[] { "Mods/New", "Mods/Weather", "Mods/Old" }.All(n => of(n).PackName == "My Pack"), "the player's own pack comes first");
                session.Library.UngroupCustomPack("My Pack");
                mods = session.Library.Read();
                Check(of("Mods/New").PackId == null && of("Mods/Weather").PackId == "pack:side-mods" && of("Mods/Old").PackName == "Their Pack", "without it every mod is back in its first group");
            } finally { SaveSnapshotStore.GameFolder = backups; LiveBridge.GameRunningOverride = over; }
        }
    }
}
