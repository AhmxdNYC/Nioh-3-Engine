using System;

namespace Shrine {
    public enum GameButtonState { Launch, Starting, Running, Stopping }

    // The one button that starts the game and stops it. Both windows draw this and tell it what they see; it looks at nothing itself.
    public sealed class GameButton {
        // Steam can need this long until the game is there. After that the button is Launch again: the player may have said no in Steam.
        internal const int StartSeconds = 60;
        // A game started directly can end at once and come back through Steam. Until then it is still starting.
        internal const int ReturnSeconds = 15;

        public const string AskTitle = "Stop Nioh 3?", AskText = "Progress since your last save is lost.", AskYes = "Stop Nioh 3";
        public const string Working = "Stopping Nioh 3...", Gone = "Nioh 3 is not running any more.", Busy = "Nioh 3 is already starting or stopping.";
        public const string Unknown = "Nioh 3 is running, but Mod Forge cannot tell which program it is. Close it in the game.";

        bool runs, stopping;
        DateTime startUntil;  // MinValue: nothing is starting

        public GameButtonState State {
            get { return stopping ? GameButtonState.Stopping : runs ? GameButtonState.Running : startUntil != DateTime.MinValue ? GameButtonState.Starting : GameButtonState.Launch; }
        }
        public bool IsBusy { get { return State == GameButtonState.Starting || State == GameButtonState.Stopping; } }
        public bool Stops { get { return State == GameButtonState.Running || State == GameButtonState.Stopping; } }

        public string Text(string launch) {
            switch (State) {
                case GameButtonState.Starting: return "Starting...";
                case GameButtonState.Running: return "Stop Nioh 3";
                case GameButtonState.Stopping: return "Stopping...";
                default: return launch;
            }
        }
        public string Tip(string launch) {
            switch (State) {
                case GameButtonState.Starting: return "Waiting for Nioh 3 to start";
                case GameButtonState.Running: return "Close Nioh 3. You are asked first";
                case GameButtonState.Stopping: return "Waiting for Nioh 3 to close";
                default: return launch;
            }
        }

        public void Started(DateTime now) { if (!runs) startUntil = now.AddSeconds(StartSeconds); }
        public void NotStarted() { startUntil = DateTime.MinValue; }

        public void Saw(bool running, DateTime now) {
            if (running && !runs && startUntil != DateTime.MinValue) startUntil = now.AddSeconds(ReturnSeconds);
            runs = running;
            if (now >= startUntil) startUntil = DateTime.MinValue;
        }

        public void StopBegins() { stopping = true; startUntil = DateTime.MinValue; }
        public void StopEnded(bool running) { stopping = false; runs = running; startUntil = DateTime.MinValue; }

        public sealed class Result {
            public bool Runs;  // the game is still there
            public string Text;
        }

        // Asks these programs to close, and ends those that do not. Takes seconds: not on the window's thread.
        public static Result Stop(int[] pids, string root) {
            ActivityLog.Record(root, "STOP_GAME", "Stop Nioh 3 (" + LiveBridge.DescribePids(pids) + ")");
            int[] left = pids;
            bool forced = false, running = true;
            try {
                left = LiveBridge.EndGame(pids, 5000, root, out forced);
                running = left.Length > 0 || LiveBridge.IsGameRunning();
            } catch (Exception e) { ActivityLog.Record(root, "STOP_FAILED", e.GetType().Name + ": " + e.Message); }
            var result = new Result { Runs = running, Text = left.Length > 0 ? LiveBridge.DidNotEnd(left) : running ? "Nioh 3 is running again."
                : forced ? "Nioh 3 did not close by itself, so Mod Forge ended it." : "Nioh 3 closed." };
            ActivityLog.Record(root, running ? "STOP_FAILED" : "STOP_GAME", result.Text);
            return result;
        }
    }
}
