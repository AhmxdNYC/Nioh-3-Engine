using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using Forge.App.Views;
using Shrine;

namespace Forge.App.Dialogs;

public partial class IconCard : Card {
    public IconCard() => InitializeComponent();
    public IconCard(ForgeIconQuestion question) : this() {
        DataContext = question;
        AutomationProperties.SetName(this, question.Title);
        Clicks.SetSays(this, "Choose icon");
        Loaded += (_, _) => {
            foreach (var visual in this.GetVisualDescendants())
                if (visual is Button { DataContext: string icon } button && icon == question.Current) button.Classes.Add("on");
        };
    }

    public string? Result { get; private set; }
    public override Control First => Own;
    public override void Accept() => Give((Own.Text ?? "").Trim());

    void Clear(object? sender, RoutedEventArgs e) => Give("");
    void Picked(object? sender, RoutedEventArgs e) { if ((sender as Control)?.DataContext is string icon) Give(icon); }

    void Give(string icon) {
        Result = icon;
        Close();
    }
}
