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
            { "EnemyAI", new[] { "Training" } },
            { "DarkRealm", new[] { "Training" } },
            { "BossInsert", new[] { "Training" } },
        };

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

    public sealed partial class Library {
        // Extra mods the last Toggle / TogglePack turned on or off because of Requires= ("Training on (Style Meter needs it)").
        public List<string> LastDepChanges = new List<string>();

        // Set one module's [Mods] key as given (no Requires rules). Returns true when the saved state changed.
        bool SetModuleRaw(string key, bool on) {
            bool cur;
            if (!ReadEngineIniMods().TryGetValue(key, out cur)) cur = true;
            WriteEngineIniMod(key, on);
            if (key.Equals("Training", StringComparison.OrdinalIgnoreCase))
                SyncTrainingInternalHelpers(on);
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
