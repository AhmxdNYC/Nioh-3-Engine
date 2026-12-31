using System;
using System.Globalization;
using System.Linq;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Media.Imaging;

namespace Forge.App.Views;

/// <summary>The charts of a mod: one picture at a time, fitted to the page or larger.</summary>
public partial class ChartView : UserControl {
    Shrine.ChartView? charts;
    int percent;  // 0 = fitted

    public ChartView() {
        InitializeComponent();
        Names.Picked += (_, at) => charts?.Pick(at);
    }

    // The core gives a new one after every change on the page.
    protected override void OnDataContextChanged(EventArgs e) {
        base.OnDataContextChanged(e);
        var before = charts;
        charts = DataContext as Shrine.ChartView;
        if (charts?.FilePath != before?.FilePath || charts?.ErrorText != before?.ErrorText) Load();
    }

    void Load() {
        var old = Picture.Source as Bitmap;
        Picture.Source = Read(out string? wrong);
        old?.Dispose();
        (Wrong.Text, Wrong.IsVisible) = (wrong, wrong != null);
        Scale();
    }

    Bitmap? Read(out string? wrong) {
        wrong = charts?.ErrorText;
        if (charts == null || wrong != null) return null;
        try {
            using var stream = charts.OpenPicture();
            return new Bitmap(stream);
        } catch (Exception error) {  // a damaged picture must not end the app
            wrong = "This picture cannot be shown: " + error.Message;
            return null;
        }
    }

    void ZoomClicked(object? sender, RoutedEventArgs e) {
        if (e.Source is not Button { Tag: string to } clicked) return;
        percent = int.Parse(to, CultureInfo.InvariantCulture);
        foreach (var button in Zooms.Children.OfType<Button>()) button.Classes.Set("on", button == clicked);
        Scale();
    }

    void Scale() {
        bool fit = percent == 0 || Picture.Source == null;
        Picture.Stretch = fit ? Stretch.Uniform : Stretch.Fill;
        Picture.Width = fit ? double.NaN : Picture.Source!.Size.Width * percent / 100;
        Picture.Height = fit ? double.NaN : Picture.Source!.Size.Height * percent / 100;
        Scroll.HorizontalScrollBarVisibility = fit ? ScrollBarVisibility.Disabled : ScrollBarVisibility.Auto;
    }
}
