using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // The settings Mod Forge finds, and what it writes in the mods' ini files.
    static partial class Verify {
        static void SettingsTests(string temp) {
            string root = Path.Combine(temp, "settings-l2");
            Directory.CreateDirectory(Path.Combine(root, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "StyleMeter"));
            Directory.CreateDirectory(Path.Combine(root, "Mods", "CamKi"));
            File.WriteAllBytes(Path.Combine(root, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(root, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(root, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(root, "Mods", "StyleMeter", "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("SM"));

            string efIni = Path.Combine(root, "Performance", "EngineFix", "Nioh3EngineFix.ini");
            string origEf = "; Header comment\r\n[General]\r\n; keep enabled note\r\nEnabled = 1 ; inline note\r\nUnknownKey=keepme\r\n\r\n[Overlay]\r\nFpsCounter = 0 ; keep fps comment\r\nBrightness=1.0\r\n\r\n[CustomSection]\r\nFoo=Bar\r\n";
            File.WriteAllText(efIni, origEf, new UTF8Encoding(false));
            string menuIni = Path.Combine(root, "Mods", "Tools", "Menu", "Nioh3Menu.ini");  // [Overlay] is the menu's
            Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
            File.WriteAllText(menuIni, origEf, new UTF8Encoding(false));

            File.WriteAllText(Path.Combine(root, "Mods", "StyleMeter", "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDisplayName=Style Meter\r\nDll=Nioh3StyleMeter.dll\r\nTab=Style Meter\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n\r\n" +
                "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n\r\n" +
                "[Row]\r\nType=slider\r\nLabel=Size (%)\r\nSection=StyleMeter\r\nKey=StyleMeterScale\r\nDefault=100\r\nMin=25\r\nMax=400\r\nStep=25\r\n\r\n" +
                "[Row]\r\nType=list\r\nLabel=Rank colors\r\nSection=StyleMeter\r\nKey=ClassicRankColors\r\nDefault=0\r\nItems=Nioh gear,Classic\r\n",
                new UTF8Encoding(false));

            File.WriteAllText(Path.Combine(root, "Mods", "CamKi", "Nioh3CamKiProbe.ini"), "[CamKiProbe]\r\nLockOnPull=-30\r\n", new UTF8Encoding(false));

            Action<string, string> headed = (name, heading) => {
                Directory.CreateDirectory(Path.Combine(root, "Mods", name));
                File.WriteAllText(Path.Combine(root, "Mods", name, "manifest.ini"), "[Mod]\r\nName=" + name + "\r\nDll=" + name + ".dll\r\nSettingsHeading=" + heading
                    + "\r\n[Row]\r\nType=toggle\r\nLabel=On\r\nSection=S\r\nKey=K\r\nDefault=0\r\n", new UTF8Encoding(false));
            };
            headed("HeadLoose", "installed MODS"); headed("HeadZNew", "weather things"); headed("HeadCase", "CAMERA & look"); headed("HeadNew", "Weather Things"); headed("HeadNone", ""); headed("HeadLong", new string('x', 41));

            LiveBridge.GameRunningOverride = () => false;
            string testEvent = "Local\\Nioh3Engine_ShrineSelfTest_" + Guid.NewGuid().ToString("N");
            LiveBridge.EventNameOverride = testEvent;
            try {
                var store = new SettingsStore(root);
                Check(() => store.Categories.Count >= 16, "settings catalog loads EngineFix, Look, CamKi, BossRush, and manifest categories");
                var camera = store.Categories.Where(c => c.IniPath != null && c.IniPath.EndsWith("Nioh3CamKiProbe.ini", StringComparison.OrdinalIgnoreCase)).ToList();
                Check(() => camera.Count == 1 && camera[0].Name == "Camera Customization" && camera[0].Items.Count == 9 && camera[0].Items.All(i => i.Kind == SettingKind.Number && i.ApplyNote == "Applies live (~2 s)"),
                    "one page has all camera settings");
                Check(() => { var pull = camera[0].Items.Single(i => i.Key == "LockOnPull"); return pull.Value == "-30" && pull.DefaultValue == "0" && pull.Lo == -100 && pull.Hi == 100 && pull.Step == 10; },
                    "lock-on strength goes both ways and 0 is the game");
                Func<string, string> under = name => store.Categories.Single(c => c.Id == "Manifest:" + name).Group;
                var look = store.Categories.Where(c => string.Equals(c.Group, "Camera & Look", StringComparison.OrdinalIgnoreCase)).ToList();
                int first = look.Count == 0 ? 0 : store.Categories.IndexOf(look[0]);
                Check(() => look.Select(c => c.Id).SequenceEqual(new[] { "Look:ColorFilter", "CamKi:Camera", "Manifest:HeadCase" }) && look.All(c => c.Group == "Camera & Look")
                    && store.Categories.IndexOf(look[2]) == first + 2, "a manifest names the heading of its page: one heading in one piece, whatever the upper and lower case");
                Check(() => under("HeadNew") == "Weather Things" && under("HeadNone") == "Installed Mods" && under("HeadLong") == "Installed Mods" && under("StyleMeter") == "Installed Mods",
                    "a new heading is made; without one, or with an overlong one, the page is under Installed Mods");
                var heads = store.Categories.Select(c => c.Group).ToList();
                Check(() => under("HeadLoose") == "Installed Mods" && under("HeadZNew") == "Weather Things" && heads.Where((h, i) => i == 0 || heads[i - 1] != h).GroupBy(h => h, StringComparer.OrdinalIgnoreCase).All(h => h.Count() == 1),
                    "no heading stands there twice");
                var overlayCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:Overlay");
                var genCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:General");
                var epCat = store.Categories.FirstOrDefault(c => c.Id == "Nioh3EngineFix:ExtraPerf");
                var smCat = store.Categories.FirstOrDefault(c => c.Id == "Manifest:StyleMeter");
                Check(() => genCat != null && genCat.IniPath.Equals(efIni, StringComparison.OrdinalIgnoreCase),
                    "Layout-2 EngineFix settings resolve to Performance/EngineFix/Nioh3EngineFix.ini");
                Check(() => overlayCat != null && overlayCat.Group == SettingsStore.MenuHeading && overlayCat.IniPath.Equals(menuIni, StringComparison.OrdinalIgnoreCase),
                    "the overlay's page is under Mod Menu and names the menu's own ini");
                Check(() => smCat != null && smCat.IniPath.Equals(Path.Combine(root, "Mods", "Training", "Nioh3Training.ini"), StringComparison.OrdinalIgnoreCase),
                    "Layout-2 StyleMeter manifest resolves IniIn=root to Mods/Training/Nioh3Training.ini");

                var fps = overlayCat.Items.First(i => i.Key == "FpsCounter");
                var bright = overlayCat.Items.First(i => i.Key == "Brightness");
                var enabled = genCat.Items.First(i => i.Key == "Enabled");
                var preset = epCat.Items.First(i => i.Key == "Preset");
                Check(() => fps.Value == "0" && fps.Kind == SettingKind.Toggle && fps.Apply == ApplyMode.Live,
                    "FpsCounter reads current INI value as Live toggle");
                Check(() => enabled.Apply == ApplyMode.NextLaunch,
                    "General.Enabled is marked NextLaunch");
                Check(() => preset.Kind == SettingKind.Choice && preset.Choices.Any(c => c.Raw == "7" && c.Label.Contains("Handheld Balanced")),
                    "ExtraPerf.Preset exposes friendly preset choices");
                var allEf = store.Categories.Where(c => c.Group == "Engine Fix").SelectMany(c => c.Items).ToList();
                var fw = allEf.First(i => i.Section == "Latency" && i.Key == "FrameWarp");
                var pc = allEf.First(i => i.Section == "Patches" && i.Key == "PoolConsolidate");
                var pf = allEf.First(i => i.Section == "Patches" && i.Key == "PrioFix");
                Check(() => fw.DefaultValue == "0" && fw.Kind == SettingKind.Toggle && fw.Apply == ApplyMode.Live,
                    "Latency.FrameWarp defaults to 0 as a Live toggle");
                Check(() => pc.DefaultValue == "0" && pc.Kind == SettingKind.Toggle,
                    "Patches.PoolConsolidate defaults to 0 (disabled by default, opt-in toggle)");
                Check(() => pf.DefaultValue == "-1" && pf.Kind == SettingKind.Choice && pf.Choices.Any(c => c.Raw == "-1" && c.Label.Contains("4 cores")),
                    "Patches.PrioFix defaults to -1 (Auto <= 4 cores)");

                // Pre-launch edit: atomic INI write preserves comments/unknown keys and writes NO trigger file
                var pre = store.SetValue(fps, "1");
                string trigPath = Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile);
                Check(() => !pre.GameRunning && !pre.AppliedLive && !File.Exists(trigPath),
                    "pre-launch setting edit writes INI without creating .shrine-reload trigger");
                string afterFps = File.ReadAllText(menuIni);
                Check(() => afterFps.Contains("FpsCounter = 1 ; keep fps comment")
                    && afterFps.Contains("; Header comment")
                    && afterFps.Contains("UnknownKey=keepme")
                    && afterFps.Contains("[CustomSection]\r\nFoo=Bar"),
                    "atomic settings INI write preserves comments, spacing, inline comments, and unknown keys");
                Check(() => File.ReadAllText(efIni) == origEf, "a menu setting leaves Engine Fix's ini alone");
                Check(() => !Directory.GetFiles(Path.GetDirectoryName(menuIni), ".shrine-*.tmp").Any(),
                    "atomic settings INI write leaves no temp files behind");

                // Decimal slider rounding & clamping
                store.SetValue(bright, "1.37");
                Check(() => bright.Value == "1.4" && File.ReadAllText(menuIni).Contains("Brightness=1.4"),
                    "decimal number setting snaps cleanly to step and writes exact value");

                // Manifest toggle/slider/list write to Mods/Training/Nioh3Training.ini
                var smOn = smCat.Items.First(i => i.Key == "StyleMeter");
                var smScale = smCat.Items.First(i => i.Key == "StyleMeterScale");
                var smColors = smCat.Items.First(i => i.Key == "ClassicRankColors");
                store.SetValue(smOn, "1");
                store.SetValue(smScale, "150");
                store.SetValue(smColors, "1");
                string trText = File.ReadAllText(smCat.IniPath);
                Check(() => trText.Contains("[StyleMeter]") && trText.Contains("StyleMeter=1")
                    && trText.Contains("StyleMeterScale=150") && trText.Contains("ClassicRankColors=1"),
                    "manifest toggle, slider, and list write atomically to Mods/Training/Nioh3Training.ini");

                // Mid-game live edit: signals the named event (Windows) + writes .shrine-reload trigger
                using (var reload = ForgePath.Windows ? new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, testEvent) : null) {
                    LiveBridge.GameRunningOverride = () => true;
                    var liveRes = store.SetValue(fps, "0");
                    bool signaled = reload == null || reload.WaitOne(200);
                    Check(() => liveRes.GameRunning && liveRes.AppliedLive && (liveRes.SignaledEvent || reload == null) && signaled,
                        "mid-game live setting edit signals Win32 named reload event");
                    Check(() => liveRes.WroteTrigger && File.Exists(trigPath) && File.ReadAllText(trigPath).Contains("key=FpsCounter"),
                        "mid-game live setting edit writes atomic .shrine-reload trigger file");

                    // Mid-game NextLaunch setting: saves INI, does NOT signal live event, notes next launch
                    var nextRes = store.SetValue(enabled, "0");
                    bool signaledNext = reload != null && reload.WaitOne(30);
                    Check(() => nextRes.GameRunning && !nextRes.AppliedLive && !signaledNext && nextRes.Message.Contains("next launch"),
                        "mid-game NextLaunch setting saves INI without signaling live event and tells player next launch");

                    // Reset section resets editable keys atomically and signals live reload
                    var rstRes = store.ResetCategory(overlayCat);
                    bool signaledRst = reload == null || reload.WaitOne(200);
                    Check(() => rstRes.AppliedLive && signaledRst && bright.Value == bright.DefaultValue,
                        "reset section restores defaults atomically and signals live reload");
                }

                // UTF-16 LE BOM preservation on settings INI
                var u16 = new UnicodeEncoding(false, true);
                File.WriteAllText(menuIni, "[Overlay]\r\n; \u6280\u80FD\r\nFpsCounter=0\r\n", u16);
                LiveBridge.GameRunningOverride = () => false;
                store.SetValue(fps, "1");
                byte[] u16Raw = File.ReadAllBytes(menuIni);
                Check(() => u16Raw.Length >= 2 && u16Raw[0] == 0xFF && u16Raw[1] == 0xFE
                    && Encoding.Unicode.GetString(u16Raw, 2, u16Raw.Length - 2).Contains("\u6280\u80FD")
                    && Encoding.Unicode.GetString(u16Raw, 2, u16Raw.Length - 2).Contains("FpsCounter=1"),
                    "settings INI write preserves UTF-16 LE BOM and Japanese comments");

                // Path traversal refused
                bool escaped = false;
                try { IniFile.WriteAtomic(root, Path.Combine(temp, "outside.ini"), new[] { new IniEdit { Section = "A", Key = "B", Value = "1" } }); }
                catch (IOException) { escaped = true; }
                Check(() => escaped && !File.Exists(Path.Combine(temp, "outside.ini")),
                    "settings INI writer refuses paths outside the game folder");
            } finally {
                LiveBridge.GameRunningOverride = null;
                LiveBridge.EventNameOverride = null;
            }
        }

        static void CancelModScalingTests(string temp) {
            // Simulate a real player dropping ren-/nioh3-cancel-mod (dinput8.dll + cancel.ini) alongside
            // Layout-2 + Nioh3SkillMod + YokaiMorphRevival + OptiScaler + ReShade!
            string folder = Path.Combine(temp, "scaling-all-mods");
            Directory.CreateDirectory(Path.Combine(folder, "Common"));
            Directory.CreateDirectory(Path.Combine(folder, "Performance", "EngineFix"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "BossRush"));
            Directory.CreateDirectory(Path.Combine(folder, "Mods", "Training"));
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));

            WriteFakePe(Path.Combine(folder, "Nioh3.exe"), DiagnosticsBundle.Dlc2Timestamp, 0x567A000);
            byte[] ualBytes = Encoding.ASCII.GetBytes("Ultimate-ASI-Loader-REAL-LOADER");
            File.WriteAllBytes(Path.Combine(folder, "dinput8.dll"), ualBytes);
            string ualHashBefore = Hash(Path.Combine(folder, "dinput8.dll"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE"));
            File.WriteAllBytes(Path.Combine(folder, "Common", "Core.dll"), Encoding.ASCII.GetBytes("CORE"));
            File.WriteAllBytes(Path.Combine(folder, "Performance", "EngineFix", "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.dll"), Encoding.ASCII.GetBytes("BR"));
            File.WriteAllBytes(Path.Combine(folder, "Mods", "Training", "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3SkillMod.asi"), Encoding.ASCII.GetBytes("SKILL"));
            File.WriteAllBytes(Path.Combine(folder, "plugins", "YokaiMorphRevival.dll"), Encoding.ASCII.GetBytes("YOKAI"));
            File.WriteAllBytes(Path.Combine(folder, "dxgi.dll"), Encoding.ASCII.GetBytes("OPTISCALER"));

            new FakeGame(temp, "scaling-all-mods").Menu("[Menu]\r\nEnabled = 1\r\nKey = F10\r\n");
            File.WriteAllText(Path.Combine(folder, "Mods", "BossRush", "Nioh3BossRush.ini"),
                "[Menu]\r\nOverlay = 1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Mods", "Training", "Nioh3Training.ini"),
                "[Debug]\r\nHotkeys = 1\r\nFreezeKey = 118\r\nBugKey = 119\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "general:\r\n  menu_key: F5\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"),
                "[General]\r\nEnabled=1\r\nKbmYokaiModKey=LAlt\r\nKbmShrineMenuKey=L\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "OptiScaler.ini"),
                "[Menu]\r\nOverlayMenu=auto\r\nShortcutKey=auto\r\nFGShortcutKey=auto\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(folder, "ReShade.ini"),
                "[INPUT]\r\nKeyOverlay=36,0,0,0\r\n", new UTF8Encoding(false));

            // Create ren-/nioh3-cancel-mod style drop folder (standalone non-UAL dinput8.dll + cancel.ini with commented ; hotkey_vk=118)
            string cancelDrop = Path.Combine(temp, "nioh3-cancel-mod-drop");
            Directory.CreateDirectory(cancelDrop);
            byte[] cancelProxyBytes = Encoding.ASCII.GetBytes("NIOH3-CANCEL-MOD-PROXY-DLL-v2.2");
            File.WriteAllBytes(Path.Combine(cancelDrop, "dinput8.dll"), cancelProxyBytes);
            File.WriteAllText(Path.Combine(cancelDrop, "cancel.ini"),
                "[cancel]\r\ndodge=1\r\nmist=1\r\n; hotkey_vk=118 ; toggle key (118 = F7)\r\n", new UTF8Encoding(false));

            var lib = new Library(folder);
            Check(() => lib.LooksLikeProxyModPack(cancelDrop), "detects ren-/nioh3-cancel-mod standalone dinput8.dll proxy folder");
            string msg = lib.ImportProxyModPack(cancelDrop);
            Check(() => Hash(Path.Combine(folder, "dinput8.dll")) == ualHashBefore
                && File.Exists(Path.Combine(folder, "cancel.asi.shrine-off"))
                && File.ReadAllBytes(Path.Combine(folder, "cancel.asi.shrine-off")).SequenceEqual(cancelProxyBytes)
                && File.Exists(Path.Combine(folder, "cancel.ini"))
                && msg.Contains("cancel.asi"),
                "auto-names cancel-mod proxy to cancel.asi.shrine-off, copies cancel.ini, and keeps UAL dinput8.dll untouched");

            // Also verify direct file drop (dinput8.dll path directly) works via ZIP too
            string cancelZip = Path.Combine(temp, "nioh3-cancel-mod-v2.2.zip");
            WriteZip(cancelZip, new[] { "dist/dinput8.dll", "dist/cancel.ini" },
                new[] { cancelProxyBytes, Encoding.UTF8.GetBytes("[cancel]\r\ndodge=1\r\n") });
            Check(() => lib.LooksLikeProxyModPack(cancelZip), "detects nested dist/dinput8.dll proxy mod inside a dropped ZIP");

            // Turn cancel.asi ON and verify F7 clash with Training + Home clash with OptiScaler/ReShade are BOTH detected & auto-resolved!
            var cancelMod = lib.Read().First(m => m.Name == "cancel.asi");
            lib.Toggle(cancelMod);
            var kb = new KeybindStore(folder);
            kb.Reload(lib, new SettingsStore(folder));
            Check(() => kb.Conflicts.Any(c => c.CanonicalKey == "KB:F7" && c.Entries.Any(e => e.IniDisplay == "cancel.ini")),
                "auto-detects cancel.ini commented default hotkey_vk=118 (F7) clashing with Training F7");

            var resolved = kb.AutoResolveConflicts();
            var cancelIniDisk = IniFile.Read(Path.Combine(folder, "cancel.ini"));
            Check(() => resolved.ResolvedCount >= 2 && kb.Conflicts.Count == 0
                && cancelIniDisk.ContainsKey("cancel") && cancelIniDisk["cancel"].ContainsKey("hotkey_vk")
                && cancelIniDisk["cancel"]["hotkey_vk"] != "118",
                "AutoResolve writes non-conflicting hotkey_vk into cancel.ini and clears all conflicts across all 6 mod ecosystems");
        }

        static void ThirdPartySettingsTests(string temp) {
            string folder = Path.Combine(temp, "thirdparty-settings");
            Directory.CreateDirectory(folder);
            Directory.CreateDirectory(Path.Combine(folder, "plugins"));
            Directory.CreateDirectory(Path.Combine(folder, "Nioh3SkillMod"));
            File.WriteAllBytes(Path.Combine(folder, "Nioh3.exe"), new byte[] { 0x4D, 0x5A, 0x90, 0x00 });

            // 1. cancel.ini with commented defaults
            File.WriteAllText(Path.Combine(folder, "cancel.ini"),
                "[cancel]\r\n; dodge=1 allows dodge cancel\r\ndodge=1\r\nmist=1\r\nhotkey_vk=122\r\n; block=0 ; allow ki pulse state\r\n; enabled_at_start=0 ; start active\r\n",
                new UTF8Encoding(false));

            // 2. plugins\YokaiMorphRevival.ini with toggles, floats, strings
            File.WriteAllText(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"),
                "[General]\r\n; Master switch\r\nEnabled=1\r\n; Aim mode string\r\nAimMode=DoubleTapLT_Or_LTL3\r\n; Super armor during morph\r\nEnableSuperArmor=1\r\nMorphDamageMultiplier=0.50\r\n",
                new UTF8Encoding(false));

            // 3. Nioh3SkillMod\SkillMod.default.yaml (no SkillMod.yaml yet)
            File.WriteAllText(Path.Combine(folder, "Nioh3SkillMod", "SkillMod.default.yaml"),
                "# Nioh 3 Skill Mod options\n"
                + "general:\n"
                + "  writes: live            # live = apply to game\n"
                + "  spirit_hold: no         # yes = held only\n"
                + "items:\n"
                + "  additional_flick_s_inputs: on    # CT 53 Additional flick inputs\n"
                + "  qol_and_balance_changes:\n"
                + "    enabled: on    # CT 55 QoL and balance changes\n"
                + "    sword:\n"
                + "      faster_dashq_q_q: on    # CT 54 Faster dashQ,Q,Q\n",
                new UTF8Encoding(false));

            // 4. Corrupt binary INI must be ignored fail-soft
            File.WriteAllBytes(Path.Combine(folder, "corrupt_mod.ini"), new byte[] { 0x00, 0xFF, 0xFE, 0x01, 0x02 });

            var store = new SettingsStore(folder);
            var cancelCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Cancel Mod");
            var yokaiCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Yokai Morph Revival");
            var skillCat = store.Categories.FirstOrDefault(c => c.Group == "Installed Mods" && c.Name == "Nioh 3 Skill Mod");
            Check(() => cancelCat != null && yokaiCat != null && skillCat != null,
                "auto-discovers Cancel Mod, Yokai Morph Revival (plugins), and Nioh 3 Skill Mod (YAML) under Installed Mods");

            var blockItem = cancelCat.Items.FirstOrDefault(i => i.Key == "block");
            var dodgeItem = cancelCat.Items.FirstOrDefault(i => i.Key == "dodge");
            Check(() => dodgeItem != null && dodgeItem.Kind == SettingKind.Toggle && dodgeItem.IsToggleOn()
                && blockItem != null && blockItem.Kind == SettingKind.Toggle && !blockItem.IsToggleOn(),
                "cancel.ini exposes active dodge=1 and commented-out default block=0 as toggles");

            store.SetValue(dodgeItem, "0");
            store.SetValue(blockItem, "1");
            var cancelDisk = IniFile.Read(Path.Combine(folder, "cancel.ini"));
            Check(() => cancelDisk["cancel"]["dodge"] == "0" && cancelDisk["cancel"]["block"] == "1",
                "toggling cancel.ini active and commented-default keys writes cleanly to cancel.ini");

            var aimItem = yokaiCat.Items.FirstOrDefault(i => i.Key == "AimMode");
            var armorItem = yokaiCat.Items.FirstOrDefault(i => i.Key == "EnableSuperArmor");
            Check(() => aimItem != null && aimItem.Kind == SettingKind.Text
                && armorItem != null && armorItem.Kind == SettingKind.Toggle && armorItem.Help.Contains("Super armor"),
                "plugins/YokaiMorphRevival.ini infers Text for AimMode, Toggle + comment help for EnableSuperArmor");

            store.SetValue(aimItem, "Toggle_LTRT");
            store.SetValue(armorItem, "0");
            var yokaiDisk = IniFile.Read(Path.Combine(folder, "plugins", "YokaiMorphRevival.ini"));
            Check(() => yokaiDisk["General"]["AimMode"] == "Toggle_LTRT" && yokaiDisk["General"]["EnableSuperArmor"] == "0",
                "editing YokaiMorphRevival.ini Text and Toggle saves atomically");

            var swordItem = skillCat.Items.FirstOrDefault(i => i.YamlPathKey == "items.qol_and_balance_changes.sword.faster_dashq_q_q");
            var holdItem = skillCat.Items.FirstOrDefault(i => i.YamlPathKey == "general.spirit_hold");
            Check(() => swordItem != null && swordItem.Kind == SettingKind.Toggle && swordItem.Label == "Faster dashQ,Q,Q"
                && holdItem != null && holdItem.Kind == SettingKind.Toggle && holdItem.ToggleTrueRaw == "yes",
                "SkillMod.default.yaml parses nested CT titles as labels and yes/no + on/off toggles");

            store.SetValue(swordItem, "off");
            store.SetValue(holdItem, "yes");
            string skillYamlPath = Path.Combine(folder, "Nioh3SkillMod", "SkillMod.yaml");
            string skillText = File.Exists(skillYamlPath) ? File.ReadAllText(skillYamlPath, Encoding.UTF8) : "";
            Check(() => File.Exists(skillYamlPath)
                && skillText.Contains("faster_dashq_q_q: off")
                && skillText.Contains("# CT 54 Faster dashQ,Q,Q")
                && skillText.Contains("spirit_hold: yes")
                && skillText.Contains("additional_flick_s_inputs: on"),
                "toggling SkillMod settings creates SkillMod.yaml from default and preserves comments and sibling keys");

            store.ResetCategory(skillCat);
            string resetText = File.ReadAllText(skillYamlPath, Encoding.UTF8);
            Check(() => resetText.Contains("faster_dashq_q_q: on") && resetText.Contains("spirit_hold: no"),
                "ResetCategory restores SkillMod.yaml back to SkillMod.default.yaml values");
        }

        static void B5ForgeCatalogTests(string temp) {
            // M4: the embedded catalog is the game's catalog, byte for byte, with the rows the old copy lacked
            byte[] embedded;
            using (var s = typeof(SettingsStore).Assembly.GetManifestResourceStream("Shrine.catalog.json"))
            using (var ms = new MemoryStream()) { s.CopyTo(ms); embedded = ms.ToArray(); }
            string gameCatalog = FindRepoFile(Path.Combine("mod", "settings", "catalog.json"));
            if (gameCatalog != null)
                Check(() => embedded.SequenceEqual(File.ReadAllBytes(gameCatalog)), "B5 M4: embedded catalog.json = mod/settings/catalog.json byte for byte");
            else
                Note("B5 M4: mod/settings/catalog.json not found next to the build (sparse checkout); byte check skipped");

            string dir = Path.Combine(temp, "b5-catalog");
            string efDir = Path.Combine(dir, "Performance", "EngineFix");
            string trDir = Path.Combine(dir, "Mods", "Training");
            string smDir = Path.Combine(dir, "Mods", "StyleMeter");
            string tpDir = Path.Combine(dir, "Mods", "ThirdPartyThing");
            foreach (string d in new[] { efDir, trDir, smDir, tpDir }) Directory.CreateDirectory(d);
            File.WriteAllBytes(Path.Combine(dir, "Nioh3.exe"), new byte[] { 0x4D, 0x5A });
            File.WriteAllBytes(Path.Combine(dir, "Nioh3Engine.asi"), Encoding.ASCII.GetBytes("ENGINE-ASI"));
            File.WriteAllBytes(Path.Combine(efDir, "Nioh3EngineFix.dll"), Encoding.ASCII.GetBytes("EF-DLL"));
            File.WriteAllBytes(Path.Combine(trDir, "Nioh3Training.dll"), Encoding.ASCII.GetBytes("TR-DLL"));
            File.WriteAllBytes(Path.Combine(smDir, "Nioh3StyleMeter.dll"), Encoding.ASCII.GetBytes("SM-DLL"));
            File.WriteAllBytes(Path.Combine(tpDir, "ThirdPartyThing.dll"), Encoding.ASCII.GetBytes("TP-DLL"));
            string efIni = Path.Combine(efDir, "Nioh3EngineFix.ini");
            File.WriteAllText(efIni, "[Patches]\r\nE1 = 1\r\nESM1 = 1\r\nPoolConsolidate = 0\r\n[GpuOpt]\r\nBarriers = 0\r\n"
                + "[ExtraPerf]\r\nXPRT = 0\r\nParticleAmount = 50\r\nRenderDistance = 1.00\r\n[Look]\r\nFilter = 3\r\n", new UTF8Encoding(false));
            // a Particle Reducer that points at XPRT (mod/Nioh3EngineFix/manifest.ini) plus a plain feature
            File.WriteAllText(Path.Combine(efDir, "manifest.ini"),
                "[Mod]\r\nName=EngineFix\r\nDll=Nioh3EngineFix.dll\r\nIni=Nioh3EngineFix.ini\r\nIniIn=mod\r\n"
                + "[Feature]\r\nId=ParticleAmount\r\nDisplayName=Particle Reducer\r\nSection=ExtraPerf\r\nKey=XPRT\r\nDefault=0\r\nOnValue=2\r\nOffValue=0\r\nLive=1\r\n"
                + "[Feature]\r\nId=HideGameHud\r\nDisplayName=Clean HUD\r\nSection=Menu\r\nKey=HideGameHud\r\nDefault=0\r\nLive=1\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(trDir, "Nioh3Training.ini"),
                "[Practice]\r\n; infinite Ki\r\nPlayerInfiniteKi=0\r\nBossHotkeys=1\r\n[Summon]\r\nTokoyamiLog=0\r\nSummonDistance=300\r\n"
                + "[StyleMeter]\r\nStyleMeter=0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(smDir, "manifest.ini"),
                "[Mod]\r\nName=StyleMeter\r\nDll=Nioh3StyleMeter.dll\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Turn on\r\nSection=StyleMeter\r\nKey=StyleMeter\r\nDefault=0\r\n", new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(tpDir, "manifest.ini"),
                "[Mod]\r\nName=ThirdPartyThing\r\nDll=ThirdPartyThing.dll\r\n"
                + "[Row]\r\nType=toggle\r\nLabel=Thing on\r\nSection=Thing\r\nKey=On\r\nDefault=0\r\n", new UTF8Encoding(false));

            var prevRunning = LiveBridge.GameRunningOverride;
            try {
                LiveBridge.GameRunningOverride = () => false;
                var store = new SettingsStore(dir);
                Func<string, SettingItem> item = id => store.Categories.SelectMany(c => c.Items).FirstOrDefault(i => i.Id == id);
                foreach (string id in new[] { "General.AiClock120", "Patches.OBJN", "ExtraPerf.ParticleVisibility", "ExtraPerf.ParticleSize",
                                              "ExtraPerf.ParticleLive", "Debug.AssetLog" })
                    Check(() => item("Nioh3EngineFix:" + id) != null, "B5 M4: Settings shows " + id + " (missing from the old Forge catalog)");
                var pam = item("Nioh3EngineFix:ExtraPerf.ParticleAmount");
                Check(() => pam != null && string.Join("|", pam.Choices.Select(c => c.Raw).ToArray()) == "100|75|50|25|10",
                    "B5 M4: ParticleAmount offers the game's 100|75|50|25|10");

                // M2: Reset writes the shipped values, and PoolConsolidate has no "-1 auto" (GH #269)
                var e1 = item("Nioh3EngineFix:Patches.E1");
                var esm1 = item("Nioh3EngineFix:Patches.ESM1");
                var pool = item("Nioh3EngineFix:Patches.PoolConsolidate");
                var barriers = item("Nioh3EngineFix:GpuOpt.Barriers");
                Check(() => e1 != null && e1.DefaultValue == "0" && esm1 != null && esm1.DefaultValue == "0",
                    "B5 M2: E1 / ESM1 reset to the shipped 0");
                Check(() => pool != null && pool.DefaultValue == "0" && pool.Kind == SettingKind.Toggle,  // choices 0|1 = an on/off switch
                    "B5 M2: PoolConsolidate defaults to 0 with choices 0|1 (GH #269)");
                Check(() => barriers != null && barriers.DefaultValue == "0",
                    "B5 M2: Barriers resets to 0, what the PerfDefaultV migration leaves after the first boot");
                File.WriteAllText(efIni, File.ReadAllText(efIni).Replace("E1 = 0", "E1 = 1"), new UTF8Encoding(false));
                store.ResetItem(e1);
                Check(() => IniFile.Read(efIni)["Patches"]["E1"] == "0", "B5 M2: Reset of E1 writes 0 to the ini");
                var patchesCat = store.Categories.First(c => c.Items.Contains(e1));
                store.ResetCategory(patchesCat);
                Check(() => IniFile.Read(efIni)["Patches"]["E1"] == "0" && IniFile.Read(efIni)["Patches"]["ESM1"] == "0",
                    "B5 M2: Reset section keeps E1 / ESM1 off");

                // M27: the Pass 5 ExtraPerf rows are live and signal the engine
                foreach (string k in new[] { "RenderDistance", "ParticleAmount", "ParticleVisibility", "ParticleSize" }) {
                    var it = item("Nioh3EngineFix:ExtraPerf." + k);
                    Check(() => it != null && it.Apply == ApplyMode.Live && it.NeedsEngineSignal,
                        "B5 M27: ExtraPerf." + k + " is live and signals the engine");
                }
                Check(() => item("Nioh3EngineFix:ExtraPerf.RenderDistance").Help.IndexOf("restart", StringComparison.OrdinalIgnoreCase) < 0,
                    "B5 M27: the live RenderDistance row no longer says restart");
                Check(() => item("Nioh3EngineFix:ExtraPerf.ParticleLive").Apply == ApplyMode.NextLaunch,
                    "B5 M27: ParticleLive (a boot hook) stays next launch");
                string trig = Path.Combine(efDir, LiveBridge.ReloadTriggerFile);
                if (File.Exists(trig)) File.Delete(trig);
                LiveBridge.GameRunningOverride = () => true;
                var rdOut = store.SetValue(item("Nioh3EngineFix:ExtraPerf.RenderDistance"), "0.80");
                Check(() => rdOut.AppliedLive && File.Exists(trig), "B5 M27: a RenderDistance edit while the game runs writes the reload trigger");
                LiveBridge.GameRunningOverride = () => false;

                // M5: Training's own sections show although manifests point at Nioh3Training.ini; manifest keys are not repeated
                var trainCats = store.Categories.Where(c => c.Group == "Training").ToList();
                Check(() => trainCats.Any(c => c.Id == "Training:Practice") && trainCats.Any(c => c.Id == "Training:Summon"),
                    "B5 M5: Training settings categories show with Training-hosted manifests installed");
                Check(() => !trainCats.SelectMany(c => c.Items).Any(i => i.Section == "StyleMeter" && i.Key == "StyleMeter")
                    && store.Categories.SelectMany(c => c.Items).Count(i => i.Section == "StyleMeter" && i.Key == "StyleMeter") == 1,
                    "B5 M5: a key a manifest row shows is not repeated in the Training categories");

                // Truthful "Applies live" labels
                var trItems = trainCats.SelectMany(c => c.Items).ToList();
                var pik = trItems.FirstOrDefault(i => i.Key == "PlayerInfiniteKi");
                var hot = trItems.FirstOrDefault(i => i.Key == "BossHotkeys");
                var sumd = trItems.FirstOrDefault(i => i.Key == "SummonDistance");
                Check(() => pik != null && pik.Apply == ApplyMode.Live && hot != null && hot.Apply == ApplyMode.NextLaunch
                    && sumd != null && sumd.Apply == ApplyMode.NextLaunch && sumd.ApplyNote == "Applies on next launch",
                    "B5 labels: only Training keys the game re-reads (polled [Practice]) say live");
                var smRow = item("Manifest:StyleMeter:StyleMeter.StyleMeter");
                var tpRow = item("Manifest:ThirdPartyThing:Thing.On");
                Check(() => smRow != null && smRow.Apply == ApplyMode.Live && smRow.ApplyNote.StartsWith("Applies live", StringComparison.Ordinal),
                    "B5 labels: Style Meter's manifest rows (polled) stay live");
                Check(() => tpRow != null && tpRow.Apply == ApplyMode.NextLaunch && tpRow.ApplyNote == "Applies on next launch",
                    "B5 labels: a third-party manifest row is not labelled live");
                var filt = item("Look:Look.Filter");
                Check(() => filt != null && filt.Apply == ApplyMode.NextLaunch && filt.ApplyNote == "Applies live only if a filter was on at launch; turn on \"Arm live color filter at boot\" to make it always live. Otherwise next launch" && !filt.NeedsEngineSignal
                    && filt.IniPath.EndsWith("Nioh3ColorFilters.ini", StringComparison.OrdinalIgnoreCase) && filt.Value == "0",
                    "B5 labels: color filter rows say when they are live while [Look] Live=0; they write Color Filters' own ini (audit #7)");
                var outfit = item("Outfits:Outfits.AnyArmor");
                Check(() => outfit != null && outfit.Kind == SettingKind.Toggle && outfit.Value == "0" && outfit.Apply == ApplyMode.Live && outfit.ApplyNote == "Applies live (~0.5 s)"
                    && outfit.IniPath.EndsWith("Nioh3Outfits.ini", StringComparison.OrdinalIgnoreCase),
                    "Outfits, show on any armor: the same switch as on the game's Outfits tab, in the mod's own ini");
                var rcRow = item("Nioh3EngineFix:Patches.RC");
                Check(() => rcRow != null && rcRow.IniPath.EndsWith("Nioh3Streaming.ini", StringComparison.OrdinalIgnoreCase) && !rcRow.NeedsEngineSignal
                    && rcRow.Label == "Small files are read only once",
                    "audit #1: Streaming's rows (catalog owner) write Nioh3Streaming.ini, keep their label, need no EngineFix signal");
                var kgRow = item("Nioh3BossRush:Rematch.KeepGearInArenas");
                Check(() => kgRow != null && kgRow.IniPath.EndsWith("Nioh3Trips.ini", StringComparison.OrdinalIgnoreCase) && !kgRow.NeedsEngineSignal
                    && kgRow.Label == "Keep my items and gear in arenas",
                    "Keep gear in arenas: shown with One boss, written to the Trips tool's own Nioh3Trips.ini");
                var ssRow = item("Nioh3EngineFix:ShaderSwap.Enabled");
                Check(() => ssRow != null && ssRow.IniPath.EndsWith("Nioh3FpsShaders.ini", StringComparison.OrdinalIgnoreCase) && !ssRow.NeedsEngineSignal
                    && ssRow.Label == "Enable custom shader swap",
                    "the Shader Optimizer's rows write Nioh3FpsShaders.ini, keep their label, need no EngineFix signal");
                Directory.CreateDirectory(Path.GetDirectoryName(filt.IniPath));
                File.WriteAllText(filt.IniPath, "[Look]\r\nLive = 1\r\n", new UTF8Encoding(false));
                store.Reload();
                Check(() => item("Look:Look.Filter").Apply == ApplyMode.Live, "B5 labels: color filter rows are live with [Look] Live=1");
                var lib0 = new Library(dir);
                var kb = new KeybindStore(dir);
                kb.Reload(lib0, store);
                var menuKey = kb.Entries.FirstOrDefault(e => e.Id == "Menu:Menu.Key");
                Check(() => menuKey == null || !menuKey.NeedsEngineSignal, "B5 labels: the menu key is not claimed applied live (read once at startup)");

                // M13: Particle Reducer on XPRT; ParticleAmount follows, and a reducing ParticleAmount counts as on
                var lib = new Library(dir);
                var pr = lib.Read().FirstOrDefault(m => m.Name == "Feature/EngineFix/ParticleAmount");
                Check(() => pr != null && pr.Enabled, "B5 M13: Particle Reducer reads on while the legacy ParticleAmount reduces (XPRT 0, PAM 50)");
                Check(() => !lib.Toggle(pr), "B5 M13: Particle Reducer off");
                var ef = IniFile.Read(efIni)["ExtraPerf"];
                Check(() => ef["XPRT"] == "0" && ef["ParticleAmount"] == "100", "B5 M13: off writes XPRT 0 and ParticleAmount 100 (really off)");
                pr = lib.Read().First(m => m.Name == "Feature/EngineFix/ParticleAmount");
                Check(() => lib.Toggle(pr), "B5 M13: Particle Reducer on");
                ef = IniFile.Read(efIni)["ExtraPerf"];
                Check(() => ef["XPRT"] == "2" && ef["ParticleAmount"] == "50", "B5 M13: on writes XPRT 2 and ParticleAmount 50");
                string repoManifest = FindRepoFile(Path.Combine("mod", "Nioh3EngineFix", "manifest.ini"));
                if (repoManifest != null) {
                    string mf = File.ReadAllText(repoManifest);
                    int at = mf.IndexOf("Id=ParticleAmount", StringComparison.Ordinal);
                    string block = at >= 0 ? mf.Substring(at, Math.Min(400, mf.Length - at)) : "";
                    Check(() => block.Contains("Key=XPRT") && block.Contains("OnValue=2") && block.Contains("OffValue=0"),
                        "B5 M13: the shipped EngineFix manifest points Particle Reducer at XPRT");
                }

                // M14: toggles act on the file, not on the list Forge read earlier
                var hud = lib.Read().First(m => m.Name == "Feature/EngineFix/HideGameHud");
                Check(() => !hud.Enabled, "B5 M14: Clean HUD starts off");
                IniFile.WriteAtomic(dir, efIni, new[] { new IniEdit { Section = "Menu", Key = "HideGameHud", Value = "1" } }); // the game turns it on
                Check(() => lib.Toggle(hud) && IniFile.Read(efIni)["Menu"]["HideGameHud"] == "1",
                    "B5 M14: a click on a stale Off row (already on in the file) leaves it on, not off");
                var hudStale = new Mod { Name = hud.Name, IsFeature = true, Enabled = false, FeatureIniPath = hud.FeatureIniPath,
                    FeatureSection = "Menu", FeatureKey = "HideGameHud", FeatureOnValue = "1", FeatureOffValue = "0" };
                lib.TogglePack(new[] { hudStale }, true);
                Check(() => IniFile.Read(efIni)["Menu"]["HideGameHud"] == "1", "B5 M14: a pack switch On with a stale cache keeps it on");
                var trMod = lib.Read().First(m => m.IsModule && m.ModuleKey == "Training");
                Check(() => trMod.Enabled, "B5 M14: Training module starts on");
                File.WriteAllText(Path.Combine(dir, Library.EngineIni), "[Mods]\r\nTraining=0\r\n", new UTF8Encoding(false)); // off in game
                Check(() => !lib.Toggle(trMod) && lib.Read().First(m => m.IsModule && m.ModuleKey == "Training").Enabled == false,
                    "B5 M14: a click on a stale On module (already off in [Mods]) leaves it off");
                var trNow = lib.Read().First(m => m.IsModule && m.ModuleKey == "Training");
                Check(() => lib.Toggle(trNow) && lib.Read().First(m => m.IsModule && m.ModuleKey == "Training").Enabled,
                    "B5 M14: a fresh click still flips the module");

                LiveBridge.GameRunningOverride = () => false;
                AtWindow("b5-focus", temp, dir);
            } finally {
                LiveBridge.GameRunningOverride = prevRunning;
            }
        }

        // Settings that left Engine Fix's ini for their own module's: every reader and writer follows the catalog's owner.
        static void SplitModuleTests(string temp) {
            string dir = Path.Combine(temp, "split-modules");
            Action<string, string> file = (rel, text) => {
                string p = Path.Combine(dir, ForgePath.Native(rel));
                Directory.CreateDirectory(Path.GetDirectoryName(p));
                File.WriteAllText(p, text, new UTF8Encoding(false));
            };
            file("Nioh3.exe", "MZ");
            file("Nioh3Engine.asi", "ENGINE-ASI");
            foreach (string n in new[] { "EngineFix", "Streaming", "FramePacing", "Diagnostics", "FpsShaders", "Outfits", "Training", "CamKi", "BossRush" }) {
                var m = ModCatalog.ShippedFind(n);
                file(m.Dir + "/" + m.Dll, "DLL " + n);
                file(m.Dir + "/manifest.ini", "[Mod]\r\nName=" + n + "\r\nDll=" + m.Dll + "\r\n");
            }
            const string ef = "Performance/EngineFix/Nioh3EngineFix.ini", st = "Performance/Streaming/Nioh3Streaming.ini";
            Func<string, string, string, string> disk = (path, sec, key) => {
                Dictionary<string, string> keys; string v;
                return IniFile.Read(Path.Combine(dir, ForgePath.Native(path))).TryGetValue(sec, out keys) && keys.TryGetValue(key, out v) ? v : null;
            };
            LiveBridge.GameRunningOverride = () => false;
            try {
                var lib = new Library(dir);
                var store = new SettingsStore(dir);
                Func<string, SettingItem> row = id => store.Categories.SelectMany(c => c.Items).First(i => i.Id == id);

                var rc = row("Nioh3EngineFix:Patches.RC");
                string other = rc.DefaultValue == "0" ? "1" : "0";
                store.SetValue(rc, other);
                var snap = ProfileStore.SnapshotCurrent("Split", lib, store);
                Check(() => snap.Settings.Any(s => s.ModBase == "Nioh3Streaming" && s.Key == "RC" && s.Value == other) && !snap.Settings.Any(s => s.ModBase == "Nioh3EngineFix" && s.Key == "RC"),
                    "a saved profile names the module that owns a setting");
                file(st, "");
                var old = new ModProfile { Name = "Old" };  // saved before the split
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "Patches", Key = "RC", Value = other });
                old.Settings.Add(new ProfileIniSetting { ModBase = "Nioh3EngineFix", Section = "General", Key = "AiStepTime", Value = "7" });
                ProfileStore.Apply(old, lib, store);
                Check(() => disk(st, "Patches", "RC") == other && disk(ef, "Patches", "RC") == null && disk("Performance/FramePacing/Nioh3FramePacing.ini", "General", "AiStepTime") == "7",
                    "an older profile's setting is written to the module that owns it now, also a key without a row");

                var page = store.Categories.First(c => c.Items.Any(i => i.Id == rc.Id));
                store.ResetCategory(page);
                Check(() => disk(st, "Patches", "RC") == rc.DefaultValue && disk(ef, "Patches", "RC") == null, "resetting a page writes each row to its own module's ini");

                var mods = lib.Read();
                foreach (string n in new[] { "Streaming", "FramePacing", "Diagnostics", "FpsShaders" }) {
                    var opens = ModFacts.SettingsOf(store, mods.First(m => m.ModuleKey == n));
                    string id = opens == null ? null : opens.Id;
                    Check(() => id != null && store.Categories.First(c => c.Id == id).Items.Any(i => i.IniPath.EndsWith("Nioh3" + n + ".ini", StringComparison.OrdinalIgnoreCase)),
                        n + "'s card opens the page that has its settings (" + id + ")");
                }
                Check(() => ModFacts.SettingsOf(store, mods.First(m => m.ModuleKey == "Outfits")).Id == "Outfits:Outfits", "Outfits' card opens the page with its one switch");

                var folders = ForgeFolders.Resolve(dir, Path.Combine(temp, "split-ui.txt"));
                Check(() => new[] { "Streaming", "FramePacing", "Diagnostics", "FpsShaders" }.All(n => folders.Count(l => l.Path != null && ForgePath.Same(l.Path, Path.Combine(dir, "Performance", n)) && l.Exists) == 1), "every performance module's folder is listed");

                file(ef, "[Patches]\r\n; a comment\r\nE1 = 1\r\n[Report]\r\nInstallId = 0123456789abcdef0123456789abcdef\r\n");
                file("Mods/Other/Nioh3Other.ini", "[Theirs]\r\nSecret = 1\r\n");
                file("Nioh3Fix.ini", "[Theirs]\r\nSecret = 2\r\n");
                string inis = DiagnosticsBundle.OwnInisActive(dir);
                Check(() => inis.StartsWith("-- ", StringComparison.Ordinal) && inis.IndexOf("Nioh3EngineFix.ini", StringComparison.Ordinal) < inis.IndexOf("Nioh3Streaming.ini", StringComparison.Ordinal)
                    && inis.Contains("AiStepTime") && !inis.Contains("a comment") && !inis.Contains("0123456789abcdef") && !inis.Contains("Secret"),
                    "the emergency report has the settings of all our modules, no secrets, and none of another author's");

                // the mod menu with an ini of its own: a catalog that says so is all it takes
                string json;
                using (var s = typeof(SettingsStore).Assembly.GetManifestResourceStream("Shrine.catalog.json"))
                using (var r = new StreamReader(s, Encoding.UTF8)) json = r.ReadToEnd();
                var ser = new System.Web.Script.Serialization.JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 };
                var cat = (Dictionary<string, object>)ser.DeserializeObject(json);
                var efCat = (Dictionary<string, object>)cat["Nioh3EngineFix"];
                foreach (Dictionary<string, object> r in (object[])efCat["settings"])
                    if ((string)r["section"] == "Overlay" || ((string)r["section"] == "Menu" && (string)r["key"] != "FrameGenToggle" && (string)r["key"] != "PauseHintFlags")) r["owner"] = "Menu";
                ((Dictionary<string, object>)efCat["ownerIniOnly"])["Menu"] = new object[] { "Update.LaunchModForge" };
                file("Common/catalog.json", ser.Serialize(cat));
                file(ef, "[Menu]\r\nKey = F7\r\nFrameGenToggle = 120\r\n[Overlay]\r\nFpsCounter = 0\r\n[Update]\r\nLaunchModForge = 0\r\n");
                store.Reload();
                string menuIni = store.IniOf("Nioh3EngineFix", "Menu", "Key");
                string menuRel = EngineLayout.Rel(dir, menuIni);
                Directory.CreateDirectory(Path.GetDirectoryName(menuIni));
                File.WriteAllText(Path.ChangeExtension(menuIni, ".dll"), "MENU");
                Check(() => Path.GetFileName(menuIni) == "Nioh3Menu.ini" && row("Nioh3EngineFix:Overlay.FpsCounter").IniPath == menuIni
                    && row("Nioh3EngineFix:Overlay.FpsCounter").Value != "0", "the menu's rows are in Nioh3Menu.ini; an old value in Engine Fix's ini is not shown");
                Check(() => EngineLayout.Rel(dir, store.IniOf("Nioh3EngineFix", "Menu", "PauseHintFlags")).Replace('\\', '/') == "Mods/Tools/GameState/Nioh3GameState.ini",
                    "PauseHintFlags is in the GameState tool's own ini");
                var kb = new KeybindStore(dir);
                kb.Reload(lib, store);
                Func<string, KeybindEntry> key = k => kb.Entries.First(e => e.Id == "Menu:Menu." + k);
                Check(() => key("Key").IniPath == menuIni && key("Key").RawValue == "F10" && key("Key").IsModEnabled && key("HoldButton").IniPath == menuIni && key("KeyTripleTap").IniPath == menuIni
                    && kb.Entries.All(e => e.Key != "FrameGenToggle"), "hotkeys follow the menu to its ini; FrameGenToggle is no key");
                kb.RebindKeyboard(key("Key"), 0x77, false, false, false);
                ProfileStore.Apply(ProfileStore.GetBuiltInProfiles().First(p => p.Id == "builtin:handheld60"), lib, store);
                LaunchGuard.SetGameLaunchSetting(dir, true);
                Check(() => disk(menuRel, "Menu", "Key") == "F8" && disk(menuRel, "Overlay", "FrameTime") == "1" && disk(menuRel, "Update", "LaunchModForge") == "1"
                    && disk(ef, "Menu", "Key") == "F7" && disk(ef, "Overlay", "FpsCounter") == "0" && disk(ef, "Update", "LaunchModForge") == "0" && disk(ef, "ExtraPerf", "Preset") == "8"
                    && LaunchGuard.ReadGameLaunchSetting(dir, false), "hotkeys, profiles and the launch switch write Nioh3Menu.ini, and Engine Fix's keys stay in its own");
                LiveBridge.GameRunningOverride = () => true;
                var live = store.Categories.SelectMany(c => c.Items).First(i => i.Section == "Overlay" && i.Apply == ApplyMode.Live && i.Kind == SettingKind.Toggle);
                store.SetValue(live, live.Value == "0" ? "1" : "0");
                Check(() => File.Exists(Path.Combine(Path.GetDirectoryName(menuIni), LiveBridge.ReloadTriggerFile)) && !File.Exists(Path.Combine(dir, "Performance", "EngineFix", LiveBridge.ReloadTriggerFile)),
                    "a live menu setting puts the reload signal beside Nioh3Menu.ini");
            } finally { LiveBridge.GameRunningOverride = null; }
        }
    }
}
