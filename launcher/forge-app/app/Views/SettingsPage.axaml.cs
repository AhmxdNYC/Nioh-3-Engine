using System;
using System.Collections.Generic;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Shrine;

namespace Forge.App.Views;

public partial class SettingsPage : UserControl {
    const double Narrow = 800;

    Shrine.SettingsPage? page;
    HashSet<object> dim = [];
    string? opened;

    public SettingsPage() {
        InitializeComponent();
        ArrowKeys.LineByLine(PageNav);
        Sections.Picked += (section, _) => page?.PickSection(section.Id);
        List.ContainerPrepared += (_, e) => e.Container.Classes.Set("dim", List.Items[e.Index] is { } item && dim.Contains(item));
        SizeChanged += (_, e) => Classes.Set("narrow", e.NewSize.Width < Narrow);  // then the sliders make room for the names
    }

    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        if (page != null) page.Changed -= Draw;
        page = DataContext as Shrine.SettingsPage;
        if (page == null) return;
        page.Changed += Draw;
        Draw();
    }

    // One long list of headings and rows: only that way the list can leave out what is not on screen.
    void Draw() {
        dim = [.. page!.Groups.Where(g => g.OffNote != null).SelectMany(g => g.Rows)];
        List.Show([.. page.Groups.SelectMany(g => g.Title == null ? g.Rows : g.Rows.Prepend<object>(g))]);
        List.Classes.Set("told", page.OffNote != null);  // the page says it already, not every section again
        foreach (var line in List.GetRealizedContainers()) Shade(line);
        string? now = page.Nav.SelectMany(n => n.Pages.Prepend(n)).FirstOrDefault(n => n.Selected)?.Id;
        if (now == opened) return;
        opened = now;
        Dispatcher.UIThread.Post(() => PageNav.GetVisualDescendants().OfType<Button>().FirstOrDefault(b => b.Classes.Contains("on"))?.BringIntoView(), DispatcherPriority.Loaded);
    }

    void Shade(Control line) => line.Classes.Set("dim", List.ItemFromContainer(line) is { } item && dim.Contains(item));

    /// <summary>Lights up these settings. The first one comes onto the screen and gets the keyboard.</summary>
    public void Light(IReadOnlyList<string> ids) => Dispatcher.UIThread.Post(() => {  // after the page has changed
        if (page != null) List.Light([.. ids.Select(id => page.Groups.SelectMany(g => g.Rows).FirstOrDefault(r => r.Id == id)).OfType<object>()]);
    }, DispatcherPriority.Loaded);

    void ChoicePicked(object? sender, int index) => ((sender as ChoiceBox)?.DataContext as SettingRow)?.Pick(index);

    static ValueBox TextBeside(ValueSlider slider) => ((Panel)slider.Parent!).Children.OfType<ValueBox>().Single();

    void SliderMoved(object? sender, EventArgs e) {
        if (sender is ValueSlider { DataContext: SettingRow row } slider) TextBeside(slider).Text = row.TextOf(slider.Value);
    }

    void SliderLetGo(object? sender, EventArgs e) {
        if (sender is not ValueSlider { DataContext: SettingRow row } slider) return;
        row.SetNumber(slider.Value);
        slider.SetCurrentValue(Avalonia.Controls.Primitives.RangeBase.ValueProperty, row.Number);
        TextBeside(slider).Text = row.Text;
    }
}
