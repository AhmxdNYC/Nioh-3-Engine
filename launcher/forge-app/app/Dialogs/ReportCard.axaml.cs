using Avalonia.Automation;
using Avalonia.Controls;
using Shrine;

namespace Forge.App.Dialogs;

/// <summary>"Report a problem". Only the Send button sends: Enter in the text is a new line.</summary>
public partial class ReportCard : Card {
    readonly ReportForm? form;

    public ReportCard() => InitializeComponent();
    public ReportCard(ReportForm form) : this() {
        DataContext = this.form = form;
        AutomationProperties.SetName(this, form.Title);
        // What had the keyboard is off while it sends, and Send stays off after it.
        form.Changed += () => { if (!IsKeyboardFocusWithin && form.CanClose && IsEffectivelyVisible) Done.Focus(); };
    }

    public override Control First => Problem;
    public override bool CanClose => form?.CanClose != false;
}
