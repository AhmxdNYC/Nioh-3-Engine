using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace Shrine {
    // "How to report": once at the start of Mod Forge, and behind the button in the report window. The old Linux app has the same text
    // (shrine/linux/shrine_report.py, tip_text).
    public static class ReportTip {
        public const string Title = "How to report", Close = "Got it";

        // where: what the player clicks in this window to get to the report.
        public static string Text(string where) {
            return string.Join("\n\n", new[] {
                "Found a bug or a performance drop, or have an idea? Tell us. Anything helps.",
                "Report it right after it happens. The sooner, the better. After a crash, report it here before you start the game again.",
                "1. Go to " + where + " and pick Bug, Performance / FPS or Feature idea.",
                "2. Tick 'Attach logs and diagnostics' (needed to send). The logs show us what you were doing, so we can find the cause faster.",
                "3. Write what happened and what you were doing, then Send.",
                "Mods, settings, PC details, file list and logs are sent. Your user name, PC name and Steam id are removed." });
        }

        internal static ForgeQuestion Card { get { return new ForgeQuestion { Title = Title, Text = Text("More (the three dots) > Report issue"), No = Close }; } }

        // It was closed: never again by itself.
        public static void Seen(ForgePrefs prefs, string settingsPath) {
            prefs.ReportTipShown = true;
            prefs.Save(settingsPath);
        }
    }

    // "Share crash and bug data": one answer for the game and Mod Forge, [Report] ShareData in the ini of the game's Reports tool, off until
    // the player says yes. ShareAsked beside it: the question was shown, in the game or here, or the switch was used. It is written as the
    // question appears, so closing it, a crash or a killed program all count as no and nobody is asked twice.
    // The game's side: mod/tools/reports/src/consent_calc.h (the rule) and mod/tools/menu/overlayprompt_calc.h (the same text).
    public static class ShareChoice {
        public const string Title = "Share crash and bug data?", Yes = "Share crash and bug data", No = "No thanks";
        public const string Why = "It helps us fix crashes, performance, the gameplay mods and Mod Forge.";
        public const string PublicList = "github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/issues";
        static string[] Switch { get { return SettingsCatalog.Uses("shareSwitch")[0]; } }  // { "Section", "Key" }, named by the Reports tool
        static string[] Asked { get { return SettingsCatalog.Uses("shareAsked")[0]; } }

        internal static ForgeQuestion Card {
            get {
                return new ForgeQuestion { Title = Title, Text = Why, Yes = Yes, No = No, Even = true, Facts = new[] {
                    new ForgeFact { Name = "When", Text = "After a crash, by itself. Your own report: only when you send it." },
                    new ForgeFact { Name = "What", Text = "Crash details with memory values, mods and their settings, programs loaded in the game, PC specs, FPS, mod logs, last key and button presses, a random ID." },
                    new ForgeFact { Name = "Removed", Text = "User name, PC name, e-mail, Steam ID. Saves are never sent." },
                    new ForgeFact { Name = "Public", Text = "Reports are posted publicly on GitHub. You can see them just as we do. Only the zip of a Mod Forge report (logs, settings files, file list) stays private with us.", Link = PublicList },
                    new ForgeFact { Name = "Off", Text = "Any time: Tools here, or Report > Share data in the game's mod menu." } } };
            }
        }

        // Only a plain 1 is a yes, read as Windows reads it for the game: the first line with the key counts, a comment behind the value does not go away.
        static bool Is1(string root, string[] setting) {
            string path = ReportSender.ReportsIni(root);
            if (path == null) return false;
            try {
                Encoding encoding;
                bool ours = false;
                foreach (string raw in AtomicIo.DecodeBytes(File.ReadAllBytes(path), out encoding).Split('\n')) {
                    string line = raw.Trim();
                    if (line.StartsWith("[")) { ours = string.Equals(line.TrimStart('[').Split(']')[0].Trim(), setting[0], StringComparison.OrdinalIgnoreCase); continue; }
                    int at = line.IndexOf('=');
                    if (ours && at > 0 && line[0] != ';' && string.Equals(line.Substring(0, at).Trim(), setting[1], StringComparison.OrdinalIgnoreCase)) return line.Substring(at + 1).Trim() == "1";
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return false;
        }

        public static bool On(string root) { return Is1(root, Switch); }

        // Without the Reports tool nothing is ever sent by itself: nothing to ask about.
        public static bool Due(string root) { return ReportSender.ReportsIni(root) != null && !Is1(root, Asked) && !On(root); }

        // As it appears. false: do not show it (asked meanwhile, or the file cannot keep that it was).
        public static bool Ask(string root) { return Due(root) && Write(root, new IniEdit { Section = Asked[0], Key = Asked[1], Value = "1" }) && Is1(root, Asked); }

        // An update closed Mod Forge over the open question: that was no answer, so the next start asks again.
        internal static void NotAnswered(string root) { if (!On(root)) Write(root, new IniEdit { Section = Asked[0], Key = Asked[1], Value = "0" }); }

        public static bool Set(string root, bool on) { return Write(root, new IniEdit { Section = Switch[0], Key = Switch[1], Value = on ? "1" : "0" },
                new IniEdit { Section = Asked[0], Key = Asked[1], Value = "1" }) && On(root) == on; }

        static bool Write(string root, params IniEdit[] edits) {
            string path = ReportSender.ReportsIni(root);
            if (path == null) return false;
            try { IniFile.WriteAtomic(root, path, edits); return true; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }
    }

    // "Report a problem": the player types it and presses Send. It goes to the same place as the Report box in the game's menu.
    public sealed class ReportForm : ForgePage {
        public const int MaxText = 900, MaxContact = 80;
        const string Crashed = "Mod Forge app";

        readonly CrashRecord crash;
        readonly ReportSender.Origin origin;
        string text = "", contact = "", category, preview;
        bool share, answered;

        // Runs slow work beside the window's thread. A test runs it right away.
        internal Action<Action> Worker;

        internal ReportForm(ForgeSession session, IForgeHost host, Action<Action> worker, CrashRecord crash, string button) : base(session, host) {
            this.crash = crash;
            Worker = worker;
            share = ShareChoice.On(session.Root);
            category = crash != null ? Crashed : ReportSender.Categories[0];
            origin = new ReportSender.Origin { Window = crash != null ? "Report this Mod Forge crash window" : "Report a problem window", Button = button, Settings = session.SettingsPath };
            IncludedText = "Included: preparing the list of what will be sent...";
            Record("REPORT_OPEN", origin.ToString());
            Draw();
            string root = session.Root;
            var library = session.Library;
            var keys = session.Keybinds;
            Worker(delegate {
                string made;
                try { made = ReportSender.Prepare(root, library, keys, crash, null, origin).Preview; }
                catch (Exception error) { made = "Included: system + game build, mods, last launch, activity log, crash logs, file list, configs and logs (preview failed: " + error.Message + ")"; }
                Host.Post(delegate { preview = IncludedText = made; Draw(); });
            });
        }

        public string Title { get { return crash != null ? "Report this Mod Forge crash" : "Report a problem"; } }
        public string Why { get { return "Your text and the report are public on GitHub, like those of the Report box in the game. Only the zip with logs, settings files and the file list stays private with us."; } }
        public IList<string> Categories { get { return ReportSender.Categories; } }
        public string ContactLabel { get { return "Contact (public, optional: Discord or Nexus name)"; } }
        public string ShareText { get { return "Attach logs and diagnostics (needed to send). Your " + (ForgePath.Windows ? "Windows " : "") + "user name, PC name and Steam id are removed."; } }
        public string IncludedText { get; private set; }  // what will be sent
        public string CountText { get { return text.Length + " / " + MaxText; } }
        public string StatusText { get; private set; }
        public Tone StatusTone { get; private set; }
        public string SendText { get { return Sent ? "Sent" : "Send"; } }
        public bool CanSend { get { return !Sending && !Sent && share && text.Trim().Length > 0; } }
        public bool CanClose { get { return !Sending; } }
        public bool Sending { get; private set; }
        public bool Sent { get; private set; }

        public string Category { get { return category; } set { if (value != null && Categories.Contains(value)) { category = value; Draw(); } } }
        public string Text { get { return text; } set { text = Cut(value, MaxText); answered = false; Draw(); } }
        public string Contact { get { return contact; } set { contact = Cut(value, MaxContact); Draw(); } }
        public bool Share { get { return share; } set { share = value; answered = false; Draw(); } }

        static string Cut(string value, int most) { return value == null ? "" : value.Length > most ? value.Substring(0, most) : value; }

        public void Send() {
            if (!CanSend) return;
            Sending = answered = true;
            StatusText = "Sending (report, then the logs bundle)...";
            StatusTone = Tone.Normal;
            Draw();
            string root = Session.Root, said = text, who = contact, about = category, shown = preview;
            var library = Session.Library;
            var keys = Session.Keybinds;
            Worker(delegate {
                ReportSender.Result result;
                try { result = ReportSender.Send(root, library, keys, about, said, who, crash, true, origin, shown); }
                catch (Exception error) { result = new ReportSender.Result { Status = "Not sent: " + error.Message }; }
                Host.Post(delegate {
                    Sending = false;
                    Sent = result.Ok;
                    StatusText = result.Status;
                    StatusTone = Sent ? Tone.Good : Tone.Danger;
                    Draw();
                    Host.Say(result.Status, null);
                });
            });
        }

        public void ShowTip() { Host.Ask(ReportTip.Card, delegate { }); }

        void Draw() {
            if (!answered && !Sent) {
                StatusTone = Tone.Normal;
                StatusText = !share ? "Tick 'Attach logs and diagnostics' to send (like 'Share data' in the game menu)." : text.Trim().Length == 0 ? "Type what went wrong first." : "";
            }
            Tell();
        }
    }
}
