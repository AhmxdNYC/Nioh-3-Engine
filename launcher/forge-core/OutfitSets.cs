using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    // How one outfit is set. A pasted code makes such a list, and the way back is one.
    public sealed class OutfitState {
        public string Slug;
        public bool Enabled;
        public long EnabledAt;         // -1: now, after all others, in the order of the list
        public uint Hide, Show;
        public List<string> Choices;   // for each feature; null, or a null in it: as it is

        internal static OutfitState Of(SkinRecord s) {
            return new OutfitState { Slug = s.Slug, Enabled = s.Enabled, EnabledAt = s.EnabledAt, Hide = s.BodyHide, Show = s.BodyShow, Choices = s.Features.Select(f => f.Choice ?? "").ToList() };
        }
    }

    public static partial class RdbSkins {
        // The same for everybody who has the same files of a mod, whatever they called it, turned on or chose: from the names of its game files.
        public static uint Fingerprint(string root, SkinRecord rec) {
            var files = new SortedSet<uint>();
            if (rec.Kind == "loose") {
                string dir = EngineLayout.At(root, SkinsFolder, rec.Slug);
                foreach (string part in new[] { "files", "options" })
                    foreach (string f in FilesUnder(Path.Combine(dir, part))) {
                        var m = HexAssetFileRx.Match(Path.GetFileName(f));
                        if (m.Success) files.Add(uint.Parse(m.Groups[1].Value, NumberStyles.HexNumber, CultureInfo.InvariantCulture));
                    }
            }
            if (files.Count == 0) files.UnionWith(rec.AssetHashes);
            byte[] b = files.SelectMany(h => new[] { (byte)h, (byte)(h >> 8), (byte)(h >> 16), (byte)(h >> 24) }).ToArray();
            return ShareCode.Crc(b, 0, b.Length);
        }

        // Many outfits at once, built into the game's files once. All of it or nothing. cover: outfits with nothing left to show go off, as in
        // ToggleSkin (turnedOff: their names); without it the list counts as it is.
        public static void SetMany(string root, IList<OutfitState> want, bool cover, out List<string> turnedOff) {
            turnedOff = new List<string>();
            if (LiveBridge.IsGameRunning()) throw new IOException("Close Nioh 3 before changing outfits.");
            var all = ReadAll(root);
            var before = all.Select(OutfitState.Of).ToDictionary(s => s.Slug);
            long at = Math.Max(DateTime.UtcNow.Ticks, all.Max(s => (long?)s.EnabledAt).GetValueOrDefault() + 1);
            foreach (var w in want) {
                var rec = all.FirstOrDefault(s => s.Slug == w.Slug);
                if (rec == null) continue;      // deleted since
                bool on = w.Enabled && rec.Kind != OutfitOrigin.KeptKind;
                Put(root, rec, w, on, w.EnabledAt < 0 ? at++ : w.EnabledAt);
            }
            var enabled = BakeOrder(all.Where(s => s.Enabled)).ToList();
            var plan = !cover || enabled.Count < 2 ? null : PlanLooks(root, enabled);
            if (plan != null) {
                var shown = new HashSet<string>(plan.Owner.Values);
                foreach (var s in enabled.Take(enabled.Count - 1).Where(s => !shown.Contains(s.Slug))) { s.Enabled = false; turnedOff.Add(s.DisplayName); }
            }
            try {
                foreach (var s in all) SaveSkinRecord(EngineLayout.At(root, SkinsFolder, s.Slug), s);
                SyncPackageRdb(root, false);
            } catch {
                foreach (var s in all) { var b = before[s.Slug]; Put(root, s, b, b.Enabled, b.EnabledAt); SaveSkinRecord(EngineLayout.At(root, SkinsFolder, s.Slug), s); }
                throw;
            }
        }

        static void Put(string root, SkinRecord rec, OutfitState w, bool on, long at) {
            rec.Enabled = on;
            rec.EnabledAt = at;
            uint hide = w.Hide, show = w.Show;
            BodyRegions.Normalize(ref hide, ref show);
            rec.BodyHide = hide;
            rec.BodyShow = show;
            bool chose = false;
            for (int i = 0; w.Choices != null && i < w.Choices.Count && i < rec.Features.Count; i++) {
                var f = rec.Features[i];
                string c = w.Choices[i];
                if (c == null || c == (f.Choice ?? "") || (c.Length == 0 ? !f.Optional : !f.Options.Contains(c))) continue;
                f.Choice = c;
                chose = true;
            }
            if (chose) RecomputeActiveAssets(EngineLayout.At(root, SkinsFolder, rec.Slug), rec);
        }
    }

    // The outfits as they were before the last pasted code. It stays on this PC, so here the folders are named.
    public sealed class OutfitsBefore {
        public const string FileName = "shrine-outfits-before.json";
        public int AnyArmor;           // as in OutfitCode
        public List<OutfitState> Outfits = new List<OutfitState>();

        static string PathOf(string root) { return EngineLayout.At(root, FileName); }
        public static bool Exists(string root) { try { return root != null && File.Exists(PathOf(root)) && !AtomicIo.IsLink(PathOf(root)); } catch (IOException) { return false; } }
        public static OutfitsBefore Now(string root, int anyArmor) { return new OutfitsBefore { AnyArmor = anyArmor, Outfits = RdbSkins.ReadAll(root).Select(OutfitState.Of).ToList() }; }
        public static void Forget(string root) { if (Exists(root)) File.Delete(PathOf(root)); }

        public void Save(string root) {
            string json = new JavaScriptSerializer().Serialize(new Dictionary<string, object> {
                { "anyArmor", AnyArmor },
                { "outfits", Outfits.Select(o => (object)new Dictionary<string, object> {
                    { "slug", o.Slug }, { "on", o.Enabled }, { "at", o.EnabledAt.ToString(CultureInfo.InvariantCulture) }, { "hide", o.Hide }, { "show", o.Show },
                    { "choices", (o.Choices ?? new List<string>()).Select(c => (object)c).ToArray() } }).ToArray() } });
            string path = PathOf(root);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            AtomicIo.WriteBytesAtomic(root, path, new UTF8Encoding(false).GetBytes(json), FileName + " is a link.");
        }

        public static OutfitsBefore Load(string root) {
            var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(PathOf(root), Encoding.UTF8)) as Dictionary<string, object>;
            if (obj == null) throw new IOException("The outfits from before could not be read.");
            var made = new OutfitsBefore { AnyArmor = Convert.ToInt32(obj["anyArmor"], CultureInfo.InvariantCulture) };
            foreach (var o in ((object[])obj["outfits"]).Cast<Dictionary<string, object>>())
                made.Outfits.Add(new OutfitState { Slug = (string)o["slug"], Enabled = (bool)o["on"], EnabledAt = long.Parse((string)o["at"], CultureInfo.InvariantCulture),
                    Hide = Convert.ToUInt32(o["hide"], CultureInfo.InvariantCulture), Show = Convert.ToUInt32(o["show"], CultureInfo.InvariantCulture), Choices = ((object[])o["choices"]).Select(c => (string)c).ToList() });
            return made;
        }
    }
}
