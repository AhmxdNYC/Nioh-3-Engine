using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // Report #304: mod dependencies. A mod declares the mods it needs with Requires= in its manifest.ini (the one source of
    // truth, also read by the loader and the in-game Mods page: mod/shared/n3manifest.h + n3requires.h). Built-in modules that
    // ship no manifest.ini are listed in BuiltInRequires (same list as n3requires.h; mod/n3engine/tests/test_mod_requires.py keeps them equal).
    //
    // Rules, the same for every way a mod changes state (one switch, a pack switch, Enable/Disable all, profiles, Fix buttons):
    //   - turning a mod ON turns on what it needs (and what that needs);
    //   - turning a needed mod OFF turns off the mods that need it. The single and pack switches ask first and list them;
    //   - applying a saved profile/preset sets every mod as saved, then turns on whatever an enabled mod still needs.
    // A mod is never left on while a mod it needs is off, so it can no longer silently do nothing (Style Meter vs Training).
    public static class ModDeps {
        public static readonly Dictionary<string, string[]> BuiltInRequires = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase) {
            // Empty since 2.0.28: Enemy AI and Boss Insert work with Training off and ship their own manifest.ini.
        };

        // Mod combos: optional bonuses two mods give when both are on (not a need: that is Requires=). A mod declares one with
        // Combo=Partner|text in its manifest.ini (mod/shared/n3manifest.h, the same parse as the loader and the in-game menu).
        // Built-in modules without a manifest.ini: this list (same list as mod/shared/n3combo_calc.h Builtin() and
        // linux/shrine_lib.py BUILTIN_COMBOS; mod/n3engine/tests/test_mod_combos.py keeps them equal).
        // Boss Rematch + Training: Boss Rematch's Training trip rows and Return-gate jumps to Training's tab, only while both are on.
        public static readonly ComboDef[] BuiltInCombos = {
            // 2.0.28: Boss Rematch ships a manifest.ini (Combo=Training there); no built-in combo left
        };
        public const int MaxCombos = 4, MaxComboText = 64;

        // "BossRematch|style rank on the clear card" -> (BossRematch, text); null = not a valid combo (the line is dropped).
        public static ComboDef ParseCombo(string mod, string value) {
            if (value == null) return null;
            int bar = value.IndexOf('|');
            if (bar < 0) return null;
            string partner = value.Substring(0, bar).Trim(), text = value.Substring(bar + 1).Trim();
            if (!ValidKey(partner) || text.Length == 0 || text.Length > MaxComboText) return null;
            foreach (char c in text) if (c < ' ' || c > '~' || c == '|') return null;  // plain ASCII: the in-game font draws nothing else
            if (string.Equals(partner, mod, StringComparison.OrdinalIgnoreCase)) return null;
            return new ComboDef(mod, partner, text);
        }

        // A manifest.ini is the truth when there is one (even when it lists none); otherwise the built-in list.
        public static ComboDef[] CombosFor(string key, bool hasManifest, IEnumerable<ComboDef> manifestCombos) {
            if (hasManifest) return (manifestCombos ?? new ComboDef[0]).Where(c => c != null).Take(MaxCombos).ToArray();
            return BuiltInCombos.Where(c => string.Equals(c.Mod, key ?? "", StringComparison.OrdinalIgnoreCase)).ToArray();
        }

        static bool ValidKey(string k) {
            if (string.IsNullOrEmpty(k) || k.Length > 32) return false;
            foreach (char c in k)
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
            return true;
        }

        // "Training, BossRematch" -> [Training, BossRematch]; bad names are dropped (the loader rejects that manifest).
        public static List<string> ParseRequires(string value) {
            var list = new List<string>();
            if (string.IsNullOrWhiteSpace(value)) return list;
            foreach (string raw in value.Split(',')) {
                string k = raw.Trim();
                if (ValidKey(k) && !list.Contains(k, StringComparer.OrdinalIgnoreCase)) list.Add(k);
                if (list.Count >= 8) break;
            }
            return list;
        }

        // A manifest.ini is the truth when there is one (even when it lists nothing); otherwise the built-in list.
        public static string[] RequiresFor(string key, bool hasManifest, IEnumerable<string> manifestRequires) {
            string[] b;
            var list = hasManifest ? (manifestRequires ?? new string[0]).ToList()
                     : (BuiltInRequires.TryGetValue(key ?? "", out b) ? b.ToList() : new List<string>());
            list.RemoveAll(r => string.Equals(r, key, StringComparison.OrdinalIgnoreCase));
            return list.ToArray();
        }

        static bool Has(IEnumerable<string> v, string s) { return v.Any(x => string.Equals(x, s, StringComparison.OrdinalIgnoreCase)); }
        static string[] NeedsOf(IDictionary<string, string[]> t, string key) {
            string[] n;
            return key != null && t.TryGetValue(key, out n) && n != null ? n : new string[0];
        }

        public static Dictionary<string, string[]> Table(IEnumerable<Mod> mods) {
            var t = new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in mods ?? new Mod[0])
                if (m != null && m.IsModule && m.Requires != null && m.Requires.Length > 0 && !t.ContainsKey(m.ModuleKey)) t[m.ModuleKey] = m.Requires;
            return t;
        }

        // Turning `key` on: what it needs (transitively) that is not on yet, nearest first.
        public static List<string> ToTurnOn(IDictionary<string, string[]> t, string key, ICollection<string> on) {
            var outList = new List<string>();
            var todo = new List<string> { key };
            var seen = new List<string> { key };
            for (int i = 0; i < todo.Count && i < 64; i++)
                foreach (string r in NeedsOf(t, todo[i])) {
                    if (Has(seen, r)) continue;
                    seen.Add(r);
                    todo.Add(r);
                    if (!Has(on, r)) outList.Add(r);
                }
            return outList;
        }

        // Turning `key` off: the mods in `on` that need it, directly or through another mod in `on`.
        public static List<string> ToTurnOff(IDictionary<string, string[]> t, string key, ICollection<string> on) {
            var outList = new List<string>();
            var todo = new List<string> { key };
            for (int i = 0; i < todo.Count && i < 64; i++)
                foreach (string m in on) {
                    if (string.Equals(m, key, StringComparison.OrdinalIgnoreCase) || Has(outList, m)) continue;
                    if (Has(NeedsOf(t, m), todo[i])) { outList.Add(m); todo.Add(m); }
                }
            return outList;
        }

        // Every mod in `on` that needs a key missing from `on`: (mod, missing key), in `on` order.
        public static List<KeyValuePair<string, string>> Unmet(IDictionary<string, string[]> t, ICollection<string> on) {
            var outList = new List<KeyValuePair<string, string>>();
            foreach (string m in on)
                foreach (string r in NeedsOf(t, m))
                    if (!Has(on, r)) outList.Add(new KeyValuePair<string, string>(m, r));
            return outList;
        }

        // Enabled modules whose requirement is off or not installed (health check, mod row pill).
        public sealed class UnmetItem {
            public Mod Mod;
            public string NeedKey;
            public Mod Need;  // null = not installed
        }
        public static List<UnmetItem> UnmetIn(IEnumerable<Mod> mods) {
            var modules = (mods ?? new Mod[0]).Where(m => m != null && m.IsModule).ToList();
            var byKey = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in modules) if (!byKey.ContainsKey(m.ModuleKey)) byKey[m.ModuleKey] = m;
            var on = modules.Where(m => m.Enabled).Select(m => m.ModuleKey).ToList();
            var items = new List<UnmetItem>();
            foreach (var kv in Unmet(Table(modules), on)) {
                Mod need;
                byKey.TryGetValue(kv.Value, out need);
                items.Add(new UnmetItem { Mod = byKey[kv.Key], NeedKey = kv.Value, Need = need });
            }
            return items;
        }

        public static string Shown(Mod m, string key) {
            if (m != null && !string.IsNullOrEmpty(m.DisplayName)) return m.DisplayName;
            return Library.BuiltInModuleName(key) ?? key;
        }
    }

    public sealed class ComboDef {
        public readonly string Mod, Partner, Text;
        public ComboDef(string mod, string partner, string text) { Mod = mod; Partner = partner; Text = text; }
    }

    // The combo lines one mod's row shows (n3combo_calc.h, same rule in game and on Linux): every combo it declares and every
    // combo that names it, each with the other mod. Other mod not installed: hidden; installed but off: dim; on: lit.
    public static class ModCombos {
        public enum State { Hidden = 0, Dim = 1, Lit = 2 }
        public sealed class Line {
            public string OtherKey, OtherName, Text;
            public State State;
            public string Shown { get { return Format(OtherName, Text, State); } }
        }
        public static State StateOf(bool otherInstalled, bool otherOn) { return !otherInstalled ? State.Hidden : otherOn ? State.Lit : State.Dim; }
        public static string Format(string other, string text, State s) {
            if (s == State.Hidden) return "";
            return "With " + other + ": " + text + (s == State.Dim ? " (turn on " + other + ")" : "");
        }
        public static List<Line> LinesFor(Mod m, IEnumerable<Mod> mods) {
            var lines = new List<Line>();
            if (m == null || !m.IsModule) return lines;
            var modules = (mods ?? new Mod[0]).Where(x => x != null && x.IsModule && !x.IsFeature).ToList();
            var byKey = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            foreach (var x in modules) if (!byKey.ContainsKey(x.ModuleKey)) byKey[x.ModuleKey] = x;
            foreach (var x in modules.Where(x => byKey[x.ModuleKey] == x))  // table order: each module's declared combos
                foreach (var c in x.Combos ?? new ComboDef[0]) {
                    string other = string.Equals(c.Mod, m.ModuleKey, StringComparison.OrdinalIgnoreCase) ? c.Partner
                                 : string.Equals(c.Partner, m.ModuleKey, StringComparison.OrdinalIgnoreCase) ? c.Mod : null;
                    if (other == null) continue;
                    Mod om;
                    byKey.TryGetValue(other, out om);
                    var st = StateOf(om != null && !om.Conflict, om != null && om.Enabled);
                    if (st == State.Hidden) continue;
                    lines.Add(new Line { OtherKey = other, OtherName = ModDeps.Shown(om, other), Text = c.Text, State = st });
                }
            return lines;
        }
    }

    public sealed partial class Library {
        // Extra mods the last Toggle / TogglePack turned on or off because of Requires= ("Training on (Style Meter needs it)").
        public List<string> LastDepChanges = new List<string>();

        // Set one module's [Mods] key as given (no Requires rules). Returns true when the saved state changed.
        bool SetModuleRaw(string key, bool on) {
            bool cur;
            var info = ModCatalog.Find(key);
            if (!ReadEngineIniMods().TryGetValue(key, out cur)) cur = info == null || info.DefaultOn;
            WriteEngineIniMod(key, on);  // 2.0.28: Training's switch no longer moves any other mod (rule 13)
            return cur != on;
        }

        List<Mod> Modules() { return Read().Where(m => m.IsModule && !m.Conflict).ToList(); }

        // After `key` was set: turn on what it needs, or turn off what needs it. Returns a line per extra change.
        public List<string> ApplyRequires(string key, bool on) {
            var notes = new List<string>();
            var mods = Modules();
            var byKey = new Dictionary<string, Mod>(StringComparer.OrdinalIgnoreCase);
            foreach (var m in mods) if (!byKey.ContainsKey(m.ModuleKey)) byKey[m.ModuleKey] = m;
            var t = ModDeps.Table(mods);
            var enabled = mods.Where(m => m.Enabled).Select(m => m.ModuleKey).ToList();
            Mod self;
            byKey.TryGetValue(key, out self);
            string selfName = ModDeps.Shown(self, key);
            if (on) {
                foreach (string r in ModDeps.ToTurnOn(t, key, enabled)) {
                    Mod need;
                    if (byKey.TryGetValue(r, out need)) {
                        SetModuleRaw(r, true);
                        notes.Add(ModDeps.Shown(need, r) + " turned on (" + selfName + " needs it)");
                    } else {
                        notes.Add(selfName + " needs " + (BuiltInModuleName(r) ?? r) + ", which is not installed");
                    }
                }
            } else {
                foreach (string d in ModDeps.ToTurnOff(t, key, enabled)) {
                    SetModuleRaw(d, false);
                    Mod dep;
                    byKey.TryGetValue(d, out dep);
                    notes.Add(ModDeps.Shown(dep, d) + " turned off (it needs " + selfName + ")");
                }
            }
            return notes;
        }

        // The enabled modules that would go off with these (the switch asks before it does that). Members of
        // `turningOff` itself are left out: the player is already turning those off.
        public List<Mod> DependentsTurnedOffBy(IEnumerable<Mod> turningOff) {
            var mods = Modules();
            var t = ModDeps.Table(mods);
            var enabled = mods.Where(m => m.Enabled).Select(m => m.ModuleKey).ToList();
            var leaving = (turningOff ?? new Mod[0]).Where(m => m != null && m.IsModule).Select(m => m.ModuleKey).ToList();
            var outKeys = new List<string>();
            foreach (string k in leaving)
                foreach (string d in ModDeps.ToTurnOff(t, k, enabled))
                    if (!leaving.Contains(d, StringComparer.OrdinalIgnoreCase) && !outKeys.Contains(d, StringComparer.OrdinalIgnoreCase)) outKeys.Add(d);
            return outKeys.Select(k => mods.First(m => m.ModuleKey.Equals(k, StringComparison.OrdinalIgnoreCase))).ToList();
        }

        // Set a mod to a given state without the Requires rules (bulk paths call FixUnmetRequires after). True = changed.
        public bool SetEnabled(Mod mod, bool on) {
            if (mod == null || mod.Conflict) return false;
            if (mod.IsModule) return SetModuleRaw(mod.ModuleKey, on);
            if (mod.Enabled == on) return false;
            Toggle(mod);
            return true;
        }

        // Turn on whatever an enabled module still needs ("on wins": a profile or preset that has Style Meter on means the
        // player wants it to work). Repeats until settled. Returns a line per change.
        public List<string> FixUnmetRequires() {
            var notes = new List<string>();
            for (int pass = 0; pass < 8; pass++) {
                bool any = false;
                foreach (var u in ModDeps.UnmetIn(Modules())) {
                    if (u.Need == null || u.Need.Enabled) continue;
                    if (SetModuleRaw(u.NeedKey, true)) {
                        any = true;
                        notes.Add(ModDeps.Shown(u.Need, u.NeedKey) + " turned on (" + ModDeps.Shown(u.Mod, u.Mod.ModuleKey) + " needs it)");
                    }
                }
                if (!any) break;
            }
            return notes;
        }
    }
}
