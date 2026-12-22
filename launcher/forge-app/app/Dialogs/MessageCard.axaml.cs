using Avalonia.Automation;
using Avalonia.Controls;

namespace Forge.App.Dialogs;

public partial class MessageCard : Card {
    public MessageCard() => InitializeComponent();
    public MessageCard(string title, string text) : this() {
        (Heading.Text, Body.Text) = (title, text);
        AutomationProperties.SetName(this, title);
    }

    public override Control First => Ok;
    public override void Accept() => Close();
}
