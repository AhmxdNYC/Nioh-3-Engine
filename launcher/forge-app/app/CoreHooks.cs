using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using Forge.App.Dialogs;
using Shrine;

namespace Forge.App;

/// <summary>The two questions the core asks while it starts the game (LaunchGuard in UpdateCheck.cs). Set once, before the core does anything.</summary>
public static class CoreHooks {
    public static void Install(UiThread ui, DialogService dialogs) {
        LaunchGuard.AskUpdate = (updates, gameHasStarted) => Word(ui.Wait(() => dialogs.AskUpdate(Question(updates, gameHasStarted)), UpdateChoice.Launch));
        LaunchGuard.Warn = text => ui.Wait(async () => { await dialogs.Warn("Nioh 3 Mod Forge", text); return true; }, false);
    }

    public static UpdateQuestion Question(DualUpdateStatus updates, bool gameHasStarted) {
        var there = new[] { ("Mod Suite (Engine Fix)", updates.ModUpdate), ("Nioh 3 Mod Forge", updates.ForgeUpdate) }.Where(u => u.Item2 is { UpdateAvailable: true });
        IEnumerable<string> notes = updates.ModUpdate is { Highlights.Count: > 0 } mods ? mods.Highlights : updates.ForgeUpdate?.Highlights ?? [];
        return new UpdateQuestion([.. there.Select(u => u.Item1 + ": v" + u.Item2!.InstalledVersion + " → v" + u.Item2.LatestVersion)], [.. notes.Take(4)], gameHasStarted);
    }

    // The words LaunchGuard.RunLaunchWrapper knows.
    static string Word(UpdateChoice choice) => choice switch {
        UpdateChoice.Open => "open", UpdateChoice.Update => "update", UpdateChoice.AfterExit => "after-exit", _ => "launch"
    };
}
