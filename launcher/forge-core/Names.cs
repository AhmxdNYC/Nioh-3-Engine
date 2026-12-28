using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class Names {
        public const string FileName = "shrine-names.json";
        public string FilePath;
        readonly Dictionary<string, string> map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

        public Names(string gameFolder) {
            if (!string.IsNullOrEmpty(gameFolder)) Bind(gameFolder);
        }

        public void Bind(string gameFolder) {
            if (string.IsNullOrEmpty(gameFolder)) throw new IOException("Choose the game folder first.");
            FilePath = EngineLayout.At(gameFolder, FileName);
            map.Clear();
            if (!File.Exists(FilePath) || IsLink(FilePath)) return;
            try { Parse(File.ReadAllText(FilePath, Encoding.UTF8)); }
            catch (IOException) { }
            catch (FormatException) { }
        }

        // Search bar (human #197566): true when the query is empty, or every word of it is found (case-insensitive) in the
        // real file name, manifest DisplayName (for Layout-2 modules), or the nickname the user gave the mod.
        public bool Matches(string file, string query) {
            return Matches(file, query, null);
        }

        public bool Matches(string file, string query, string fallback) { return Matches(file, query, fallback, null); }

        // more: other words the player may look for it with, such as the name of its pack.
        public bool Matches(string file, string query, string fallback, string more) {
            if (string.IsNullOrWhiteSpace(query)) return true;
            string hay = (file ?? "") + "|" + (more ?? "") + "|" + Shown(file ?? "", fallback) + "|" + (fallback ?? "");
            foreach (string word in query.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries))
                if (hay.IndexOf(word, StringComparison.OrdinalIgnoreCase) < 0) return false;
            return true;
        }

        // The name it is saved under: its own, or the one from before the switch was in a module of its own.
        string Saved(string file) {
            string old = map.ContainsKey(file) ? null : Library.BeforeMove(file);
            return old != null && map.ContainsKey(old) ? old : file;
        }

        public bool HasCustom(string file) {
            string custom;
            return map.TryGetValue(Saved(file), out custom) && custom.Trim().Length > 0;
        }

        public string Shown(string file) {
            return Shown(file, null);
        }

        public string Shown(string file, string fallback) {
            string custom;
            if (map.TryGetValue(Saved(file), out custom) && custom.Trim().Length > 0) return custom.Trim();
            if (!string.IsNullOrWhiteSpace(fallback)) return fallback.Trim();
            return HumanizeModulePath(file);
        }

        // Convert raw Layout-2 keys like "Mods/CustomMod" into clean readable titles ("Custom Mod") instead of showing folder prefixes.
        public static string HumanizeModulePath(string file) {
            if (string.IsNullOrWhiteSpace(file)) return file;
            string stem = null;
            if (file.StartsWith("Mods/", StringComparison.OrdinalIgnoreCase)) stem = file.Substring(5);
            else if (file.StartsWith("Performance/", StringComparison.OrdinalIgnoreCase)) stem = file.Substring(12);
            else if (file.StartsWith("UI/", StringComparison.OrdinalIgnoreCase)) stem = file.Substring(3);
            if (string.IsNullOrWhiteSpace(stem) || stem.IndexOf('/') >= 0) return file;
            var sb = new StringBuilder(stem.Length + 8);
            for (int i = 0; i < stem.Length; i++) {
                char c = stem[i];
                if (c == '_' || c == '-') {
                    if (sb.Length > 0 && sb[sb.Length - 1] != ' ') sb.Append(' ');
                    continue;
                }
                if (i > 0 && char.IsUpper(c) && (char.IsLower(stem[i - 1]) || (i + 1 < stem.Length && char.IsLower(stem[i + 1]) && char.IsUpper(stem[i - 1])))) {
                    if (sb.Length > 0 && sb[sb.Length - 1] != ' ') sb.Append(' ');
                }
                sb.Append(c);
            }
            string res = sb.ToString().Trim();
            return res.Length > 0 ? res : file;
        }

        public void Set(string file, string custom) {
            if (string.IsNullOrEmpty(FilePath)) throw new IOException("Choose the game folder first.");
            if (File.Exists(FilePath) && IsLink(FilePath)) throw new IOException("The names file is a link. It was left alone.");
            string title = Collapse(custom);
            map.Remove(Saved(file));
            if (title.Length > 0) map[file] = title;
            Directory.CreateDirectory(Path.GetDirectoryName(FilePath));
            string temp = FilePath + "." + Guid.NewGuid().ToString("N");
            AtomicIo.WriteBeside(temp, FilePath, Write());
            try {
                AtomicIo.PutInPlace(temp, FilePath);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }

        static bool IsLink(string path) {
            return (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0;
        }

        static string Collapse(string custom) {
            if (string.IsNullOrWhiteSpace(custom)) return "";
            string[] parts = custom.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
            string joined = string.Join(" ", parts);
            if (joined.Length > 80) joined = joined.Substring(0, 80);
            return joined;
        }

        string Write() {
            var keys = new List<string>(map.Keys);
            keys.Sort(StringComparer.OrdinalIgnoreCase);
            var text = new StringBuilder();
            text.Append("{\n");
            for (int i = 0; i < keys.Count; i++) {
                text.Append("  \"");
                text.Append(Escape(keys[i]));
                text.Append("\": \"");
                text.Append(Escape(map[keys[i]]));
                text.Append("\"");
                if (i + 1 < keys.Count) text.Append(",");
                text.Append("\n");
            }
            text.Append("}\n");
            return text.ToString();
        }

        void Parse(string text) {
            int i = 0;
            Skip(text, ref i);
            if (i >= text.Length || text[i] != '{') throw new FormatException("names");
            i++;
            Skip(text, ref i);
            if (i < text.Length && text[i] == '}') return;
            while (i < text.Length) {
                string key = ReadString(text, ref i);
                Skip(text, ref i);
                if (i >= text.Length || text[i] != ':') throw new FormatException("names");
                i++;
                Skip(text, ref i);
                string value = ReadString(text, ref i);
                if (!string.IsNullOrWhiteSpace(key) && !string.IsNullOrWhiteSpace(value)) map[key] = value.Trim();
                Skip(text, ref i);
                if (i < text.Length && text[i] == ',') { i++; Skip(text, ref i); continue; }
                if (i < text.Length && text[i] == '}') return;
                throw new FormatException("names");
            }
        }

        static void Skip(string text, ref int i) {
            while (i < text.Length && char.IsWhiteSpace(text[i])) i++;
        }

        static string ReadString(string text, ref int i) {
            if (i >= text.Length || text[i] != '"') throw new FormatException("names");
            i++;
            var built = new StringBuilder();
            while (i < text.Length) {
                char c = text[i++];
                if (c == '"') return built.ToString();
                if (c != '\\') { built.Append(c); continue; }
                if (i >= text.Length) break;
                char next = text[i++];
                if (next == '"' || next == '\\' || next == '/') built.Append(next);
                else if (next == 'b') built.Append('\b');
                else if (next == 'f') built.Append('\f');
                else if (next == 'n') built.Append('\n');
                else if (next == 'r') built.Append('\r');
                else if (next == 't') built.Append('\t');
                else if (next == 'u' && i + 4 <= text.Length) {
                    built.Append((char)Convert.ToInt32(text.Substring(i, 4), 16));
                    i += 4;
                } else built.Append(next);
            }
            throw new FormatException("names");
        }

        static string Escape(string text) {
            var built = new StringBuilder();
            foreach (char c in text) {
                if (c == '\\' || c == '"') { built.Append('\\'); built.Append(c); }
                else if (c == '\n') built.Append("\\n");
                else if (c == '\r') built.Append("\\r");
                else if (c == '\t') built.Append("\\t");
                else if (c < ' ') built.Append("\\u" + ((int)c).ToString("x4"));
                else built.Append(c);
            }
            return built.ToString();
        }
    }

    public sealed class ModIcons {
        public const string FileName = "shrine-icons.json";
        public string FilePath;
        readonly Dictionary<string, string> map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

        public sealed class IconGroup {
            public string Title { get; set; }
            public string[] Icons { get; set; }
        }

        public static readonly IconGroup[] Library = new[] {
            new IconGroup {
                Title = "Combat & Weapons",
                Icons = new[] { "\u2694\uFE0F", "\uD83D\uDDE1\uFE0F", "\uD83D\uDEE1\uFE0F", "\uD83C\uDFF9", "\uD83E\uDE93", "\uD83D\uDD25", "\u26A1", "\u2744\uFE0F", "\uD83D\uDCA8", "\uD83D\uDCA5", "\uD83C\uDFAF", "\uD83E\uDD4A" }
            },
            new IconGroup {
                Title = "Yokai & Spirits",
                Icons = new[] { "\uD83D\uDC79", "\uD83D\uDC7A", "\uD83D\uDC7B", "\uD83D\uDC80", "\uD83D\uDC09", "\uD83E\uDD8A", "\uD83E\uDD89", "\uD83D\uDC3A", "\uD83D\uDD77\uFE0F", "\uD83E\uDD87", "\uD83D\uDD2E", "\uD83C\uDF19" }
            },
            new IconGroup {
                Title = "Performance & Tech",
                Icons = new[] { "\uD83D\uDE80", "\u2699\uFE0F", "\uD83D\uDD27", "\uD83D\uDCCA", "\uD83D\uDCC8", "\uD83D\uDDA5\uFE0F", "\uD83C\uDFAE", "\uD83D\uDD79\uFE0F", "\u23F1\uFE0F", "\uD83D\uDCBE", "\uD83D\uDD0B", "\uD83E\uDDEA" }
            },
            new IconGroup {
                Title = "Visuals & Skins",
                Icons = new[] { "\uD83C\uDFA8", "\u2728", "\uD83D\uDC41\uFE0F", "\uD83D\uDCF7", "\uD83C\uDFAD", "\uD83D\uDC58", "\uD83D\uDC51", "\uD83D\uDC8E", "\uD83C\uDF38", "\uD83C\uDF41", "\uD83C\uDF08", "\uD83D\uDD76\uFE0F" }
            },
            new IconGroup {
                Title = "Bosses & Arena",
                Icons = new[] { "\uD83C\uDFC6", "\uD83E\uDD47", "\uD83C\uDF96\uFE0F", "\uD83D\uDEA9", "\u26E9\uFE0F", "\uD83C\uDFEF", "\uD83D\uDDFB", "\uD83C\uDF0B", "\u26D3\uFE0F", "\uD83E\uDE78", "\u2620\uFE0F", "\uD83D\uDD14" }
            },
            new IconGroup {
                Title = "Tags & Favorites",
                Icons = new[] { "\u2B50", "\uD83C\uDF1F", "\u2764\uFE0F", "\uD83D\uDC9B", "\uD83D\uDC9A", "\uD83D\uDC99", "\uD83D\uDC9C", "\uD83D\uDDA4", "\uD83D\uDCCC", "\uD83C\uDFF7\uFE0F", "\u2705", "\u26A0\uFE0F" }
            }
        };

        public void Bind(string gameFolder) {
            if (string.IsNullOrEmpty(gameFolder)) throw new IOException("Choose the game folder first.");
            FilePath = EngineLayout.At(gameFolder, FileName);
            map.Clear();
            if (!File.Exists(FilePath) || AtomicIo.IsLink(FilePath)) return;
            try {
                var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(FilePath, Encoding.UTF8)) as Dictionary<string, object>;
                if (obj == null) return;
                foreach (var kv in obj) {
                    string val = kv.Value as string;
                    if (!string.IsNullOrWhiteSpace(val)) map[kv.Key] = val.Trim();
                }
            } catch { }
        }

        const string Cleared = "\u200B";  // the player removed the icon: stays empty, no new random one

        public string Get(string file) {
            if (string.IsNullOrEmpty(file)) return "";
            string v;
            return map.TryGetValue(file, out v) && v != Cleared ? (v ?? "") : "";
        }

        // Every mod starts with a random icon (so the picker is found), from the group that fits the mod; kept in the file.
        // Icons already in use are skipped while there are free ones. The tag icons (warning sign, tick...) are never picked.
        public void AutoPick(IEnumerable<Mod> mods) {
            if (string.IsNullOrEmpty(FilePath) || (File.Exists(FilePath) && AtomicIo.IsLink(FilePath))) return;
            var fresh = mods.Where(m => !map.ContainsKey(m.Name)).ToList();
            if (fresh.Count == 0) return;
            var used = new HashSet<string>(map.Values);
            var all = Library.Take(Library.Length - 1).SelectMany(g => g.Icons).ToArray();
            var random = new Random();
            foreach (var mod in fresh) {
                string old = Shrine.Library.BeforeMove(mod.Name), had;
                if (old != null && map.TryGetValue(old, out had)) { map[mod.Name] = had; continue; }
                string[] fit = Library[GroupFor(mod)].Icons;
                var free = fit.Where(i => !used.Contains(i)).ToArray();
                if (free.Length == 0) free = all.Where(i => !used.Contains(i)).ToArray();
                if (free.Length == 0) free = fit;
                string pick = free[random.Next(free.Length)];
                map[mod.Name] = pick;
                used.Add(pick);
            }
            Save();
        }

        static int GroupFor(Mod mod) {
            string n = (mod.Name + " " + mod.DisplayName).ToLowerInvariant();
            if (mod.IsSkin) return 3;
            var words = ForgeNames.Part("iconWords");
            foreach (string word in words.Names) if (n.Contains(word)) return words.Number(word);
            if (mod.IsOverlay) return 2;
            var pack = Shrine.Library.OwnPack(mod.PackId);
            return pack != null && pack.Number("iconGroup") > 0 ? pack.Number("iconGroup") : ForgeNames.Part("groups").Part("icons").Number(mod.SubPackId ?? "");
        }

        public void Forget(string file) { if (map.Remove(file)) Save(); }

        void Save() {
            AtomicIo.WriteBytesAtomic(Path.GetDirectoryName(FilePath), FilePath,
                new UTF8Encoding(false).GetBytes(new JavaScriptSerializer().Serialize(map)), "The icons file is a link.");
        }

        public void Set(string file, string icon) {
            if (string.IsNullOrEmpty(FilePath)) throw new IOException("Choose the game folder first.");
            if (File.Exists(FilePath) && AtomicIo.IsLink(FilePath)) throw new IOException("The icons file is a link.");
            string clean = (icon ?? "").Replace("\r", "").Replace("\n", "").Trim();
            if (clean.Length > 12) clean = clean.Substring(0, 12);
            map[file] = clean.Length > 0 ? clean : Cleared;
            Save();
        }
    }
}
