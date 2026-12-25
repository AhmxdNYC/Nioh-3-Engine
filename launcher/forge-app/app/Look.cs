using System;
using System.Collections.Generic;
using System.Windows.Input;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Data.Converters;
using Avalonia.Media;
using Shrine;

namespace Forge.App;

/// <summary>Turns what the core says (an icon name, a tone, an action) into what is drawn and clicked.</summary>
public static class Look {
    public static readonly IValueConverter Icon = new FuncValueConverter<string?, Geometry?>(icon => string.IsNullOrEmpty(icon) ? null : Find<Geometry>("Icon" + icon));

    public static readonly IValueConverter MenuTone = new FuncValueConverter<Tone, IBrush?>(tone => Find<IBrush>(tone switch {
        Tone.Dim => "textDim", Tone.Accent => "accent", Tone.Good => "okText", Tone.Warn => "warnTag", Tone.Danger => "errorText", _ => "text"
    }));

    public static readonly IValueConverter ValueTone = new FuncValueConverter<Tone, IBrush?>(tone => Find<IBrush>(tone == Tone.Dim ? "textDim" : "accent"));

    public static readonly IValueConverter HasSwatch = new FuncValueConverter<int, bool>(swatch => swatch != ForgeColors.None);

    /// <summary>What a colour of a mod looks like now.</summary>
    public static readonly IValueConverter Swatch = new FuncValueConverter<int, IBrush?>(swatch => swatch == ForgeColors.None ? null : Theme.ThemeLoader.Picked(swatch));

    /// <summary>A long list as one text with a line for each.</summary>
    public static readonly IValueConverter Lines = new FuncValueConverter<IEnumerable<string>?, string>(lines => string.Join("\n", lines ?? []));

    public static readonly IValueConverter NeedsAttention = new FuncValueConverter<Tone, bool>(tone => tone is Tone.Warn or Tone.Danger);

    public static readonly IValueConverter Run = new FuncValueConverter<Action?, ICommand?>(run => run == null ? null : new Do(run));

    public static T Find<T>(string name) where T : class =>
        Application.Current!.TryFindResource(name, out object? found) && found is T it ? it
            : throw new InvalidOperationException("Nothing is called " + name + " in the theme or the icons.");
}
