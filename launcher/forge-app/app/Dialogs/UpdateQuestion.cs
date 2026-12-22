using System.Collections.Generic;

namespace Forge.App.Dialogs;

/// <summary>GameHasStarted: asked beside the running game, so there is "after exit" and nothing to launch.</summary>
public sealed record UpdateQuestion(IReadOnlyList<string> Lines, IReadOnlyList<string> Notes, bool GameHasStarted);

public enum UpdateChoice { Launch, Open, Update, AfterExit }
