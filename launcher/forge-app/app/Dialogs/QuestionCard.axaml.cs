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
        Words.ScrollChanged += (_, _) => Words.Focusable = Even || Words.Extent.Height > Words.Viewport.Height + 1;  // only then it is worth a stop of the arrows
    }
    public QuestionCard(ForgeQuestion question) : this() {
        DataContext = question;
        if (Even) {  // equal buttons, and the keyboard starts on the words: Enter answers nothing
            Words.Focusable = true;
            Words.MaxHeight = 460;
            Buttons.HorizontalAlignment = Avalonia.Layout.HorizontalAlignment.Center;
            No.Width = Yes.Width = 200;
            Yes.FontSize = No.FontSize;
        } else Yes.Theme = Look.Find<ControlTheme>(question.Tone == Tone.Danger ? "DangerButton" : "PrimaryButton");
        AutomationProperties.SetName(this, question.Title);
        Clicks.SetSays(this, "Question");  // a title may name a mod as the player calls it
    }

    public ForgeAnswer Result { get; } = new();
    bool Even => DataContext is ForgeQuestion { Even: true };
    public override Control First => Even ? Words : No;  // Enter changes nothing

    void LinkClicked(object? sender, RoutedEventArgs e) {
        if (sender is Button { DataContext: ForgeFact { Link: { } link } }) (DataContext as ForgeQuestion)?.OpenLink?.Invoke(link);
    }

    void YesClicked(object? sender, RoutedEventArgs e) {
        (Result.Yes, Result.Option) = (true, Option.IsVisible && Option.IsChecked == true);
        Close();
    }
}
