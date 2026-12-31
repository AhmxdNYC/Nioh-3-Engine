using System;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media.Imaging;
using Shrine;

namespace Forge.App;

/// <summary>--shot: the window as a picture, as it is drawn now.</summary>
public static class Shot {
    /// <returns>What went wrong, or null.</returns>
    public static string? Take(Window window, string file) {
        try {
            double scale = window.RenderScaling;
            using var picture = new RenderTargetBitmap(PixelSize.FromSize(window.ClientSize, scale), new Vector(96 * scale, 96 * scale));
            picture.Render(window);
            ForgeStart.MakeFolderFor(file);
            picture.Save(file, PngBitmapEncoderOptions.Default);
            return null;
        } catch (Exception error) { return error.Message; }
    }
}
