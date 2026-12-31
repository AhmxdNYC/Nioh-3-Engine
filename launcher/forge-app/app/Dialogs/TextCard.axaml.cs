using Avalonia.Automation;
using Avalonia.Controls;
using Shrine;

namespace Forge.App.Dialogs;

public partial class TextCard : Card {
    readonly ForgeTextQuestion? question;

    public TextCard() => InitializeComponent();
    public TextCard(ForgeTextQuestion question) : this() {
        DataContext = this.question = question;
        Input.Text = question.Text;
        Input.SelectAll();
        AutomationProperties.SetName(this, question.Title);
    }

    public string? Result { get; private set; }
    public override Control First => Input;

    public override void Accept() {
        string text = Input.Text ?? "";
        Wrong.Text = question?.Check?.Invoke(text);
        Wrong.IsVisible = Wrong.Text != null;
        if (Wrong.IsVisible) { Input.Focus(); return; }
        Result = text;
        Close();
    }

    void Typed(object? sender, TextChangedEventArgs e) => Wrong.IsVisible = false;
}
