# Mod combos: add one yourself

A mod combo is an optional bonus the player gets when two mods are both on. Boss Rush with Weather: random weather for each fight. Without
the partner your mod works as before, just without the bonus.

You add **one line in your manifest and one call in your mod**. Everything else comes by itself: Core lists the combo, the Mod Combos tab shows
it with a switch of its own, the Mods page and Mod Forge show it at both mods. You change nothing in Core, in Mod Combos or in the partner.

**Everything the player can set about a combo is on the Mod Combos page, and only there** (the project owner's rule). Your mod's own page has no
row for it. How: "Settings of a combo" below.

## Example

A made-up mod "Rain Colors" that takes the colour of the rain from a made-up mod "Rain". Replace both names.

**1. `mod/raincolors/manifest.ini`**, in `[Mod]`:

```ini
Name=RainColors
Combo=Rain|rain gets the colour you picked
```

The partner is its `Name=`, not the name people see. The text says what the player gets: ASCII, at most 64 letters. At most 4 lines per mod.

**2. In your code**, where you use the bonus:

```c
#include "../common/combo_bind.h"
#include "../shared/abi/rain_abi.h"   /* the partner's service: N3RainSvc, N3_RAIN_SVC */

static void RainTick(const Nioh3CoreApi* core) {   /* every frame */
    static N3ComboSlot slot;
    const N3RainSvc* rain = (const N3RainSvc*)N3ComboBind(&slot, core, "RainColors", "Rain", N3_RAIN_SVC, 1, GetTickCount64());
    if (!rain) return;                             /* no bonus now: do what you do without the partner */
    rain->set_color(g_color);
}
```

`1` is the lowest version of the service you can use. `core` is what `Nioh3Mod_Init` gave you.

## Settings of a combo

A combo has something to adjust, or should be off until the player wants it? Give your manifest a normal `[Row]` with one line more, `ForCombo=`:

```ini
[Row]
Type=toggle
Label=Coloured rain
Section=Rain
Key=Colored
Default=0
ForCombo=Rain
Help=The rain gets the colour you picked. Only the look.

[Row]
Type=slider
Label=Colour strength (%)
Section=Rain
Key=Strength
Default=100
Min=10
Max=200
Step=10
ForCombo=Rain
```

- The rows are shown on the Mod Combos page below their combo, in the game and in Mod Forge, and nowhere else. No other file to change.
- The value is in **your** mod's `Ini=`. Read it there as any other setting, and read it again about every second (`IniPollMs=`), so a change works at once.
- The first `toggle` is the combo's own switch on the page. `Default=0` = the combo starts off. Without a toggle the combo starts on and Mod
  Combos keeps the switch.
- Types: `toggle`, `slider`, `list`. `ForCombo=` names the partner of one of your own `Combo=` lines.
- Without Mod Combos nothing is lost: your mod goes on reading its ini, so the last choice stays, and a new player gets your defaults.
- You move a setting that was on your own page: keep `Section=` and `Key=`, then the player's value stays.
- Do not draw such a row in a page of your own (`page_kit.h`), also not as a hint.

## Rules

- **Ask every time and never keep the pointer.** `N3ComboBind` gives NULL when the partner did not start (yet) and when the player
  has switched the combo off. That is how the switch works at once, also in the middle of a fight. The call is cheap.
- A partner the player switches off while the game runs stays loaded. Its service then answers with "nothing" (no rank, no form, refused): the
  partner's header says how. Treat that like NULL.
- **Put back what you changed** when the answer turns to NULL: a colour, the weather, a camera.
- Write both names as text in the call, as in the manifests.
- Two partners = two lines and two calls, each with a slot of its own.
- You already have the partner's service from somewhere else: ask only for the switch with
  `N3ComboIsOn(&slot, core, "RainColors", "Rain", GetTickCount64())`.
- The partner has no service for what you need? Then the partner must offer it first (a header in `mod/shared/abi/`), as a change of its own.

## Check it

`mod\raincolors\build.bat` and `mod\n3engine\build.bat` compare the manifests with the code. They stop with one line that says what to do when
the `Combo=` line has no call, or a call has no `Combo=` line. They also stop when a row outside the Mod Combos page is about a combo: a row that
names the other mod, a second row of a combo's key, or `ForCombo=` without its `Combo=` line. A row of a combo that names neither mod cannot
be found this way: put it under `ForCombo=` yourself. For the first check alone: `py -I mod\n3engine\tests\test_mod_combos.py`.

In the game: open the Mod Combos tab. Your combo is there with its text. Switch it off and on.

## The project owner says yes to a new combo

Two mods are only linked when the project owner wants it, so a commit with a new `Combo=` line needs their yes:

1. Open an issue or a draft pull request without the `Combo=` line: which two mods, and what the player gets.
2. After the yes, add the line, and an entry for each link it brings in `tools/arch/mod_links.json` (`py -I tools/arch/arch.py check` prints them).
   The commit message needs a line of its own: `User-approved: <what the owner wrote>`.

With the project's git hooks installed, such a commit is refused until the line is there. **Never write it before the owner has said yes.** If
you sent the commit without it, the owner can still approve it in the pull request with a commit of their own.

## A mod outside this repository

The same works for a DLL of your own in `Mods\<YourMod>\`: the `Combo=` line in the `manifest.ini` next to it, and `combo_bind.h` with the
headers it includes (`mod/common/tool_bind.h`, `mod/shared/n3modules.h`, `mod/shared/abi/n3svc.h` and `combos_abi.h`, `mod/n3engine/src/core_api.h`), keeping
the folders. Your DLL needs `Nioh3Mod_Init` and Core API 4. Without these headers, ask Core directly:

```c
const N3CombosApi* c = (const N3CombosApi*)core->svc_get("combos", 1, NULL);
const volatile long* on = c ? c->flag("RainColors", "Rain") : NULL;   /* once; stays valid */
if (!on || *on) { /* the bonus, if the partner's service is there */ }
```
