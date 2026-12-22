using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class Category {
        public string Name { get; set; }
        public List<string> Mods { get; set; }
    }

    static class Arrangement {
        public const string Ungrouped = "Uncategorized";
        public const string DefaultSkins = "Skins";
        public const string DefaultOverlays = "Graphics & Overlays";
        public const string DefaultPacks = "Mod Packs";
        static readonly StringComparer ByName = StringComparer.OrdinalIgnoreCase;

        // Which built-in category a mod of this pack starts in; null = the pack has no category of its own. Our two packs are mod packs too.
        static string HomeOf(string packId) {
            if (string.IsNullOrEmpty(packId) || ByName.Equals(packId, Library.PackSlug(Library.OutfitPack))) return null;  // outfits stay in Skins
            return DefaultPacks;
        }

        public static List<Category> Read(string root, IEnumerable<Mod> mods) {
            var packs = new Dictionary<string, string>(ByName);
            foreach (var mod in mods) packs[mod.Name] = mod.PackId;
            return Read(root, packs);
        }

        // packs: every installed mod's file name -> its pack id (or null).
        static List<Category> Read(string root, Dictionary<string, string> packs) {
            string path = EngineLayout.At(root, "shrine-layout.json");
            var groups = new List<Category>();
            if (File.Exists(path)) {
                if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("The library layout file is a link.");
                groups = new JavaScriptSerializer().Deserialize<List<Category>>(File.ReadAllText(path));
            }
            var assigned = new HashSet<string>(ByName);
            var titles = new HashSet<string>(ByName);
            if (groups == null || groups.Any(group => group == null || string.IsNullOrWhiteSpace(group.Name)
                    || !titles.Add(group.Name) || group.Mods == null
                    || group.Mods.Any(file => string.IsNullOrWhiteSpace(file) || !assigned.Add(file))))
                throw new IOException("The saved library layout contains invalid categories.");
            foreach (var group in groups)
                for (int i = 0; i < group.Mods.Count; i++) {
                    if (packs.ContainsKey(group.Mods[i])) continue;
                    string now = packs.Keys.FirstOrDefault(name => !assigned.Contains(name) && ByName.Equals(Library.BeforeMove(name), group.Mods[i]));
                    if (now != null && assigned.Add(now)) group.Mods[i] = now;
                }
            var other = groups.Find(group => ByName.Equals(group.Name, Ungrouped));
            if (other == null) {
                other = new Category { Name = Ungrouped, Mods = new List<string>() };
                groups.Add(other);
            }
            var overlays = groups.Find(group => ByName.Equals(group.Name, DefaultOverlays));
            if (overlays == null) {
                overlays = new Category { Name = DefaultOverlays, Mods = new List<string>() };
                int ungroupedIdx = groups.FindIndex(group => ByName.Equals(group.Name, Ungrouped));
                groups.Insert(ungroupedIdx >= 0 ? ungroupedIdx : 0, overlays);
            }
            var skins = groups.Find(group => ByName.Equals(group.Name, DefaultSkins));
            if (skins == null) {
                skins = new Category { Name = DefaultSkins, Mods = new List<string>() };
                int ungroupedIdx = groups.FindIndex(group => ByName.Equals(group.Name, Ungrouped));
                groups.Insert(ungroupedIdx >= 0 ? ungroupedIdx : 0, skins);
            }
            // A layout saved before Mod Packs existed: the packs move out of Uncategorized once. Categories the player chose stay.
            if (!groups.Any(group => ByName.Equals(group.Name, DefaultPacks))) {
                Func<string, bool> fits = file => { string id; return packs.TryGetValue(file, out id) && HomeOf(id) == DefaultPacks; };
                groups.Insert(0, new Category { Name = DefaultPacks, Mods = other.Mods.Where(fits).ToList() });
                other.Mods.RemoveAll(file => fits(file));
                groups.Remove(skins);  // outfits sit right under the packs
                groups.Insert(1, skins);
            }
            foreach (string file in packs.Keys) {
                if (!assigned.Add(file)) continue;
                string pack = packs[file], home = HomeOf(pack);
                // A new part of a pack goes where the rest of the pack already is.
                var rest = home == null ? null : groups.Find(group => group.Mods.Any(name => {
                    string id; return packs.TryGetValue(name, out id) && ByName.Equals(id, pack);
                }));
                if (rest != null) rest.Mods.Add(file);
                else if (home != null) (groups.Find(group => ByName.Equals(group.Name, home)) ?? other).Mods.Add(file);
                else if (Library.IsOverlayFileName(file)) overlays.Mods.Add(file);
                else if (RdbSkins.IsSkinModName(file)) skins.Mods.Add(file);
                else other.Mods.Add(file);
            }
            return groups;
        }

        public static void Add(Library library, string title) {
            title = title.Trim();
            if (title.Length == 0 || title.Length > 60)
                throw new IOException("Enter a category name between 1 and 60 characters.");
            Edit(library, delegate(List<Category> groups, Dictionary<string, string> packs) {
                if (groups.Any(group => ByName.Equals(group.Name, title)))
                    throw new IOException("A category with that name already exists.");
                int index = groups.FindIndex(group => ByName.Equals(group.Name, Ungrouped));
                groups.Insert(index, new Category { Name = title, Mods = new List<string>() });
            });
        }

        public static bool Move(Library library, string file, string category, string anchor, bool after) {
            return Move(library, file, null, null, category, anchor, after);
        }

        // Moves every mod of a pack that sits in one category, as one block. True when something was moved.
        public static bool MovePack(Library library, string packId, string from, string category, string anchor, bool after) {
            return Move(library, null, packId, from, category, anchor, after);
        }

        static bool Move(Library library, string file, string packId, string from, string category, string anchor, bool after) {
            bool moved = false;
            Edit(library, delegate(List<Category> groups, Dictionary<string, string> packs) {
                Func<string, string> packOf = name => { string id; return packs.TryGetValue(name, out id) ? id : null; };
                var target = groups.Single(group => ByName.Equals(group.Name, category));
                var source = file != null ? groups.Single(group => group.Mods.Contains(file, ByName))
                    : groups.Single(group => ByName.Equals(group.Name, from));
                var block = file != null ? new List<string> { file } : source.Mods.Where(name => ByName.Equals(packOf(name), packId)).ToList();
                if (block.Count == 0) throw new IOException("The library changed. Refresh and drag again.");
                if (anchor != null && block.Contains(anchor, ByName)) return;
                source.Mods.RemoveAll(name => block.Contains(name, ByName));
                int index = target.Mods.FindIndex(name => ByName.Equals(name, anchor));
                if (anchor != null && index < 0) throw new IOException("The library changed. Refresh and drag again.");
                if (anchor == null) index = target.Mods.Count;
                else {
                    // Next to another pack means above or below all of it: a pack shows where its first mod is.
                    string beside = packOf(anchor);
                    if (!string.IsNullOrEmpty(beside) && (file == null || !ByName.Equals(packOf(file), beside))) {
                        var pack = target.Mods.Where(name => ByName.Equals(packOf(name), beside)).ToList();
                        index = target.Mods.FindIndex(name => pack.Contains(name, ByName));
                        target.Mods.RemoveAll(name => pack.Contains(name, ByName));
                        target.Mods.InsertRange(index, pack);
                        if (after) index += pack.Count;
                    } else if (after) index++;
                }
                target.Mods.InsertRange(index, block);
                moved = true;
            });
            return moved;
        }

        static void Edit(Library library, Action<List<Category>, Dictionary<string, string>> edit) {
            using (var gate = new Mutex(false, @"Local\Nioh3ShrineLayout")) {
                try {
                    if (!gate.WaitOne(1000)) throw new IOException("Library layout is busy. Try again.");
                } catch (AbandonedMutexException) { /* The previous writer exited. Read the last atomic save. */ }
                try {
                    var mods = library.Read();
                    var groups = Read(library.Root, mods);
                    var packs = new Dictionary<string, string>(ByName);
                    foreach (var mod in mods) packs[mod.Name] = mod.PackId;
                    edit(groups, packs);
                    string path = EngineLayout.At(library.Root, "shrine-layout.json");
                    string temp = path + "." + Guid.NewGuid().ToString("N");
                    try {
                        File.WriteAllText(temp, new JavaScriptSerializer().Serialize(groups), new UTF8Encoding(false));
                        AtomicIo.PutInPlace(temp, path);
                    } finally {
                        if (File.Exists(temp)) File.Delete(temp);
                    }
                } finally { gate.ReleaseMutex(); }
            }
        }
    }
}
