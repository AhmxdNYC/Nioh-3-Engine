# How to add a colour

A colour of a mod is one row and one call. The presets, a colour of the player's own (hue, saturation, brightness), saving, live
change and the row with its swatch in the mod menu and in Mod Forge come with it.

1. In the mod's `manifest.ini`:

       [Row]
       Type=color
       Label=Text colour
       Section=MyMod
       Key=TextColor
       Default=0
       Items=As it is
       Help=The colour of the text.

   `Items=` are the mod's own choices in front of the shared colours. The first one is what is drawn without a pick.

2. Where it draws (`common/color_live.h`; the last number is what it draws today, `0xAARRGGBB`):

       static ColorSlot s_text = COLOR_SLOT("MyMod", "TextColor", 1, 0);   // section, key, how many Items= of its own, Default=
       uint32_t c = ColorRgb(ColorLive(&s_text, ini), 0xFFFFFFFF);

   For a COLORREF, `ColorFlip` turns RRGGBB into BBGGRR.

Saved are the number of the choice (`TextColor`) and `TextColorHue`, `TextColorSaturation`, `TextColorBrightness`. The number counts the mod's own
choices first, so never add or remove one of those later.

One row for all colours of a mod: a further color row with `Sets=all` and `Items=Each its own,All off`. A pick there is written into every other color
row of the mod (their numbers, so the mod itself reads nothing new); changing one of them afterwards puts this row back to "Each its own".

The last choice, RGB, runs through all colours all the time. `ColorLive` gives the colour of this moment, so ask it at each draw. A mod that uses `ColorRead` keeps
the word and asks `ColorNow(word, GetTickCount())` as it draws.

A new preset for every mod: one line at the end of `k_color` in `color_calc.h`, then `py -I tools/gen_colors.py`.
