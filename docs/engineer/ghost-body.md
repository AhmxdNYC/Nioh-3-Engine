# A second body for "Show me" (Combo Trials)

Question: can the ghost be a really summoned character with the player's body, clothes and weapons?

**Verdict: yes. The game makes the body, dressed like the player.** It has not been seen performing a trial yet.

What the game tests of 23 December showed:

| Test | Result |
|---|---|
| try/128 | 0x2F4D5 came after 16 to 31 ms with all 20 of the player's models, player number -1, his side. Our own model check refused to show it (section 4a) |
| `9725bbf8e` | A copy with the player's **own** number (100), the kind November had, came with only 10 of 20 models and health 0 / 0: dropped. 0x2F4D5 came with all 20, stood visible and dressed next to him, and was removed cleanly. But: no head, swords not where they belong, one pose, one loose piece flying. The log: the bones drawn were 29.0 away from the poses written into it and 0.0 from its own animation, and see-through was set back by the game |

So poses are not accepted: the game draws its own animation. Therefore he does the recorded **actions** himself now, and none of his models is touched.

Addresses are 3.00.02, read from the code, 2.02 in brackets where a note or the mod already used it. A mod must find them by pattern.
Marks: *read* = seen in the code, *live* = proven in the game by an older feature, *guess* = not proven.

## 1. The game's own copies of the player

| What | Where | Mark |
|---|---|---|
| **Character 0x2F4D5, the player's double.** Its parameter row is the same as the player's (character 100) in every column of our table; the two are the only members of that group | character parameter table | read |
| It gets the player's **look**: the appearance class `22E7144` takes the local user's active look (`56ADF0`, from `[4EB50D0]+0x6A68`) for a character whose row has the same flag as the player's, unless the request's type field `+0x114` is 0 or 1 (its default is 2). An owner's look is copied only when the owner is **not** the local player (`3C2FB0`, at `3C41DC`), so not for us | `22E7144` | read |
| It gets the **equipment** of its owner: `231DCC0` copies the block at `[owner+0x3A0]+0x590` by value, then `258568` -> `7949CC` works the clothes and weapons out of it | `8A2EB0` (65A8A8), at `8A313A` | read |
| About 25 other places know this character and ask its owner instead (opacity `219684`, weapon form `32CC84`, skills `3016C0`, ...) | compares with `2F4D50` | read |
| **The Mujina** (character 0xAB90E) copies the player in a scene in the same way: look at init, equipment slot by slot, then `7949CC` and `1F68D4` | `2645240` | read |
| There is a script command `Character::CopyEquipmentFromPlayerToEnemy` that does the equipment part for any character | `260FCBC` | read |

So the look and the equipment are **copies**, not memory shared with the real player.

What the game itself uses 0x2F4D5 for was not found (the character number comes from data, not from code).

## 2. How to summon it

1. Load the character's files: `3C19EC(0x2F4D5, 2, 0)` (3F9E58, *live* for bosses), wait for `entry+0x2C8`; give the reference back at the end.
2. Fill a spawn request: `709A7C(&request)` (683FE4) sets the defaults. Then: `+0` character 0x2F4D5, `+4` 0 (the game picks a free number from 5000 to 9000), `+0x10` place,
   `+0x20..+0x5F` turn, `+0x60` side, **`+0x80` the player's own key (his first 8 bytes)**.
3. `709A1C(&request)` (683F74) queues it. The game builds the character itself when it is safe.
4. Find it in the actor table by its number, check it on every tick.
5. Remove it only by the game's own queue, `708C98` (681E9C, *live*).

`CreateDynamic` (1C0C5E0), which Training uses, is **not** enough: its request has no owner key, and without that there is no equipment. Its owner is only a placement number.

`request+0x149` stays 0xFF: then the double is not entered in the player's own list of helpers (`70BAC0` is skipped).

## 3. Making it harmless

The game's scripts have a switch for each of these. The fields below are what those commands write (*read*):

| Wanted | Script command | Field |
|---|---|---|
| cannot be hit | `Character::SetNoHitInvincible` | `[[chr+0x3B0]+8]+0xEB5 = 1` |
| takes no damage | `Character::SetNoDamageInvincible` | `[[chr+0x3B0]+8]+0xEB4 = 1` |
| does not push or block | `Character::SetNoPushFlag` | `[chr+0x3C0]+0x124 = 1` |
| no lock-on | `Character::SetNoLockonFlag` | `chr+0xB3BC = 1` |
| left out by neutral characters | `Player::SetNoTargetByNeutralSide` | `chr+0xAD4D = 1` |
| does not act on its own | `6F4394` (668D74, *live*) | `[[chr+0x3B0]+0x50]+0x15A4 = 0` and three more. The game test showed that the double **does** have this object, so it is turned off, and again (at most every 100 ms) when the game has turned it on |

**His blows are real.** He starts attacks now, and no switch of the game for "his hits do nothing" was found. The place where the game sets a hit up is owned by the Frames tool's hook; using it would be a new
link between mods. So: with an enemy alive within 30 m he is not summoned (the drawn ghost shows the trial), and he goes when one comes. He is on the player's side, so he should not hit him (*guess*).
**Open:** a boss may still turn to it. The switch above is only for neutral characters. The double stands on the player's side, as Training's owner = player case does.

## 4. How it plays the trial

**First way, tried and dropped: the recorded poses**, written into his skeleton at the moment that works for the drawn copies (hook on `7219CC`). The game draws its own animation all the same (*live*, see above).

**Now: the recorded actions.** A recording keeps the number of each action and when it began (`[control+0xE8]`, first number; the same the Frames tool follows). `70D0F0(control, action, 0, 0)` (66C4A8) starts one on
the double at the same moment; *live* for the player in Training, and in November for one action of a copy. The rules:

* An action he is in already, because the last one goes over into it by itself, is not begun again. The same action twice in a row is.
* When an action begins and he is more than 60 cm off the recorded way, or turned by more than 20 degrees, he is put right first (`1C27010`, the call that also puts the player back to the start of a try). Never in between.
* Of several that are due in one frame only the last one counts.

*Guess* until seen: that every action of the player exists for 0x2F4D5 (its parameters are the player's), that the swords come into his hands with them, that the head is there when nobody touches the models, and that a direct
start is not held back by "does not act on its own". Sound and effects come with the actions.

**Items:** an action that uses an item could use one of the player's: about 25 places in the code ask the double's owner. The log compares his Ki and everything he owns before and after.

What November taught about the second way: a body that is not the local player drops queued actions while `[[chr+0x3B0]+0x50]+0x1ED1` is 0 (`2F6ED8`); a fix that keeps it at 1 (`d46bc06bf`) was never proven. Item use through
`1178DF0` worked for one copy. An action that is started directly (7D0, stand) worked. The body must not be put next to the player in every frame, or it slides along with him (`eaafeaf16`).

**Never fade it to 0.** With `+0x248` at 0 the game takes the models of a summoned character away for good (`41d9078d6`). Nothing is faded now: he is solid.

## 4a. What hangs on his back and hips

The game carries what he wears in two ways. Clothes: `4D5A40` copies the bones both skeletons have (`176940`, from joint 1 on) and puts the model where the parent of the first copied bone is. Of the 19 worn models of the test 3 were
like that, 0.0 away from the place worked out. Six others are small (2 to 16 bones) and hang on him: 118 to 123 cm above his root, which is where the check expected them, because their first joint
number is also one near the root of the body. The distance logged is exactly the height above the root (model 1: 23445 - 23322 = 123, gap 122.9). Which code hangs them there was not found; that they are the
sheathed swords and the things at the hip is a *guess*. One more (579 bones, at 0 0 0) is not placed at all, and nine have no skeleton.

So the check was wrong, not the models. The hanging ones are kept with the trial now, each with its own place and pose, as a weapon in the hand is, and go with the ghost: also with the drawn one. A trial recorded before
has none of that: its ghost comes without them. For the summoned body all this does not matter any more.

## 5. Risks

| Risk | What the code says |
|---|---|
| **Save** | See section 5a |
| **A second "player" in lists** | Player lists use `chr+0xAB94` (0 = the local player) and `1A2234(0)`. The double's is **-1**: it comes from `request+0x64`, which `709A7C` sets to -1; the only other writer is `4F34B0`, and `8A2EB0` calls it only when that field is not -1 |
| **Camera** | It follows `1A2234(0)`, the real player. Not touched |
| **Online** | Not traced. The feature refuses to start unless the game is offline, and stops at once otherwise |
| **Shared equipment memory** | None: copied by value (section 1) |
| **Player gone while it is there** | It holds its owner by the game's weak reference (`8A38CC`). It is removed with him anyway |
| **HUD** | An ally's bar over it was not looked for |
| **Load time** | The files of the double may have to load at the first use. Until it is there, the player waits; after a few seconds the drawn ghost shows the trial instead |

## 5a. What the save code sees of the double

What was read: the writers of the save sections, and from the creation of a character every function that touches the user data block the save is made of (`[4EB4DA0]`, `[4EB50D0]`, `[4EB50B8]`), four calls deep (the trophy functions: five).
**Not** read: everything the character does in each frame of its life, and every caller of the two trophy functions. So the game test compares a save (section 7).

| Question | Answer | Mark |
|---|---|---|
| Does the save write characters? | No. The section writers (`1131D70` player, `11242D0` equipment, `112DFA0` inventory, `112B4F0`, `113B6C0`) write the user data block. None of them goes through the list of characters or asks for the player's character | read |
| Is the double entered as a helper or summon? | No: `70BAC0` is skipped because `request+0x149` stays 0xFF | read |
| Equipment | Copied out of the player's (`231DCC0`), nothing goes back. `793D50` writes to the user data only for player 0 | read |
| Items | The double has its own copy of the equipment block. Whether an action that uses an item takes one of the player's was not traced: compared in the log | open |
| What creating a character writes | One number at most: `34694C` counts up the running number for new item records. Only for a character with `+0x106` set. Harmless, it happens for ordinary characters, too | read |
| `7371AC` (a flag for "looks changed", saves the shortcut choice) | Only on the way with a placement and a fourth argument that is 0 here; not reached | read |
| Trophies, kills, summon counts | No call path from the creation to `71D164` (unlock) or `71DABC` (progress) was found, five calls deep; the one hit of the search (`6F5881`) is no call. The trophy step looked at (`1CB982C`) asks for `+0xAB94` = 0 first. The double is removed, not killed, so no death should be counted. The 18 and 15 callers were not all read | read / guess |

**So: no write of the player's data was found, but this is not a proof.** Until a game test with saving blocked, and then one with a copied save, has shown the same, the switch stays off.

## 6. What is built

`mod/combotrials/ct_double.h`, **off**: only with `SummonedGhost=1` under `[Test]` in `Nioh3ComboTrials.ini`. There is no menu row, and the shipped ini does not mention it. Offline only.

* He does the recorded actions (section 4). A trial recorded before that has none: the drawn ghost shows it. The ghost file has version 3 now; version 2 is still read.
* It is removed by a Core tick of its own, which does not need the trial, the feed or the mod to be on. The show has to ask for it in every frame; one second without that and it goes.
* It is told apart from the player by player number -1 and a number from 5000 up, checked again each time before it is removed.
* Not found, files not loaded, none in 6 s, an enemy near: the drawn ghost shows the trial. Gone in the middle of the show: the show is over, he does not begin to do it himself. One that comes up to 30 s late is removed at once. If the game has a double of its own there, ours is not summoned and that one is not touched.

Tested with stand-ins (`ct_mod_test ghost`): the end, a button, the mod menu, a hit, death, leaving the trial, the mod turned off, frames that stop, the title, another character at the same address, files or character that never come, one that comes late; each action once and in time, one that follows by itself, one the game does not take, the same one twice, enemies near, far, dead and on his side, an old recording.

## 7. The test in the game

**Before:** saves backed up and saving blocked. No shrine, no save while it runs. A quiet place on flat ground, no enemies. In the ini: `[Test]` and below it `SummonedGhost=1`.

1. Record a **new** short trial (old ones have no actions), weapon drawn, 3 to 6 s, no items. Then "Show me".
2. Look: head? Swords in his hands? Does he do the moves, at the right time? Solid? Anything flying off? Is there an ally bar or a marker?
3. "Show me" again and press a button in the middle. Then again with the mod menu, and with the mod turned off on the Mods page. It must be gone each time.
4. "Show me", then walk through it (this also ends it: look at the moment before), and try to lock on.
5. "Show me", and while it runs leave to the title. No crash; then load and do step 1 once more.
6. Then with an enemy in sight: the drawn ghost must come instead of him.
7. Last, with a copied save: note the equipment, items and trophies, show a trial, rest at a shrine, reload, compare.

| Log line | What it says |
|---|---|
| `double: possible; no hit +0x.., ...` | all places in the code were found (`not possible` = no) |
| `double: its files are there after N ms` | loading |
| `double: character N (0x..) asked for at x y z, side S, owner K, request R` | the request was taken |
| `double: here after N ms: charId 0x2F4D5, number N, side S (his S), owner key K, player number -1, ...` | it is there; **player number must be -1**, the sides the same |
| `double: targetable 0, can be hit 0, takes damage 0, pushes 0, acts on its own 0` | the switches, read back right after they were written |
| `double: N models of body and clothes (his N), N weapons (his N)` | is it dressed like him. "Weapons" are only what is in the list of things in his hands; it was 0 for both with swords drawn, so they are among the models |
| `double: not used, this trial was recorded without its actions` | record it anew |
| `double: begins, it does N recorded actions over S s` | it starts |
| `double: action 0x.. at N ms (now N), he was in 0x..; N cm off ..., turned by ..` | one line for each; `put right` = he was moved first |
| `double: action 0x.. was not taken, he is in 0x..` | the game did not do it |
| `double: his / its action, stance, weapon place`, then one line for each `his model N` and `its model N` | the same N is the same place of the equipment: what he has and it has not, what is "out of use" (a hidden helmet?), what is far from the body, opacity. The head and the swords are found by comparing these |
| `double: N of N actions had their time: ...; the player's Ki A -> B, his items as before` | the sum. `NOT as before` = stop using it |
| `double: an enemy is near (0x.., N cm)` | why it was not used, or went |
| `double: removed (why) after N ms`, then `double: it is gone` | both must be there each time |
| `double: gone by itself`, `it did not come in time (state 1 / 2 / 3)`, `it never came` | 1 = its files, 2 = the game did not make it, 3 = it was not dressed or not in its place |
