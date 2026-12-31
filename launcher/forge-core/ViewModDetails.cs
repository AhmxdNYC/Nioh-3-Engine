using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Shrine {
    // Everything about one mod, for under its line: icon, type, keys, file, options, the Body tab and what to look at.
    public sealed partial class ModsPage {
        ModDetails DetailsOf(ModRow row) {
            var item = row.Item;
            var d = new ModDetails { Drawing = refusals };
            d.Icon = Session.Icons.Get(item.Name);
            d.IconTip = d.Icon.Length > 0 ? "Click to change this icon" : "Click to choose an icon";
            d.TypeText = item.IsFeature ? "Built-in" : item.IsSkin ? "Skin" : item.IsAudio ? "Audio" : item.IsOverlay ? "Overlay" : item.IsModule ? "Module"
                : item.Name.StartsWith("plugins/", StringComparison.OrdinalIgnoreCase) ? "Plugin" : "ASI";
            d.TypeTip = item.IsFeature ? "Built-in feature inside " + item.ParentTitle + (item.FeatureLive ? " · supports live hot-reload" : "") : "Mod format: " + d.TypeText;
            d.KeysText = KeysText(ModFacts.KeysOf(Session.Keybinds, item));
            if (d.KeysText != null) {
                d.KeysTip = "Active shortcuts — click to edit in Hotkeys";
                d.KeysLink = new ForgeLink { Page = ForgeLink.Hotkeys, Target = ModFacts.KeysOf(Session.Keybinds, item)[0].Id };
            }
            var settings = ModFacts.SettingsOf(Session.Settings, item);
            if (settings != null) {
                var own = ModFacts.OwnRows(settings, item);
                d.SettingsText = "Settings (" + own.Count + ")";
                d.SettingsTip = "Open " + own.Count + " settings for " + row.Name + " (" + (own.Count > 0 ? own[0].IniDisplay : settings.IniDisplay) + ")";
                d.SettingsLink = new ForgeLink { Page = ForgeLink.Settings, Target = settings.Id };
            }
            if (Library.IsTrialsMod(item) && !item.Conflict) {
                d.FolderText = "Open trials folder";
                d.FolderTip = "Your combos are here, one small text file each. Send one to a friend. To add one you got, drop it on this window.";
                d.OpenFolder = delegate { OpenTrials(item); };
            }
            var issue = compat.ForMod(item.Name);
            if (issue != null && !item.Enabled) { d.Badge = issue.Badge; d.BadgeTip = issue.Detail; }
            bool showFile = Session.Names.HasCustom(item.Name) || !string.Equals(row.Name, item.Name, StringComparison.OrdinalIgnoreCase);
            d.Files = ModFacts.FilesOf(Session.Library, item).Select(ForgePath.Shown).ToList();
            d.FilesText = d.Files.Count == 0 ? null : d.Files.Count + (d.Files.Count == 1 ? " file" : " files");
            if (item.Conflict) {
                d.FileText = showFile ? item.Name : null;
                d.ClashText = ModFacts.ClashTitle(item);
                d.Fixes.Add(new ModFix { Text = "Both copies are in the folder. Keep the one you want and delete the other.", ButtonText = "Show the files",
                    Run = delegate { Host.Open(new ForgeLink { Page = ForgeLink.File, Target = EngineLayout.At(Session.Root, item.SourceFile ?? item.Name) }); } });
                return d;
            }
            d.Description = string.IsNullOrWhiteSpace(item.Description) ? null : item.Description;
            d.MetaText = MetaOf(item, showFile);
            // A line for each bonus with another mod: lit when that one is on, dim when it is off, none when it is not installed.
            foreach (var combo in ModCombos.LinesFor(item, mods)) {
                bool lit = combo.State == ModCombos.State.Lit;
                d.Combos.Add(new ModCombo { Text = "\u2726 " + combo.Shown, Lit = lit, Tip = lit ? "Both mods are on: this bonus is active."
                    : "Optional bonus: turn on " + combo.OtherName + " to get it. Both mods also work alone." });
            }
            if (item.IsSkin) AddOutfit(d, row);
            var disarmed = item.Enabled ? Session.Library.ReadDisarmedAtStart(item) : null;
            if (disarmed != null)
                d.Fixes.Add(new ModFix { Text = "Starts off in-game (" + disarmed.IniName + ": enabled_at_start=0) until you press " + disarmed.HotkeyLabel + ".", ButtonText = "Start it on",
                    Run = delegate { EnableAtStart(disarmed); } });
            if (issue != null && issue.Kind != ModCompatKind.Ok && item.Enabled)
                d.Fixes.Add(new ModFix { Text = issue.ShortReason + ". Check its page for an update.", ButtonText = "Turn it off", Run = delegate { TurnOffOutdated(item); } });
            return d;
        }

        string MetaOf(Mod item, bool showFile) {
            var parts = new List<string> {
                item.IsFeature ? item.ParentTitle + " · [" + item.FeatureSection + "] " + item.FeatureKey : showFile ? item.Name : "",
                ModFacts.SizeText(Session.Library, item), item.IsSkin ? item.SkinMeta : item.IsAudio ? item.AudioMeta : "", item.IsFeature && item.Enabled && item.FeatureLive ? "Live in-game" : ""
            };
            return string.Join("  ·  ", parts.Where(p => !string.IsNullOrWhiteSpace(p)).ToArray());
        }

        // ---- outfits

        void AddOutfit(ModDetails d, ModRow row) {
            var outfit = RdbSkins.LoadSkin(Session.Root, RdbSkins.TryParseSlug(row.File));
            if (outfit == null) return;
            string replaces = ArmorIndex.Summary(outfit.AssetHashes);
            if (replaces.Length > 0) {
                d.Replaces = replaces + " — equip one of these to see it.";
                d.ReplacesTip = "Worked out from the outfit's model/texture files. (M) = male, (F) = female appearance.";
            }
            for (int i = 0; i < outfit.Features.Count; i++) d.Options.Add(OptionOf(row, outfit, i));
            d.Body = BodyOf(row, outfit);
        }

        ModOption OptionOf(ModRow row, SkinRecord outfit, int index) {
            var feature = outfit.Features[index];
            var values = new List<string>();
            if (feature.Optional) values.Add("");
            values.AddRange(feature.Options);
            Func<string, string> named = v => v.Length == 0 ? "None" : v.Replace('_', ' ');
            return new ModOption {
                Name = string.IsNullOrWhiteSpace(feature.Name) ? feature.Directory : feature.Name, Values = values.Select(named).ToList(), Selected = Math.Max(0, values.IndexOf(feature.Choice ?? "")),
                Tip = "Outfit option (folder " + feature.Directory + "/<option>). Changing it rebuilds the outfit.",
                OnPick = delegate(int i) {
                    Do("Rebuilding " + row.Name + "...", delegate {
                        RdbSkins.SetFeatureChoice(Session.Root, outfit.Slug, index, values[i]);
                        Record("SKIN_OPTION", outfit.Slug + " " + feature.Directory + " -> " + (values[i].Length == 0 ? "none" : values[i]));
                        return delegate {
                            Refresh();
                            Host.Say(row.Name + ": " + feature.Name + " = " + named(values[i]) + (row.Item.Enabled ? " — outfit rebuilt." : " — used when you turn it On."), null);
                        };
                    });
                }
            };
        }

        OutfitBody BodyOf(ModRow row, SkinRecord outfit) {
            uint modHide, modShow;
            bool applies;
            BodyPartMasks.ModBits(Session.Root, outfit, out modHide, out modShow, out applies);
            Func<BodyRegions.Region, bool> changed = r => BodyRegions.ModeOf(r, outfit.BodyHide, outfit.BodyShow) != BodyMode.Auto;
            int count = BodyRegions.All.Count(changed);
            var body = new OutfitBody(bodyTabs, row.Item.Name) {
                TabText = count > 0 ? "Body · " + count : "Body", TabTip = "Hide or show body parts under this outfit (arms, hands, legs, feet, torso...)",
                Note = "Auto = the outfit mod's own mask. Hide / Show override it for this outfit" + (row.Item.Enabled ? "; applied right away (close Nioh 3 first)." : "; used when you turn the outfit On."),
                Warning = applies ? null : "This outfit has no body mask and no known armor it replaces, so these settings have nothing to apply to.",
                CanResetAll = outfit.HasBodyOverrides, ResetAllTip = "Put every body part back on Auto (the outfit mod's own mask)",
                ResetAll = delegate { SetBody(row, outfit, 0u, 0u, "all body parts back to mod default"); }, Groups = new List<OutfitBodyGroup>()
            };
            foreach (string name in BodyRegions.Groups) {
                var regions = BodyRegions.All.Where(r => r.Group == name).ToList();
                bool advanced = name == BodyRegions.GroupAdvanced;
                body.Groups.Add(new OutfitBodyGroup {
                    Title = advanced ? "Advanced: body rows without a known name (" + regions.Count + ")" : name, Advanced = advanced, StartsOpen = !advanced || regions.Any(changed),
                    Tip = advanced ? "Mask bits the game uses that nobody has matched to a body part yet; change them only to experiment" : null,
                    Parts = regions.Select(r => PartOf(row, outfit, r, BodyRegions.ModAction(r, modHide, modShow))).ToList()
                });
            }
            return body;
        }

        OutfitBodyPart PartOf(ModRow row, SkinRecord outfit, BodyRegions.Region region, string modDoes) {
            var bits = Enumerable.Range(0, 32).Where(i => (region.Bits >> i & 1) != 0).Select(i => i.ToString(CultureInfo.InvariantCulture)).ToArray();
            string lower = region.Name.ToLowerInvariant();
            var modes = new[] { BodyMode.Auto, BodyMode.Hide, BodyMode.Show };
            Action<BodyMode, string> set = (mode, what) => {
                uint hide = outfit.BodyHide, show = outfit.BodyShow;
                BodyRegions.SetMode(region, mode, ref hide, ref show);
                SetBody(row, outfit, hide, show, what);
            };
            return new OutfitBodyPart {
                Name = region.Name, Tip = "Body mesh row" + (bits.Length > 1 ? "s " : " ") + string.Join(" + ", bits), ActionText = modDoes, Modes = modes.Select(m => m.ToString()).ToList(),
                ModeTips = new[] { "Use the outfit mod's own mask (" + modDoes.ToLowerInvariant() + ")", "Always hide " + lower + " under this outfit", "Always show " + lower + " under this outfit" },
                Selected = Array.IndexOf(modes, BodyRegions.ModeOf(region, outfit.BodyHide, outfit.BodyShow)), ResetTip = "Reset " + lower + " to mod default (Auto)",
                OnPick = i => set(modes[i], region.Name + " = " + modes[i]), OnReset = () => set(BodyMode.Auto, region.Name + " back to mod default")
            };
        }

        void SetBody(ModRow row, SkinRecord outfit, uint hide, uint show, string what) {
            Do("Rebuilding " + row.Name + "...", delegate {
                if (!RdbSkins.SetBodyOverrides(Session.Root, outfit.Slug, hide, show)) return null;
                string text = BodyRegions.Describe(hide, show);
                Record("SKIN_BODY", outfit.Slug + " " + (text.Length == 0 ? "all Auto" : text));
                var now = RdbSkins.LoadSkin(Session.Root, outfit.Slug);
                bool on = now != null && now.Enabled, live = on && !VanillaLaunch.IsVanillaMode(Session.Root) && LiveBridge.IsGameRunning();
                return delegate {
                    Refresh();
                    Host.Say(row.Name + ": " + what + (live ? " — applied live in game by the Outfits mod." : on ? " — body mask rebuilt." : " — used when you turn it On."), null);
                };
            });
        }
    }
}
