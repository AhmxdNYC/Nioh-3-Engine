using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // What the player is dragging: one mod (File), or a whole pack (File is null, From is the category it is in).
    public sealed class DragUnit {
        public string File { get; set; }
        public string PackId { get; set; }
        public string From { get; set; }
        public string Shown { get; set; }
    }

    // Where it can be dropped: beside a mod or a pack (File), or in a category (File is null).
    public sealed class DropPlace {
        public string Category { get; set; }
        public string File { get; set; }
        public string PackId { get; set; }
        public bool IsPack { get; set; }  // the line of a pack itself. A row inside an open pack only takes mods of that pack
    }

    // Something the player should look at. Go takes the player to where it is fixed.
    public sealed class ModProblem {
        public string Text { get; internal set; }
        public string Tip { get; internal set; }
        public Action Go { get; internal set; }
    }

    // A card on the Needs attention page. Run and Dismiss are null when there is nothing to click.
    public sealed class ModNotice {
        public string Title { get; internal set; }
        public string Text { get; internal set; }
        public string ButtonText { get; internal set; }
        public Action Run { get; internal set; }
        public Action Dismiss { get; internal set; }
        internal const string DismissTip = "Hide this until you launch the game or open Mod Forge again";
    }

    // A group of mods that opens and closes: a pack, a category, or "Other mods". The same object stays in use while it is in the list.
    public sealed class ModGroup : ViewObject {
        internal readonly ModsPage Page;
        internal List<Mod> All = new List<Mod>();        // also the ones a search or filter hides
        internal List<KeyValuePair<Mod, string>> Mods = new List<KeyValuePair<Mod, string>>();  // mod, the category it is filed in

        internal ModGroup(ModsPage page, string key) { Page = page; Key = key; Parts = new ModPart[0]; }

        public string Key { get; private set; }
        public string Name { get; internal set; }
        public string Icon { get; internal set; }         // Layers, Gear, Kimono, Box, Folder or Picture
        public string Help { get; internal set; }
        public string Category { get; internal set; }     // null: the list without groups, when the library layout cannot be read
        public string PackId { get; internal set; }       // null: not a pack
        public bool Open { get; internal set; }
        public bool CanOpen { get; internal set; }
        public string ActiveText { get; internal set; }   // "5/7 active", or "Drop mods here"
        public string ArrowText { get; internal set; }    // "Show 7 mods", "Hide mods"
        public string Badge { get; internal set; }        // on the outfits: "Auto addresses", or "Not shown in the game" with the reason as its tip; else null
        public string BadgeTip { get; internal set; }
        public Tone BadgeTone { get; internal set; }      // Normal, or Warn when the badge asks for attention
        public string NotShownReason { get; internal set; }  // why the outfits are not shown in the game, to show as text (a gamepad has no tooltip); null: all is well
        public ModProblem Warning { get; internal set; }  // "2 warnings", or null
        public IList<ModPart> Parts { get; internal set; }  // only filled while it is open
        public DragUnit Drag { get; internal set; }       // null: stays where it is
        public DropPlace Place { get; internal set; }

        public void Flip() { Page.FlipGroup(this); }
        public IList<ForgeMenuItem> Menu() { return Page.MenuOf(this); }

        internal void Settle() {
            RaiseIfChanged(Name, Icon, Help, Category, Open, CanOpen, ActiveText, ArrowText, Badge, BadgeTip, BadgeTone, NotShownReason, Warning == null ? "" : Warning.Text + Warning.Tip,
                string.Join("|", Parts.Select(p => p.Key).ToArray()), Place == null ? "" : Place.File);
        }
    }

    // A part of a pack with a title of its own. A group without parts has one part without a name.
    public sealed class ModPart : ViewObject {
        internal readonly ModsPage Page;
        internal List<Mod> Members = new List<Mod>();

        internal ModPart(ModsPage page, string key) { Page = page; Key = key; Rows = new ModRow[0]; }

        public string Key { get; private set; }
        public string Name { get; internal set; }        // null: no title line, only the mods
        public string Empty { get; internal set; }       // said instead of rows while nothing is in it; else null
        public bool HasMods { get { return Members.Count > 0; } }
        public string ActiveText { get; internal set; }  // null while nothing is in it
        public bool Open { get; internal set; }
        public bool Last { get; internal set; }          // the group ends with it
        public IList<ModRow> Rows { get; internal set; }  // only filled while it is open

        public void Flip() { Page.FlipPart(this); }
        public IList<ForgeMenuItem> Menu() { return Page.MenuOf(this); }

        internal void Settle() { RaiseIfChanged(Name, Empty, ActiveText, Open, Last, string.Join("|", Rows.Select(r => r.File).ToArray())); }
    }

    public sealed class ModRow : ViewObject {
        internal readonly ModsPage Page;
        internal Mod Item;
        internal List<Mod> Members;  // a card: the mods it stands for; Item is null

        internal ModRow(ModsPage page, string file) { Page = page; File = file; Problems = new ModProblem[0]; }

        public string File { get; private set; }         // its name in the library ("Mods/BossRush"); the key of the row
        public string Name { get; internal set; }
        public string Tip { get; internal set; }
        public bool On { get; internal set; }
        public bool Conflict { get; internal set; }      // two copies are installed: no switch
        public string SwitchText { get; internal set; }  // On, Off or Conflict
        public string WhyOff { get; internal set; }      // why it cannot be turned on, to show as text; else null
        public bool CanSwitch { get { return !Conflict && WhyOff == null; } }
        public bool Dim { get; internal set; }
        public IList<ModProblem> Problems { get; internal set; }
        public bool DetailsOpen { get; internal set; }
        public ModDetails Details { get; internal set; }  // null while they are closed
        public string Category { get; internal set; }
        public string InsidePack { get; internal set; }
        public bool IsCard { get { return Members != null; } }  // several mods shown as one: its switch is for all of them
        public bool InCard { get; internal set; }        // one of the mods of the card above it
        public string CardText { get; internal set; }    // on a card: "2 of 3 on"; else null
        public bool Last { get; internal set; }          // the last line of its group
        public DragUnit Drag { get; internal set; }
        public DropPlace Place { get; internal set; }

        public void Toggle() { Page.Toggle(this); }
        public void FlipDetails() { Page.ShowDetails(File, !DetailsOpen); }
        public void PickIcon() { if (!IsCard) Page.AskIcon(this); }
        public IList<ForgeMenuItem> Menu() { return Page.MenuOf(this); }

        internal void Settle() {
            RaiseIfChanged(Name, Tip, SwitchText, WhyOff, Dim, InCard, CardText, DetailsOpen, Details == null ? "" : Details.Signature, Category, InsidePack, Last,
                string.Join("|", Problems.Select(p => p.Text + p.Tip).ToArray()));
        }
    }

    // What is under a mod's line. A new object each time something in it changed.
    public sealed class ModDetails {
        public string Icon { get; internal set; }          // the player's emoji, or empty
        public string IconTip { get; internal set; }
        public string TypeText { get; internal set; }
        public string TypeTip { get; internal set; }
        public string KeysText { get; internal set; }      // null: no hotkeys
        public string KeysTip { get; internal set; }
        public ForgeLink KeysLink { get; internal set; }
        public string SettingsText { get; internal set; }  // "Settings (12)", or null
        public string SettingsTip { get; internal set; }
        public ForgeLink SettingsLink { get; internal set; }
        public string FolderText { get; internal set; }    // a folder of the mod with files for the player, or null
        public string FolderTip { get; internal set; }
        public Action OpenFolder { get; internal set; }
        public string Badge { get; internal set; }         // a warning about a mod that is off, or null
        public string BadgeTip { get; internal set; }
        public string FileText { get; internal set; }      // two copies: the file's name, or null
        public string ClashText { get; internal set; }     // two copies: which files, or null
        public string Description { get; internal set; }
        public string MetaText { get; internal set; }      // file, size, "Live in-game"; may be empty
        public IList<ModCombo> Combos { get; internal set; }
        public IList<string> Files { get; internal set; }  // every file of the mod, as a path below the game folder
        public string FilesText { get; internal set; }     // "12 files", or null
        public string Replaces { get; internal set; }      // outfits: which armor to equip, or null
        public string ReplacesTip { get; internal set; }
        public IList<ModOption> Options { get; internal set; }  // outfits: choices the mod ships
        public OutfitBody Body { get; internal set; }      // outfits: the Body tab, or null
        public IList<ModFix> Fixes { get; internal set; }

        internal int Drawing;

        internal ModDetails() {
            Combos = new List<ModCombo>();
            Files = new List<string>();
            Options = new List<ModOption>();
            Fixes = new List<ModFix>();
        }

        internal string Signature {
            get {
                return Drawing + "\u001e" + string.Join("\u001e", new[] { Icon, TypeText, TypeTip, KeysText, SettingsText, SettingsTip, FolderText, Badge, BadgeTip, FileText, ClashText, Description, MetaText, Replaces }
                    .Concat(Combos.Select(c => c.Text + c.Lit)).Concat(Options.Select(o => o.Name + string.Join("|", o.Values.ToArray()) + o.Selected))
                    .Concat(Fixes.Select(f => f.Text)).Concat(Files).Concat(new[] { Body == null ? "" : Body.Signature }).ToArray());
            }
        }
    }

    // A bonus with another mod. Lit when both are on.
    public sealed class ModCombo {
        public string Text { get; internal set; }
        public string Tip { get; internal set; }
        public bool Lit { get; internal set; }
    }

    // A warning with the button that fixes it.
    public sealed class ModFix {
        public string Text { get; internal set; }
        public string ButtonText { get; internal set; }
        public Action Run { get; internal set; }
    }

    public sealed class ModOption {
        internal Action<int> OnPick;
        public string Name { get; internal set; }
        public string Tip { get; internal set; }
        public IList<string> Values { get; internal set; }
        public int Selected { get; internal set; }
        public void Pick(int index) { if (index >= 0 && index < Values.Count && index != Selected) OnPick(index); }
    }

    // The body under an outfit: every part as the mod wants it, or always hidden or shown.
    public sealed class OutfitBody {
        readonly HashSet<string> open;
        readonly string outfit;
        internal OutfitBody(HashSet<string> open, string outfit) { this.open = open; this.outfit = outfit; }
        // The Body tab is the open one, not the Outfit tab. Remembered for every outfit until Mod Forge closes.
        public bool Open { get { return open.Contains(outfit); } set { if (value) open.Add(outfit); else open.Remove(outfit); } }
        public string TabText { get; internal set; }       // "Body", or "Body · 2" with two changed parts
        public string TabTip { get; internal set; }
        public string Note { get; internal set; }
        public string Warning { get; internal set; }       // why the settings do nothing for this outfit, or null
        public bool CanResetAll { get; internal set; }
        public string ResetAllTip { get; internal set; }
        public Action ResetAll { get; internal set; }
        public IList<OutfitBodyGroup> Groups { get; internal set; }
        internal string Signature {
            get { return TabText + Note + Warning + string.Join("|", Groups.SelectMany(g => g.Parts).Select(p => p.ActionText + p.Selected).ToArray()); }
        }
    }

    public sealed class OutfitBodyGroup {
        public string Title { get; internal set; }
        public string Tip { get; internal set; }
        public bool Advanced { get; internal set; }        // can be closed; the others are always open
        public bool StartsOpen { get; internal set; }
        public IList<OutfitBodyPart> Parts { get; internal set; }
    }

    public sealed class OutfitBodyPart {
        internal Action<int> OnPick;
        internal Action OnReset;
        public string Name { get; internal set; }
        public string Tip { get; internal set; }
        public string ActionText { get; internal set; }    // what the mod itself does: "Mod hides" ...
        public IList<string> Modes { get; internal set; }  // Auto, Hide, Show
        public IList<string> ModeTips { get; internal set; }
        public int Selected { get; internal set; }
        public string ResetTip { get; internal set; }
        public bool CanReset { get { return Selected != 0; } }
        public void Pick(int index) { if (index >= 0 && index < Modes.Count && index != Selected) OnPick(index); }
        public void Reset() { if (CanReset) OnReset(); }
    }
}
