using System;
using System.Collections.Generic;
using System.ComponentModel;

namespace Shrine {
    // What the screens share. The pages (ViewMods.cs ...) hold what is on screen and do what a click asks for; a window only draws
    // them and passes the clicks on. No colors here: a Tone says what a text means.
    public enum Tone { Normal, Dim, Accent, Good, Warn, Danger }

    // Something on screen. PropertyChanged comes without a name: "look at all of it again".
    public abstract class ViewObject : INotifyPropertyChanged {
        public event PropertyChangedEventHandler PropertyChanged;
        string shown;

        internal void RaiseChanged() {
            var handler = PropertyChanged;
            if (handler != null) handler(this, new PropertyChangedEventArgs(string.Empty));
        }

        // Says it only when something on screen is different. `what` is everything that is shown, as one text.
        internal void RaiseIfChanged(params object[] what) {
            string now = string.Join("\u001f", what);
            if (now == shown) return;
            bool first = shown == null;
            shown = now;
            if (!first) RaiseChanged();
        }
    }

    // What a page needs from the window. Every call comes on the window's thread, and every answer has to come on it.
    public interface IForgeHost {
        void Post(Action action);                     // runs it on the window's thread
        void Say(string text, string tip);            // the short message after an action; tip may be null
        void Open(ForgeLink link);
        void ShowImport(ImportNotice notice);
        // Closing a question without an answer is false, or null.
        void Ask(ForgeQuestion question, Action<ForgeAnswer> then);
        void AskText(ForgeTextQuestion question, Action<string> then);
        void PickIcon(ForgeIconQuestion question, Action<string> then);   // an empty text: no icon
        void EditPack(ForgePackQuestion question, Action<ForgePackAnswer> then);
        void Copy(string text, Action<string> then);  // to the clipboard; null: done, else what went wrong
    }

    // What the frame around the pages (ForgeShell) needs too.
    public interface IForgeWindow : IForgeHost {
        void PickFolder(string title, Action<string> then);              // null: closed without one
        void PickFiles(ForgeFileQuestion question, Action<IList<string>> then);
        void PickSave(ForgeSaveQuestion question, Action<string> then);  // where to save a file; null: closed without one
        void ShowText(ForgeText text);
        void ShowReport(ReportForm form);                                // over the page; it stays while form.CanClose is false
        void Close();                                                    // the whole program
    }

    public sealed class ForgeFileQuestion { public string Title { get; set; } public bool Many { get; set; } public string TypeName { get; set; } public IList<string> Types { get; set; } }  // Types null: every file
    public sealed class ForgeSaveQuestion { public string Title { get; set; } public string Name { get; set; } public string TypeName { get; set; } public string Type { get; set; } }
    public sealed class ForgeText { public string Title { get; set; } public string Text { get; set; } }

    // A place to take the player to.
    public sealed class ForgeLink {
        public const string Mods = "mods", Settings = "settings", Hotkeys = "keybinds", Saves = "saves", Folders = "folders", Tools = "tools", Uninstall = "uninstall", NewCategory = "new-category",
            File = "file", Folder = "folder", Document = "document", Web = "url";
        public string Page { get; set; }  // one of these
        public string Target { get; set; }  // Settings: the category's id. Hotkeys: the key's id. File: the full path to show in its folder; Folder, Document, Web: to open. May be null
        public string[] Files { get; set; }  // Mods, Settings: the rows to scroll to and light up, the most important one first

        public ForgeLink() {
            Files = new string[0];
        }
    }

    public sealed class ForgeAnswer { public bool Yes { get; set; } public bool Option { get; set; } }

    public sealed class ForgeFact { public string Name { get; set; } public string Text { get; set; } public string Link { get; set; } }  // Link: an address under the text, without https://, or null

    public sealed class ForgeQuestion {
        public string Title { get; set; }
        public string Text { get; set; }
        public string Yes { get; set; }
        public string No { get; set; }
        public Tone Tone { get; set; }  // Danger: it cannot be undone
        public string OptionText { get; set; }  // a box to tick, or null
        public bool OptionOn { get; set; }
        // A question where no answer may be nudged: two equal buttons, and none has the keyboard at the start.
        public bool Even { get; set; }
        public IList<ForgeFact> Facts { get; set; }  // under the text, or null
        public Action<string> OpenLink { get; set; }  // a Link of Facts was clicked; the question stays

        public ForgeQuestion() {
            No = "Cancel";
        }
    }

    public sealed class ForgeTextQuestion {
        public string Title { get; set; }
        public string Label { get; set; }
        public string Why { get; set; }
        public string Text { get; set; }
        public string Hint { get; set; }
        public string Yes { get; set; }
        public int MaxLength { get; set; }
        public bool Lines { get; set; }  // a pasted text may have several lines; else only the first one is taken
        public Func<string, string> Check { get; set; }  // what is wrong with a text, or null; may be null itself

        public ForgeTextQuestion() {
            Text = "";
            MaxLength = 60;
        }
    }

    public sealed class ForgeIconQuestion {
        public string Title { get; set; }
        public string Current { get; set; }
        public IList<ModIcons.IconGroup> Groups { get; set; }
    }

    public sealed class ForgePackMod { public string File { get; set; } public string Text { get; set; } public string Detail { get; set; } public bool IsIn { get; set; } }

    public sealed class ForgePackQuestion {
        public string Title { get; set; }
        public string Why { get; set; }
        public string Name { get; set; }
        public string Yes { get; set; }
        public IList<ForgePackMod> Mods { get; set; }
        public bool CanUngroup { get; set; }
        public string UngroupTip { get; set; }
        public int MaxLength { get; set; }
        public Func<string, IList<string>, string> Check { get; set; }  // the name and the ticked files: what is wrong, or null

        public ForgePackQuestion() {
            Name = "";
            MaxLength = 60;
        }
    }

    public sealed class ForgePackAnswer { public string Name { get; set; } public IList<string> Files { get; set; } public bool Ungroup { get; set; } }

    // What an install brought in. The window shows it for a while.
    public sealed class ImportNotice {
        public string Title { get; set; }
        public Tone Tone { get; set; }  // Good, Accent (fixed something on the way) or Warn
        public IList<string> Lines { get; set; }
    }

    public sealed class ForgeMenuItem {
        public string Text { get; set; }
        public string Tip { get; set; }
        public string Value { get; set; }
        public string Detail { get; set; }
        public Tone Tone { get; set; }
        public Tone DetailTone { get; set; }
        public bool Enabled { get; set; }
        public bool IsLine { get; set; }
        public bool StaysOpen { get; set; }  // the menu stays open after a click
        public Action Run { get; set; }  // null for a line or a menu with items of its own
        public IList<ForgeMenuItem> Items { get; set; }

        internal static ForgeMenuItem Line() { return new ForgeMenuItem { IsLine = true }; }

        public ForgeMenuItem() {
            Enabled = true;
            Items = new List<ForgeMenuItem>();
        }
    }

    // One entry of the sidebar.
    public sealed class NavItem : ViewObject {
        public string Id { get; internal set; }
        public string Name { get; internal set; }
        public string Icon { get; internal set; }   // the name of a line icon, or null
        public string Count { get; internal set; }
        public string Badge { get; internal set; }  // a number that asks for attention, or null
        public string BadgeTip { get; internal set; }
        public string Help { get; internal set; }
        public bool Selected { get; internal set; }
        public Tone Tone { get; internal set; }     // of the icon
        public DropPlace Place { get; internal set; }  // a category takes mods; null for the others

        internal void Settle() { RaiseIfChanged(Name, Icon, Count, Badge, BadgeTip, Help, Selected, Tone); }
    }
}
