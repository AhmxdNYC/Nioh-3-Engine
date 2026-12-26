using System;
using System.Collections.Generic;
using System.Linq;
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
            share = session.Prefs.ShareDiagnosticData;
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
        public string Why { get { return "Goes straight to the mod team, the same way as the Report box in the game's mod menu."; } }
        public IList<string> Categories { get { return ReportSender.Categories; } }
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
