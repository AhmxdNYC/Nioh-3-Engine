using Avalonia;
using Avalonia.Markup.Xaml;
using Forge.App.Theme;

namespace Forge.App;

public partial class App : Application {
    public override void Initialize() {
        ThemeLoader.AddTo(Resources);  // first: every style below looks its colors up by name
        AvaloniaXamlLoader.Load(this);
    }
}
