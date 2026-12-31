using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;

namespace Shrine {
    // "Freeze capture": starts the game or takes the one that runs, watches it for 30 seconds, and makes a report of it.
    // Run takes up to 80 seconds: not on the window's thread.
    public sealed class FreezeCapture {
        const int Seconds = 30, StartSeconds = 45;

        public string Root { get; set; }
        public Library Library { get; set; }
        public LaunchSettings Launch { get; set; }
        public Action<string> Say { get; set; }   // called on Run's thread
        public bool Sent { get; private set; }
        internal Action Second = () => Thread.Sleep(1000);

        readonly string note;
        readonly List<string> timeline = new List<string>(), loaded = new List<string>();
        string started = "unknown", ended = "not running";

        public FreezeCapture(string text) {
            note = string.IsNullOrWhiteSpace(text) ? "Emergency boot/freeze capture (30s)" : "Emergency capture (30s): " + text.Trim();
        }

        // Says what came of it. An error in it is thrown.
        public string Run() {
            ActivityLog.Record(Root, "EMERGENCY_CAPTURE_START", note);
            int pid = FindOrStart();
            for (int s = 1; pid > 0 && s <= Seconds && Look(pid, s); s++) Second();
            var payload = DiagnosticsBundle.BuildEmergencyFreezePayload(Root, Library, note, started, ended, timeline, loaded);
            string reply, file = Path.GetFileName(payload.LocalReportPath);
            Sent = DiagnosticsBundle.SubmitEmergencyFreezeReport(payload.JsonBody, out reply);
            ActivityLog.Record(Root, "EMERGENCY_CAPTURE_DONE", (Sent ? "UPLOADED " + file : "LOCAL_ONLY " + file + " (" + reply + ")"));
            return Sent ? "Emergency report uploaded automatically! Local backup: " + file : "Upload failed (" + reply + ") — local scrubbed report saved: " + file;
        }

        int FindOrStart() {
            int pid = LiveBridge.GetGamePids().FirstOrDefault();
            if (pid > 0) {
                started = "attached to already-running Nioh3.exe (PID " + pid + ")";
                return pid;
            }
            string error = GameLauncher.Start(GameLauncher.Plan(Launch, Root));
            if (error != null) timeline.Add("launch failed: " + error);
            for (int w = 0; w < StartSeconds && error == null && pid == 0; w++) {
                pid = LiveBridge.GetGamePids().FirstOrDefault();
                if (pid == 0) Second();
            }
            started = pid > 0 ? "launched via " + GameLauncher.MethodLabel(Launch.Method) + " (PID " + pid + ")" : "Nioh3.exe did not start within " + StartSeconds + "s";
            return pid;
        }

        static T Read<T>(Func<T> read, T otherwise) {
            try { return read(); } catch (Exception) { return otherwise; }  // the game may end, or not let us look, at any moment
        }

        // One look at the game. False: it is over, or it shows an error.
        bool Look(int pid, int s) {
            using (var game = Read(() => Process.GetProcessById(pid), null)) {
                if (game == null || Read(() => game.HasExited, false)) {
                    timeline.Add("t=" + s + "s: EXITED");
                    ended = "exited early at t=" + s + "s";
                    return false;
                }
                bool responds = Read(() => game.Responding, true);
                string facts = "cpu=" + Read(() => Math.Round(game.TotalProcessorTime.TotalSeconds, 2), 0) + "s ws=" + Read(() => Math.Round(game.WorkingSet64 / 1048576.0, 1), 0) + "MB threads=" + Read(() => game.Threads.Count, 0);
                string line = "t=" + s + "s: alive responding=" + responds + " " + facts;
                var errors = ForgePath.Windows ? DiagnosticsBundle.FindFatalDialogs(pid) : new List<string>();
                if (errors.Count > 0) {
                    string text = string.Join(" | ", errors.ToArray());
                    timeline.Add(line + " DIALOG=" + text);
                    ended = "FATAL/ERROR DIALOG at t=" + s + "s: " + text;
                    return false;
                }
                bool fifth = s == 1 || s % 5 == 0;
                if (fifth || !responds) timeline.Add(line);
                if (fifth) Say("Emergency Capture: monitoring Nioh3.exe (" + s + "/" + Seconds + "s)...");
                if (s == Seconds) {
                    ended = "still running at t=" + s + "s (responding=" + responds + ", " + facts.Replace(" ", ", ") + ")";
                    loaded.AddRange(Read(() => game.Modules.Cast<ProcessModule>().Where(IsOurs).Select(m => m.ModuleName + " (" + m.ModuleMemorySize + " B)").ToList(), new List<string>()));
                }
                return true;
            }
        }

        bool IsOurs(ProcessModule m) {
            string name = m.ModuleName ?? "";
            return (m.FileName ?? "").StartsWith(Root, StringComparison.OrdinalIgnoreCase) || name.EndsWith(".asi", StringComparison.OrdinalIgnoreCase)
                || name.Equals("dinput8.dll", StringComparison.OrdinalIgnoreCase) || name.Equals("dxgi.dll", StringComparison.OrdinalIgnoreCase);
        }
    }
}
