// scream.h - [Scream]: an ally uses it (user 2026-12-31 12:16; his note on the Yamabiko of 2026-12-03: "the screem is a fantastic set up for other yokai to jump in as the player is completely immobilised"). Until now nobody knew that you
// were held: they came by chance or not at all.
// What a scream is, is in the data: a hit that goes round (radius up to 3.9 m), costs next to no HP and carries reaction 0x64 (hit row +0x14). Of all 570 move files only Ubume, Yamabiko and the mermaids have it (tools: look for that word).
// The Tsurara-onna has no scream, only a breath. Whether it got you: you go into a hit reaction while it lasts. A guard, a dodge, too far away = nothing.
// Then ONE of them hits you, after DelayMs, while you are held: whoever is free and reaches you with a move of his own; if nobody does, the nearest is called. Not if somebody swings at you already. Once in RestMs, so that two of them cannot hold
// you for good. In a run (Roguelike) nobody starts at a stunned player (stun.h): off there. Pure part: tests/ai/scream_test.c.
#pragma once
#include <stdint.h>
enum { SX_HOLD_MS = 1600, SX_NEAR = 460 };   // so long after it got you he may still come; from there it can reach you
typedef struct { uint32_t file; uint16_t act, from, to; } SxRow;   // frames in which it hurts
static const SxRow kSx[] = { {0x1CC7B723u, 0x4E30, 44, 143}, {0x1CC7B723u, 0x4E31, 44, 143}, {0x1CC7B723u, 0x4E32, 58, 153}, {0x1CC7B723u, 0x4E4B, 80, 159}, {0x1CC7B723u, 0x4E4C, 70, 189}, {0x1CC7B723u, 0x4E4D, 138, 197},   // Ubume
    {0x61A5D7A6u, 0x4E57, 51, 191}, {0x61A5D7A6u, 0x4E69, 51, 191} };   // Yamabiko
static int SxIs(uint32_t file, uint32_t act, float fr) { for (int i = 0; i < (int)(sizeof kSx / sizeof kSx[0]); ++i) if (kSx[i].file == file && kSx[i].act == act) return fr >= (float)kSx[i].from && fr <= (float)kSx[i].to + 4.0f; return 0; }
static int SxFile(uint32_t file) { return file == kSx[0].file || file == kSx[6].file; }
typedef struct { uint64_t t, rest; int held; } SxState;
enum { SX_NONE = 0, SX_GOT = 1, SX_GO = 2 };
// scream: one of them is at it near you; react: you are in a hit reaction. GOT once when it catches you, GO as long as somebody should come (SxDone ends it)
static int SxStep(SxState* s, int scream, int react, uint64_t now, int delayMs, int restMs) {
    if (!react) { s->t = 0; s->held = 0; return SX_NONE; }
    if (!s->held) { s->held = 1; if (scream && (!s->rest || now - s->rest >= (uint64_t)restMs)) { s->t = now; return SX_GOT; } }   // the reaction must begin in the scream: a blow before it was somebody else's
    return s->t && now - s->t >= (uint64_t)delayMs && now - s->t < SX_HOLD_MS ? SX_GO : SX_NONE; }
static void SxDone(SxState* s, uint64_t now) { s->t = 0; s->rest = now; }
