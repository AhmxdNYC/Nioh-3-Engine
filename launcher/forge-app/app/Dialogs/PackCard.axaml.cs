using System.Linq;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Forge.App.Views;
using Shrine;

namespace Forge.App.Dialogs;

public partial class PackCard : Card {
    readonly ForgePackQuestion? question;

    public PackCard() => InitializeComponent();
    public PackCard(ForgePackQuestion question) : this() {
        DataContext = this.question = question;
        foreach (var mod in question.Mods)
            Choices.Children.Add(new CheckBox { Content = mod.Text + (mod.Detail == null ? "" : "  " + mod.Detail), IsChecked = mod.IsIn, Tag = mod.File, [Clicks.SaysProperty] = "Mod" });
        AutomationProperties.SetName(this, question.Title);
    }

    public ForgePackAnswer? Result { get; private set; }
    public override Control First => PackName;

    public override void Accept() {
        string name = (PackName.Text ?? "").Trim();
        var ticked = Choices.Children.OfType<CheckBox>().Where(b => b.IsChecked == true).Select(b => (string)b.Tag!).ToList();
        Wrong.Text = question?.Check?.Invoke(name, ticked);
        Wrong.IsVisible = Wrong.Text != null;
        if (Wrong.IsVisible) return;
        Result = new ForgePackAnswer { Name = name, Files = ticked };
        Close();
    }

    void Ungroup(object? sender, RoutedEventArgs e) {
        Result = new ForgePackAnswer { Name = question!.Name, Files = [], Ungroup = true };
        Close();
    }

    void Typed(object? sender, TextChangedEventArgs e) => Wrong.IsVisible = false;
}
