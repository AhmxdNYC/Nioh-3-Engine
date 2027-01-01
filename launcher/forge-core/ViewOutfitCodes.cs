using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // The outfits as a code to share: copy it, look at a pasted one, use it, and the way back. In the three-dot menu of "Modded Outfits".
    public sealed partial class ModsPage {
        const string CloseFirst = "Close Nioh 3 before changing outfits.";

        void AddOutfitCodes(List<ForgeMenuItem> menu) {
            menu.Add(ForgeMenuItem.Line());
            menu.Add(Entry("Copy outfits code", CopyOutfits, mods.Any(m => m.IsSkin && m.Enabled)));
            menu.Add(Entry("Paste outfits code...", PasteOutfits));
            if (OutfitsBefore.Exists(Session.Root)) menu.Add(Entry("Undo pasted outfits...", UndoOutfits));
        }

        SettingItem AnyArmor() {
            string[] at = SettingsCatalog.Uses("outfitsOnAnyArmor")[0];
            return Session.Settings == null ? null : Session.Settings.Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.Id == "Outfits:" + at[0] + "." + at[1]);
        }
        int AnyArmorNow() { var item = AnyArmor(); return item == null ? 0 : item.Value == "1" ? 2 : 1; }
        // 0 or no such switch here: nothing to do
        void SetAnyArmor(int want) {
            var item = AnyArmor();
            if (want != 0 && item != null && want != AnyArmorNow()) Session.Settings.SetValue(item, want == 2 ? "1" : "0");
        }

        internal void CopyOutfits() {
            Do(null, delegate {
                var now = OutfitCode.Now(Session.Root, AnyArmorNow());
                string why, code = now.Write(out why), message = code == null ? null : now.Message(code);
                return delegate {
                    if (code == null) { Host.Say(why, null); return; }
                    Host.Copy(message, delegate(string wrong) {
                        if (wrong != null) { Host.Say(wrong, null); return; }
                        Record("OUTFITS_CODE", "copied, " + code.Length + " characters");
                        Host.Say((ShareCode.Long(message) > ShareCode.MessageMax ? "Copied, but it is too long for one Discord message." : "Copied. Paste it to a friend.")
                            + " It names your outfits and has " + OutfitCode.NoFiles + " in it: your friend needs the same outfits installed.", null);
                    });
                };
            });
        }

        internal void PasteOutfits() {
            if (!Ready) return;
            if (LiveBridge.IsGameRunning()) { Host.Say(CloseFirst, null); return; }
            Host.AskText(new ForgeTextQuestion {
                Title = "Paste outfits code", Label = "The message you got", Hint = "Paste all of it here", Lines = true, Yes = "Look at it", MaxLength = ShareCode.PasteMax,
                Why = "You see what it changes before anything happens. It has " + OutfitCode.NoFiles + " in it, only names and settings.",
                Check = text => { string why; OutfitCode.Read(text, out why); return why; }
            }, delegate(string text) {
                if (string.IsNullOrEmpty(text)) return;
                string why;
                var code = OutfitCode.Read(text, out why);
                if (code == null) { Host.Say(why, null); return; }
                Try(delegate { ShowOutfits(code); });
            });
        }

        void ShowOutfits(OutfitCode code) {
            var match = new OutfitMatch(Session.Root, code);
            int here = match.Here.Count(), missing = match.Missing.Count();
            if (here == 0) {
                Host.Ask(new ForgeQuestion { Title = "None of these outfits is installed", Text = "Missing:\n" + MissingText(match) + "\n\n" + GetThem, Yes = "OK", No = "Close" }, answer => { });
                return;
            }
            bool others = Session.Library.Read().Any(m => m.IsSkin && m.Enabled && match.Here.All(l => RdbSkins.SkinPrefix + l.Mine.Slug != m.Name));
            Host.Ask(new ForgeQuestion {
                Title = "Use these outfits?", Text = Preview(match, code), Yes = missing == 0 ? "Use them" : "Use the " + here + " I have",
                OptionText = others ? "Turn my other outfits off" : null, OptionOn = others
            }, delegate(ForgeAnswer answer) { if (answer != null && answer.Yes) UseOutfits(match, code, answer.Option && others); });
        }

        const string GetThem = "The code has " + OutfitCode.NoFiles + " in it. Install the missing ones yourself, then paste it again.";
        static string Few(List<string> names) { return string.Join(", ", names.Take(ShareCode.NamesShown).ToArray()) + (names.Count > ShareCode.NamesShown ? " and " + (names.Count - ShareCode.NamesShown) + " more" : ""); }

        string MissingText(OutfitMatch match) { return string.Join("\n", match.Missing.Select(l => "- " + l.Shared.Name + OutfitCode.SlotText(l.Shared)).ToArray()); }

        // What one outfit becomes: its options, its body parts, and what is different from the code's.
        string LineOf(OutfitMatch.Line l) {
            var mod = mods.FirstOrDefault(m => m.Name == RdbSkins.SkinPrefix + l.Mine.Slug);
            var notes = new List<string>();
            for (int i = 0; i < l.Choices.Count; i++) if (l.Choices[i] != null) notes.Add(l.Mine.Features[i].Name + ": " + (l.Choices[i].Length == 0 ? "none" : l.Choices[i]));
            string hide = Regions(l.Shared.Hide), show = Regions(l.Shared.Show);
            if (hide.Length > 0) notes.Add("hides " + hide);
            if (show.Length > 0) notes.Add("shows " + show);
            if (l.Other) notes.Add("another version than in the code");
            if (l.Unknown > 0) notes.Add(l.Unknown + (l.Unknown == 1 ? " option" : " options") + " your version does not have");
            return "- " + (mod != null ? Session.Shown(mod) : l.Mine.DisplayName) + OutfitCode.SlotText(l.Shared) + (notes.Count > 0 ? "\n    " + string.Join("; ", notes.ToArray()) : "");
        }
        static string Regions(uint bits) { return string.Join(", ", BodyRegions.All.Where(r => (bits & r.Bits) != 0).Select(r => r.Name.ToLowerInvariant()).ToArray()); }

        string Preview(OutfitMatch match, OutfitCode code) {
            string text = "Turned on:\n" + string.Join("\n", match.Here.Select(LineOf).ToArray());
            if (match.Missing.Any()) text += "\n\nNot installed, left out:\n" + MissingText(match) + "\n" + GetThem;
            int any = AnyArmorNow();
            if (code.AnyArmor != 0 && any != 0 && any != code.AnyArmor) text += "\n\nShow outfits on any armor: " + (any == 2 ? "on -> off" : "off -> on");
            return text;
        }

        void UseOutfits(OutfitMatch match, OutfitCode code, bool others) {
            Do("Putting on the outfits of the code...", delegate {
                string root = Session.Root;
                var older = OutfitsBefore.Exists(root) ? OutfitsBefore.Load(root) : null;
                OutfitsBefore.Now(root, AnyArmorNow()).Save(root);
                List<string> covered;
                try { RdbSkins.SetMany(root, match.Wanted(root, others), true, out covered); }
                catch { if (older != null) older.Save(root); else OutfitsBefore.Forget(root); throw; }
                SetAnyArmor(code.AnyArmor);
                int on = match.Here.Count(), missing = match.Missing.Count();
                Record("OUTFITS_CODE", "used: " + on + " outfits, " + missing + " not installed" + (covered.Count > 0 ? "; covered: " + Joined(covered, ", ") : ""));
                return delegate {
                    Play(ForgeSound.ToggleOn);
                    Session.SyncSettings();
                    Refresh();
                    Host.Say("Outfits of the code are on (" + on + ")." + (covered.Count > 0 ? " Turned off, same armor: " + Joined(covered, ", ") + "." : "") + (missing > 0 ? " " + missing + " not installed: " + Few(match.Missing.Select(l => l.Shared.Name).ToList()) + ". " + GetThem : "")
                        + " To go back: Undo pasted outfits, in the same menu.", null);
                    Session.RaiseModsChanged();
                };
            });
        }

        internal void UndoOutfits() {
            if (LiveBridge.IsGameRunning()) { Host.Say(CloseFirst, null); return; }
            Host.Ask(new ForgeQuestion { Title = "Undo the pasted outfits?", Text = "All outfits, their options and body parts go back to how they were before you used the code.", Yes = "Undo" }, delegate(ForgeAnswer answer) {
                if (answer == null || !answer.Yes) return;
                Do("Putting your outfits back...", delegate {
                    var before = OutfitsBefore.Load(Session.Root);
                    List<string> covered;
                    RdbSkins.SetMany(Session.Root, before.Outfits, false, out covered);
                    SetAnyArmor(before.AnyArmor);
                    OutfitsBefore.Forget(Session.Root);
                    Record("OUTFITS_CODE", "undone");
                    return delegate {
                        Play(ForgeSound.ToggleOn);
                        Session.SyncSettings();
                        Refresh();
                        Host.Say("Your outfits from before are back.", null);
                        Session.RaiseModsChanged();
                    };
                });
            });
        }
    }
}
