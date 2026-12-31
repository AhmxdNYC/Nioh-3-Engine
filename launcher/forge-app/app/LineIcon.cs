using Avalonia;
using Avalonia.Controls.Primitives;
using Avalonia.Media;

namespace Forge.App;

/// <summary>A line drawing in the middle of its box, whatever its shape. The line itself stays inside the box, like on Windows.</summary>
public class LineIcon : TemplatedControl {
    public static readonly StyledProperty<Geometry?> DataProperty = AvaloniaProperty.Register<LineIcon, Geometry?>(nameof(Data));
    public static readonly StyledProperty<double> LineProperty = AvaloniaProperty.Register<LineIcon, double>(nameof(Line), 1.6);

    public Geometry? Data { get => GetValue(DataProperty); set => SetValue(DataProperty, value); }
    public double Line { get => GetValue(LineProperty); set => SetValue(LineProperty, value); }
}
