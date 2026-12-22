using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // The Folders page: every place the mods and Mod Forge use (ForgeFolders.cs has the list), with a button that opens it.
    public sealed class FoldersPage : ForgePage {
        static readonly string Program = ForgePath.Windows ? "File Explorer" : "your file manager";
        readonly ForgeShell shell;
        readonly IForgeWindow window;
        readonly Action<Action> worker;
        int asked;

        internal FoldersPage(ForgeShell shell, IForgeWindow window, Action<Action> worker) : base(shell.Session, window) {
            this.shell = shell;
            this.window = window;
            this.worker = worker;
            Groups = new List<FolderGroup>();
        }

        public string About { get { return "Open the folders and files the mods and Mod Forge use, in " + Program; } }
        public string Text { get; private set; }
        public IList<FolderGroup> Groups { get; private set; }

        public void Refresh() {
            int mine = ++asked;
            string root = Session.Root, settings = Session.SettingsPath;
            worker(delegate {
                var places = new List<ForgeLocation>();
                string wrong = null;
                try { places = ForgeFolders.Resolve(root, settings); } catch (Exception error) { wrong = error.Message; }
                window.Post(delegate {
                    if (mine != asked) return;
                    Text = wrong != null ? "Could not list the folders: " + wrong
                        : (root == null ? "Choose the game folder to see the mod folders. " : "") + "Opens each place in " + Program + " (files open with the file selected). " + places.Count(p => p.Exists) + " of " + places.Count + " found.";
                    Groups = KeepSame(Groups, ForgeFolders.Groups.Select(g => new FolderGroup { Name = g, Rows = places.Where(p => p.Group == g).Select(p => new FolderRow(this, p, root != null)).ToList() }).Where(g => g.Rows.Count > 0).ToList(),
                        g => g.Name + "\n" + string.Join("\n", g.Rows.Select(r => string.Join("\r", r.Name, r.Text, r.Path, r.Exists, r.OpenTip)).ToArray()));
                    Tell();
                });
            });
        }

        public void RefreshNow() {
            Refresh();
            Host.Say("Folder list refreshed.", null);
        }

        public void BrowseFiles() { shell.Install(); }

        internal void Open(ForgeLocation place) {
            worker(delegate {
                string wrong;
                bool opened = ForgeFolders.Open(place, out wrong);
                window.Post(delegate {
                    Host.Say(opened ? "Opened " + place.ShownLabel + "." : wrong, null);
                    if (!opened) Refresh();
                });
            });
        }

        internal void Copy(string path) {
            window.Copy(path, wrong => Host.Say(wrong == null ? "Copied: " + path : "Could not copy the path: " + wrong, null));
        }

        internal static string TipOf(ForgeLocation p, bool game) {
            if (p.Exists) return p.IsFile ? "Open its folder in " + Program + " with the file selected" : "Open in " + Program;
            return !string.IsNullOrEmpty(p.Path) || game ? "Not found on this PC" : "Choose the Nioh 3 folder first";
        }
    }

    public sealed class FolderGroup { public string Name { get; internal set; } public IList<FolderRow> Rows { get; internal set; } }

    public sealed class FolderRow {
        readonly FoldersPage page;
        readonly ForgeLocation place;
        internal FolderRow(FoldersPage page, ForgeLocation place, bool game) {
            this.page = page;
            this.place = place;
            OpenTip = FoldersPage.TipOf(place, game);
        }

        public string Name { get { return place.ShownLabel; } }
        public string Text { get { return ForgePath.Shown(place.Description); } }
        public string Path { get { return place.Path; } }        // null: not known
        public bool Exists { get { return place.Exists; } }      // it can be opened
        public string OpenText { get { return !Exists ? "(not found)" : place.IsFile ? "Show file" : "Open folder"; } }
        public string OpenTip { get; private set; }
        public bool CanCopy { get { return !string.IsNullOrEmpty(Path); } }

        public void Open() { page.Open(place); }
        public void CopyPath() { if (CanCopy) page.Copy(Path); }
    }
}
