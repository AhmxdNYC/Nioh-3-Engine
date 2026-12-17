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
        static readonly StringComparer ByName = StringComparer.OrdinalIgnoreCase;

        public static List<Category> Read(string root, IEnumerable<string> files) {
            string path = Path.Combine(root, "shrine-layout.json");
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
            foreach (string file in files) {
                if (!assigned.Add(file)) continue;
                if (Library.IsOverlayFileName(file)) overlays.Mods.Add(file);
                else if (RdbSkins.IsSkinModName(file)) skins.Mods.Add(file);
                else other.Mods.Add(file);
            }
            return groups;
        }

        public static void Add(Library library, string title) {
            title = title.Trim();
            if (title.Length == 0 || title.Length > 60)
                throw new IOException("Enter a category name between 1 and 60 characters.");
            Edit(library, delegate(List<Category> groups) {
                if (groups.Any(group => ByName.Equals(group.Name, title)))
                    throw new IOException("A category with that name already exists.");
                int index = groups.FindIndex(group => ByName.Equals(group.Name, Ungrouped));
                groups.Insert(index, new Category { Name = title, Mods = new List<string>() });
            });
        }

        public static void Move(Library library, string file, string category, string anchor, bool after) {
            Edit(library, delegate(List<Category> groups) {
                var target = groups.Single(group => ByName.Equals(group.Name, category));
                if (ByName.Equals(file, anchor)) return;
                var source = groups.Single(group => group.Mods.Contains(file, ByName));
                source.Mods.RemoveAll(name => ByName.Equals(name, file));
                int index = target.Mods.FindIndex(name => ByName.Equals(name, anchor));
                if (anchor != null && index < 0) throw new IOException("The library changed. Refresh and drag again.");
                target.Mods.Insert(anchor == null ? target.Mods.Count : index + (after ? 1 : 0), file);
            });
        }

        static void Edit(Library library, Action<List<Category>> edit) {
            using (var gate = new Mutex(false, @"Local\Nioh3ShrineLayout")) {
                try {
                    if (!gate.WaitOne(1000)) throw new IOException("Library layout is busy. Try again.");
                } catch (AbandonedMutexException) { /* The previous writer exited. Read the last atomic save. */ }
                try {
                    var groups = Read(library.Root, library.Read().Select(mod => mod.Name));
                    edit(groups);
                    string path = Path.Combine(library.Root, "shrine-layout.json");
                    string temp = path + "." + Guid.NewGuid().ToString("N");
                    try {
                        File.WriteAllText(temp, new JavaScriptSerializer().Serialize(groups), new UTF8Encoding(false));
                        if (File.Exists(path)) File.Replace(temp, path, null);
                        else File.Move(temp, path);
                    } finally {
                        if (File.Exists(temp)) File.Delete(temp);
                    }
                } finally { gate.ReleaseMutex(); }
            }
        }
    }
}
