using Avalonia.Controls;

namespace Forge.App.Views;

/// <summary>Every place the mods and Mod Forge use, to open or to copy.</summary>
public partial class FoldersView : UserControl {
    public FoldersView() {
        InitializeComponent();
        ArrowKeys.LineByLine(this);
        ArrowKeys.ToTheEnds(Scroll);
    }
}
