# How to make an overlay

An overlay gets its size, position and opacity from `overlay_place.h`. You say once that it is one:

```c
#include "../common/overlay_place.h"
static const N3OvpSpec k_place = N3OVP_TEXT_PANEL("MyMod", "", "Size", "X", 830, "Y", 220, "Opacity");  // ini section, name, the keys, the usual place
static N3Ovp g_place = {&k_place};
```

1. **Read:** call `N3OvpLoad(&g_place, ini)` where the mod reads its ini, at the start and when the file has changed. It clamps the values.
2. **Draw:** `N3OvpPanel` gives the place and text size, `N3OvpAlpha` the opacity (for `N3StrokeWindowAlpha`). `N3OvpNew` says when to paint again. Do not read the ini in the drawing loop.
3. **Rows:** in the mod's test call `N3OvpRowsIn(&k_place, "manifest.ini", 0)` (`tests/overlay_rows_check.h`). If the rows are missing or different, it prints the ones to paste into `manifest.ini`. The menu's tab and Mod Forge then show them.
   A mod that draws its own page shows the rows there with `N3OvpLabel`, `N3OvpText`, `N3OvpHelp`, `N3OvpStep` and `N3OvpSet`. Its rows for Mod Forge stand in `mod/settings/catalog.json` (`N3OvpRowsIn(&k_place, "catalog.json", 1)`).

A mod with more than one overlay gives each a name (`"Boss numbers"`), which stands before the row's name. Not a text panel: fill in the `N3OvpSpec` yourself.

The default must be what is drawn today. A key that players have in their files keeps its name, range and meaning.
