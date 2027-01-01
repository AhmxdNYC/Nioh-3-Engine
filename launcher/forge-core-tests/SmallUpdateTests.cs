using System;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // An update of single mods. Mod Forge knows its own version only as a number in the program, so a release whose Mod Forge is still the
        // one of an earlier version must not have it on its page (release/publish_github.py --without-forge).
        static void SmallUpdateTests(string temp) {
            string now = UpdateChecker.ForgeAppVersion;
            var n = now.Split('.').Select(int.Parse).ToArray();
            string next = n[0] + "." + n[1] + "." + (n[2] + 1);
            string[] programs = { "Nioh3ModForge.exe", "Nioh3ModForge-Linux" };
            Func<string, bool, string[], string> release = (tag, pre, files) => "{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":" + (pre ? "true" : "false")
                + ",\"html_url\":\"https://github.com/AhmxdNYC/x/releases/tag/" + tag + "\",\"body\":\"- One fix\",\"assets\":["
                + string.Join(",", files.Select(f => "{\"name\":\"" + f + "\",\"size\":77,\"digest\":\"sha256:ab\",\"browser_download_url\":\"https://github.com/AhmxdNYC/x/releases/download/" + tag + "/" + f + "\"}")) + "]}";
            Func<string, string[]> setups = v => new[] { "Nioh3-Setup.exe", "Nioh3-Setup-Linux.pyz", "Nioh3-" + v + "-manual-setup.zip", "Nioh3-" + v + "-linux.zip", "SHA256SUMS.txt" };
            string before = release("v" + now, false, setups(now).Concat(programs).ToArray()), files3 = release("files-v" + next, true, new[] { programs[0], "Nioh3Training.dll" });
            string without = release("v" + next, false, setups(next)), with = release("v" + next, false, setups(next).Concat(programs).ToArray());

            var list = UpdateChecker.FetchReleasesListOverride;
            var latest = UpdateChecker.FetchJsonOverride;
            try {
                using (var f = new ShellFixture(temp, "small-update", null)) {
                    f.Shell.Session.Open(f.Game.Dir, false);
                    f.Game.Put("Performance/EngineFix/manifest.ini", "[Mod]\r\nName=EngineFix\r\nVersion=" + now + "\r\n");
                    var updates = f.Shell.Updates;
                    Action<string, string> online = (all, newest) => { UpdateChecker.FetchReleasesListOverride = () => all; UpdateChecker.FetchJsonOverride = () => newest; };

                    foreach (var way in new[] { Tuple.Create("the release before is in the list", "[" + release("mods-latest", true, new string[0]) + "," + without + "," + files3 + "," + before + "]"),
                                                Tuple.Create("no release in the list has the program any more", "[" + without + "," + files3 + "]"),
                                                Tuple.Create("the list cannot be read", "") }) {
                        online(way.Item2, without);
                        var found = UpdateChecker.CheckBoth(f.Game.Dir);
                        updates.Apply(found, true, "both");
                        Check(found.ModUpdate.UpdateAvailable && found.ModUpdate.LatestVersion == next && found.ModUpdate.ModZipAssetUrl.EndsWith("-manual-setup.zip"), "update of single mods, " + way.Item1 + ": the mods are offered");
                        Check((found.ForgeUpdate == null || !found.ForgeUpdate.UpdateAvailable) && updates.Banner.Title.StartsWith("Mod Suite update available: v" + next) && updates.Banner.SecondTitle == null
                            && updates.MenuText == "Update v" + next && updates.AppLine.Text.StartsWith("Installed: v" + now), "and no Mod Forge: " + updates.AppLine.Text);
                        updates.Apply(new DualUpdateStatus { ForgeUpdate = UpdateChecker.CheckForgeUpdates() }, true, "forge");
                        Check(updates.AppLine.Text.EndsWith("Up to date") && !f.Host.Said.Contains("Could not"), "asked for Mod Forge alone: " + f.Host.Said);

                        f.Game.Put("Performance/EngineFix/manifest.ini", "[Mod]\r\nName=EngineFix\r\nVersion=" + next + "\r\n");  // the updater ran
                        updates.Apply(UpdateChecker.CheckBoth(f.Game.Dir), true, "both");
                        Check(updates.Banner == null && updates.MenuText == "Check updates" && f.Host.Said.StartsWith("Everything is up to date"), "afterwards nothing is offered: " + f.Host.Said);
                        f.Game.Put("Performance/EngineFix/manifest.ini", "[Mod]\r\nName=EngineFix\r\nVersion=" + now + "\r\n");
                    }

                    online("[" + with + "," + files3 + "," + before + "]", with);
                    for (int start = 1; start <= 2; start++) {  // the same program again: its number is still the old one, so the offer never ends
                        var found = UpdateChecker.CheckBoth(f.Game.Dir);
                        Check(found.ForgeUpdate.UpdateAvailable && found.ForgeUpdate.InstalledVersion == now && found.ForgeUpdate.LatestVersion == next, "the other way round, start " + start + ": an unchanged program on the page is offered");
                    }
                }
            } finally { UpdateChecker.FetchReleasesListOverride = list; UpdateChecker.FetchJsonOverride = latest; }
        }
    }
}
