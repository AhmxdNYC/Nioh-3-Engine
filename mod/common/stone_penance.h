// stone_penance.h (common/, was training/: Training's +value row and the Style Meter's card label; pure logic, no game access) - human 2026-12-17: "Stone of Penance +value" auto-pick row.
// The game keeps ONE active Stone (state = [[exe+0x4EB40D0]], DLC2 v3.00.01): +0x7388 on, +0x7389 kind (2 Shogun / 3 Enlightened /
// 4 Nioh), +0x738C +value, +0x7390 Penitence, +0x7396 flag the shrine sets to (+value != 0), +0x7908 + kind*4 = the highest +value you
// offered the Stone at (the record). At a shrine the game lets you pick 0 .. record (shrine UI code at RVA 23B151E clamps to fn 23F88A0 = the
// record) and the "greater pain" option caps at 5 / 7 / 9 by kind (fn 241E130). Applying the Stone at a shrine restarts Penitence
// (fn 23FD014 clears the block). This file decides what the row may set; nothing here touches the game.
#pragma once
#include <stdint.h>

// The numbers above are those of 3.00.x (3.01.01: all + 0x10): the mod reads its own out of the game's code (stone_penance_read.h).
typedef struct { uint32_t on, kind, cur, pen, made, record; } SopOff;  // where the state keeps them; 0 = not known
// Every field known, and laid out as on every version so far: one block of 0x18 bytes in this order, the records behind it.
static int SopOffOk(const SopOff* o) {
    return o->on && o->kind == o->on + 1 && o->cur > o->kind && o->pen > o->cur && o->made > o->pen && o->made < o->on + 0x18
        && !(o->cur & 3) && !(o->pen & 3) && o->record > o->on + 0x18 && !(o->record & 3);
}

#define SOP_OFF (-1)
#define SOP_KINDS 3  // index 0 Shogun (kind 2), 1 Enlightened (kind 3), 2 Nioh (kind 4)

static int SopKindIndex(int kind) { return kind >= 2 && kind <= 4 ? kind - 2 : -1; }
static int SopKindMax(int kind) { return kind == 2 ? 5 : kind == 3 ? 7 : kind == 4 ? 9 : -1; }  // fn 241E130 (kind >= 5 = 99: unused)
static const char* SopKindName(int kind) { return kind == 2 ? "Shogun" : kind == 3 ? "Enlightened" : kind == 4 ? "Nioh" : "?"; }

// The highest +value the row may pick for this Stone. human 2026-12-17: "higher level cannot be selected" -> any +value up to the
// Stone's own cap (Shogun 5, Enlightened 7, Nioh 9), not only up to your record (the record = highest +value you offered the Stone at, which
// the shrine picker uses). The record is never written. record / cur are kept for the display only.
static int SopLegalMax(int kind, int record, int cur) {
    (void)record; (void)cur;
    return SopKindMax(kind);
}

// Next menu value for Left (-1) / Right (+1) / A (0 = same as Right): OFF, +0 .. +legalMax, wrapping.
static int SopStep(int chosen, int dir, int legalMax) {
    if (legalMax < 0) return SOP_OFF;
    if (chosen > legalMax) chosen = legalMax;
    if (dir < 0) return chosen == SOP_OFF ? legalMax : chosen == 0 ? SOP_OFF : chosen - 1;
    return chosen == SOP_OFF ? 0 : chosen >= legalMax ? SOP_OFF : chosen + 1;
}

// What to write: -1 = nothing (row OFF, no Stone in use, unknown kind, or already at the value); else the +value to set.
static int SopTarget(int on, int kind, int cur, int record, int chosen) {
    if (!on || chosen == SOP_OFF || chosen < 0) return -1;
    const int lm = SopLegalMax(kind, record, cur);
    if (lm < 0) return -1;
    const int t = chosen > lm ? lm : chosen;
    return t == cur ? -1 : t;
}

// ---- What a +value does (human 2026-12-17: "tell exactly what they do in terms of HP, Ki and damage increase") ----
// The game's own Stone table (GameData+0xA70, /D4/4DA195F6..., 48 rows x 0x128): row = (+value u32 +0, group key u16 +0x124);
// multiplier = 1 + raw/10000 (fns 241CAE0 etc.). Raw columns shown: +0x04 HP, +0x08 attack = damage to you, +0x0C / +0x10 Ki (which one
// depends on an enemy flag). Group keys per Stone kind (fn 241D994): normal enemies / bosses.
static unsigned SopGroupKey(int kind, int boss) {
    static const unsigned k[3][2] = {{0x09B6, 0xACD5}, {0x7F94, 0x4510}, {0x21CB, 0xA33F}};  // Shogun, Enlightened, Nioh
    const int i = SopKindIndex(kind);
    return i < 0 ? 0 : k[i][boss ? 1 : 0];
}
// Multiplier in hundredths, rounded from the raw value (raw 14210 -> 242 = x2.42; raw 1750 -> 118 = x1.18).
static int SopHundredths(float raw) { const double r = raw / 100.0; return 100 + (int)(r < 0 ? r - 0.5 : r + 0.5); }
// One group: "HP x2.42, Ki x1.50, damage to you x1.35" (Ki as a range when the two Ki columns differ). raw[4] = HP, attack, Ki A, Ki B.
static int SopFmtGroup(char* b, int n, const char* who, const float raw[4]) {
    const int hp = SopHundredths(raw[0]), atk = SopHundredths(raw[1]), ka = SopHundredths(raw[2]), kb = SopHundredths(raw[3]);
    char ki[24];
    if (ka == kb) snprintf(ki, sizeof ki, "x%d.%02d", ka / 100, ka % 100);
    else { const int lo = ka < kb ? ka : kb, hi = ka < kb ? kb : ka; snprintf(ki, sizeof ki, "x%d.%02d-%d.%02d", lo / 100, lo % 100, hi / 100, hi % 100); }
    return snprintf(b, n, "%s HP x%d.%02d, Ki %s, damage to you x%d.%02d", who, hp / 100, hp % 100, ki, atk / 100, atk % 100);
}
// The whole line for +value v: "+9: Bosses HP x2.42, Ki x1.50, damage to you x1.35. Enemies HP x2.22, Ki x1.50, damage to you x1.18."
// haveB / haveE = 0 when that row could not be read (that group is left out; both missing = "not readable").
static int SopFormatEffect(char* b, int n, int v, int haveB, const float boss[4], int haveE, const float en[4]) {
    if (!b || n <= 0) return 0;
    b[0] = 0;
    if (!haveB && !haveE) return snprintf(b, n, "+%d: the game's multipliers are not readable here.", v);
    char g1[96] = "", g2[96] = "";
    if (haveB) SopFmtGroup(g1, sizeof g1, "Bosses", boss);
    if (haveE) SopFmtGroup(g2, sizeof g2, "Enemies", en);
    return snprintf(b, n, "+%d: %s%s%s.", v, g1, haveB && haveE ? ". " : "", g2);
}
