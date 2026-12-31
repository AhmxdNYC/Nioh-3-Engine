# Outfits: "Show on any armor"

One switch on the Outfits tab. While it is on, the outfits that are on show on the player whatever armor is equipped, slot by slot.
Gear, stats and the save are not touched. Off (the default) = exactly as before.

## What the game does (static reading, 3.00.02; 3.00.01 is the same; 2.02 has the same functions and rules, with other addresses and the sex at +AC98)

- `34690C(comp)` dresses the local player: it calls `3482F8(block, style)`, which fills the character's own "visual block"
  (`comp + 590h`) from the save: equipped items of both styles, and the appearance words (`block + 1F00h + set * 50h`, u16 item ids,
  the armor slots at 20h..27h). Every look rebuild goes through it: loading, changing gear, dying, changing style.
- `302EB8(block, slot, male, ..)` picks each armor model: an appearance word that is not 0 wins, also over an empty slot; otherwise the
  equipped item. The item gives one look per sex. Body masks are made from the models that were really loaded, so they follow.
- Story scenes that take the armor off set four flags in the block (`+1FA0h`..); the words do not count then, and we leave that alone.
- The block is a copy. Nothing writes it back to the save. (One scripted scene, `1CBAC24`, bakes its words into items in memory, as it
  does with the game's own appearance change.)
- Only the local player and copies of him come through `34690C`. Bosses, summons and other players do not.

## Where the player is shown (static reading; the title and the viewer are not yet seen in the game)

| Place | Figure | Look filled by |
|---|---|---|
| World, status and equipment screen, photo mode | the player himself | `346940` |
| Title and main menu (`TitleMode`, `1E54C88`) | its own, player index 0, made when the save is read | `346940`, once |
| Character editor (`1E54B94`) | its own, player index 0 | `346940` |
| Character viewer (window of `21BD0C8`, list id 64h = the player) | its own, no player index (`242136C`) | `21BD58A`, once |
| Save slots, loading screens | none | - |

- A normal pick is in the save's words, so every one of these shows it.
- The page's On / Off for normal picks is our record checked against the loaded save (`outfits::KeepShown`): a piece is On only when its
  item id is in the save's words of both styles. After leaving the game without saving, or in another save, it says Off.
- The title's figure is filled once. It has the outfit when our table is ready by then; it is not dressed again. The log line
  "first look of the player since the start" says how many words were ours.
- About 11 other places call the fill for a temporary block on the stack (gear menus compare before and after). No figure: not ours.

## What we do

- **Two patches**: the calls at `346940` and, for the character viewer, `21BD58A` go to our function. It runs the game's fill, then puts the outfit's item ids into the block's
  words, for both styles. The game does the rest. Installed when the switch is first on; it passes through while the switch is off.
- **Never the save**: today's picks write the save's own appearance words. While the switch is on, picks change our table and our record
  (`Nioh3Outfits.state`, `any=` lines) only. Words from earlier picks stay in the save and count again when the switch is off.
- **Per sex**: an outfit slot counts for a sex only when an armor's look *for that sex* is one the outfit provides whole. Otherwise the
  slot stays as equipped, and the menu says so. So a female outfit never shows a male body with the wrong pictures.
- **Two outfits on one slot**: the one turned on in the Outfits tab; before any choice, the first of the list. One outfit per slot, so
  turning one on turns the other off there. A slot whose outfit was turned off shows the equipped armor.
- **Refresh**: a change rebuilds the look once, through the tab's existing gate (in the field, no menu, not loading). The worker
  compares the block with the table twice a second, so a look filled before the tables were readable is put right once.
- **Online**: nothing is added while connected, like the rest of the mod. It comes back afterwards.
- **The viewer's call** has its own pattern and must call the same fill with the same offsets. If it is missing, only that figure stays plain.
- **Finding it**: four byte patterns (fill, its callee, the reader of the words, the reader of the sex). They must agree with each other
  and with the look component the mod already finds. If one is missing, only this switch is off, with one log line.
- Outfits converted from Nioh 2 are ordinary outfits of the same list: no special case.

The switch is `AnyArmor` in `Mods/Outfits/Nioh3Outfits.ini`, `[Outfits]`: a row on the Outfits tab and in Mod Forge (catalog.json).
