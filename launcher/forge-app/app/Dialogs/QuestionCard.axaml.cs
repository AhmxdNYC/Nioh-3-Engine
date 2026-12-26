using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Styling;
using Forge.App.Views;
using Shrine;

namespace Forge.App.Dialogs;

public partial class QuestionCard : Card {
    public QuestionCard() {
        InitializeComponent();
        Words.ScrollChanged += (_, _) => Words.Focusable = Words.Extent.Height > Words.Viewport.Height + 1;  // only then it is worth a stop of the arrows
    }
    public QuestionCard(ForgeQuestion question) : this() {
        DataContext = question;
        Yes.Theme = Look.Find<ControlTheme>(question.Tone == Tone.Danger ? "DangerButton" : "PrimaryButton");
        AutomationProperties.SetName(this, question.Title);
        Clicks.SetSays(this, "Question");  // a title may name a mod as the player calls it
    }

    public ForgeAnswer Result { get; } = new();
    public override Control First => No;  // Enter changes nothing

    void YesClicked(object? sender, RoutedEventArgs e) {
        (Result.Yes, Result.Option) = (true, Option.IsVisible && Option.IsChecked == true);
        Close();
    }
}
