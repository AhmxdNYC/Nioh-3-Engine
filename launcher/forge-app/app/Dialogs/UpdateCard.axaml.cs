using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Forge.App.Dialogs;

public partial class UpdateCard : Card {
    public UpdateCard() => InitializeComponent();
    public UpdateCard(UpdateQuestion question) : this() {
        DataContext = question;
        AutomationProperties.SetName(this, "Update ready");
    }

    public UpdateChoice Result { get; private set; } = UpdateChoice.Launch;
    public override Control First => Beside.IsVisible ? Dismiss : LaunchNow;  // Enter updates nothing

    void Open(object? sender, RoutedEventArgs e) => Give(UpdateChoice.Open);
    void Update(object? sender, RoutedEventArgs e) => Give(UpdateChoice.Update);
    void AfterExit(object? sender, RoutedEventArgs e) => Give(UpdateChoice.AfterExit);

    void Give(UpdateChoice choice) {
        Result = choice;
        Close();
    }
}
