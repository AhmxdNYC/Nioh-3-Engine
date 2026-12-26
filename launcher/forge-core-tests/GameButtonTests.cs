using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    static partial class Verify {
        // The button that starts the game and stops it. The programs are made up, and nothing real is asked to close or ended.
        static void GameButtonTests(string temp) {
            var kill = LiveBridge.KillOverride;
            var close = LiveBridge.CloseOverride;
            int wait = LiveBridge.CloseWaitMs;
            var later = new Queue<Action>();
            bool hold = false;
            try {
                using (var f = new ShellFixture(temp, "game-button", work => { if (hold) later.Enqueue(work); else work(); })) {
                    var shell = f.Shell;
                    var now = DateTime.UtcNow;
                    int starts = 0;
                    var done = new List<string>();
                    Action<int> tick = seconds => { now = now.AddSeconds(seconds); shell.Tick(now); };
                    Action settle = () => { hold = false; while (later.Count > 0) later.Dequeue()(); };
                    GameLauncher.StartHook = info => { starts++; f.Started = info; };
                    LiveBridge.CloseWaitMs = 100;
                    LiveBridge.CloseOverride = pid => { done.Add("close " + pid); f.Pids = new int[0]; };
                    LiveBridge.KillOverride = pid => { done.Add("kill " + pid); f.Pids = new int[0]; };
                    Check(shell.LaunchText == "Launch Nioh 3" && !shell.CanLaunch, "button: without a game folder it cannot start");
                    shell.Session.Open(f.Game.Dir, false);
                    shell.Mods.Refresh();
                    Check(shell.LaunchText == "Launch Nioh 3" && shell.CanLaunch && !shell.StopsGame, "button: not running");

                    // starting
                    shell.Launch();
                    Check(starts == 1 && shell.LaunchText == "Starting..." && !shell.CanLaunch && !shell.StopsGame, "button: starting: " + shell.LaunchText);
                    shell.Launch();
                    Check(starts == 1 && f.Host.Said == GameButton.Busy, "button: no second start: " + f.Host.Said);
                    tick(30);
                    Check(shell.LaunchText == "Starting...", "button: Steam may take a while");
                    f.Pids = new[] { 4242 };
                    int raised = 0;
                    shell.PropertyChanged += (s, e) => raised++;
                    tick(2);
                    Check(shell.LaunchText == "Stop Nioh 3" && shell.CanLaunch && shell.StopsGame && raised > 0, "button: running, seen within 2 seconds");
                    f.Pids = new int[0];
                    tick(2);
                    Check(shell.LaunchText == "Starting...", "button: a game that comes back through Steam is still starting");
                    f.Pids = new[] { 4243 };
                    tick(2);
                    tick(20);
                    f.Pids = new int[0];
                    tick(2);
                    Check(shell.LaunchText == "Launch Nioh 3" && shell.CanLaunch, "button: the player closed the game");

                    shell.Launch();
                    tick(GameButton.StartSeconds + 2);
                    Check(starts == 2 && shell.LaunchText == "Launch Nioh 3", "button: a start that never came is given up");
                    GameLauncher.StartHook = null;  // the desktop of this test has no Steam
                    shell.Launch();
                    Check(shell.LaunchText == "Launch Nioh 3" && shell.CanLaunch && f.Host.Said.StartsWith("Could not start Steam"), "button: a start that fails is over at once: " + f.Host.Said);
                    GameLauncher.StartHook = info => { starts++; f.Started = info; };

                    // started from Steam, outside of Mod Forge; the question dismissed
                    f.Pids = new[] { 4242 };
                    tick(2);
                    Check(shell.LaunchText == "Stop Nioh 3" && starts == 2, "button: a game started from Steam is seen");
                    string said = f.Host.Said;
                    foreach (var no in new[] { null, new ForgeAnswer { Yes = false } }) {
                        f.Host.Asked = null;
                        f.Host.Answer = no;
                        shell.Launch();
                        Check(f.Host.Asked.Title == "Stop Nioh 3?" && f.Host.Asked.Text == "Progress since your last save is lost." && f.Host.Asked.Yes == "Stop Nioh 3" && f.Host.Asked.Tone == Tone.Danger, "button: it asks first");
                        Check(done.Count == 0 && starts == 2 && f.Host.Said == said && shell.LaunchText == "Stop Nioh 3" && !f.Game.Get("shrine-activity.log").Contains("STOP_GAME"), "button: no answer does nothing");
                    }

                    // stopping
                    f.Host.Answer = new ForgeAnswer { Yes = true };
                    hold = true;
                    shell.Launch();
                    Check(shell.LaunchText == "Stopping..." && !shell.CanLaunch && shell.StopsGame && done.Count == 0 && later.Count == 1, "button: stopping, beside the window");
                    shell.Launch();
                    Check(later.Count == 1 && starts == 2, "button: not twice, and no start meanwhile");
                    settle();
                    Check(string.Join(",", done.ToArray()) == "close 4242" && shell.LaunchText == "Launch Nioh 3" && shell.CanLaunch && f.Host.Said == "Nioh 3 closed.", "button: stopped by asking only: " + f.Host.Said);
                    string log = f.Game.Get("shrine-activity.log");
                    Check(log.Contains("[STOP_GAME] Stop Nioh 3 (PID 4242)") && log.Contains("[STOP_GAME] Nioh 3 closed."), "button: it is in the activity log");

                    // one that does not close by itself; one that cannot be ended
                    done.Clear();
                    LiveBridge.CloseOverride = pid => done.Add("close " + pid);
                    f.Pids = new[] { 4242 };
                    tick(2);
                    shell.Launch();
                    Check(string.Join(",", done.ToArray()) == "close 4242,kill 4242" && shell.LaunchText == "Launch Nioh 3" && f.Host.Said == "Nioh 3 did not close by itself, so Mod Forge ended it.", "button: ended after the wait: " + f.Host.Said);
                    LiveBridge.KillOverride = pid => { throw new InvalidOperationException("made up: access denied"); };
                    f.Pids = new[] { 4242 };
                    tick(2);
                    LiveBridge.CloseWaitMs = 0;
                    shell.Launch();
                    Check(shell.LaunchText == "Stop Nioh 3" && shell.CanLaunch && f.Host.Said == LiveBridge.DidNotEnd(new[] { 4242 }) && f.Game.Get("shrine-activity.log").Contains("[STOP_FAILED]"), "button: one that cannot be ended is said: " + f.Host.Said);

                    // it is gone before the click, or before the answer
                    f.Pids = new int[0];
                    f.Host.Asked = null;
                    shell.Launch();
                    Check(f.Host.Asked == null && f.Host.Said == GameButton.Gone && shell.LaunchText == "Launch Nioh 3", "button: a game that has just ended needs no question");

                    // Launch Vanilla starts through the same guard, "Launch anyway" comes back after the game
                    f.Game.Put("alpha.asi.shrine-off", "A");
                    shell.SetAutoFix(false);
                    shell.Mods.Refresh();
                    Check(shell.LaunchText == "Launch anyway", "button: a clash is still named");
                    f.Pids = new[] { 4242 };
                    tick(2);
                    Check(shell.LaunchText == "Stop Nioh 3", "button: a running game is stopped, clash or not");
                    f.Pids = new int[0];
                    tick(2);
                    Check(shell.LaunchText == "Launch anyway", "button: and then it is as before");
                    shell.FlipVanilla();
                    Check(starts == 3 && shell.LaunchText == "Starting...", "button: a vanilla start is one too");
                }
            } finally { LiveBridge.KillOverride = kill; LiveBridge.CloseOverride = close; LiveBridge.CloseWaitMs = wait; }
        }
    }
}
