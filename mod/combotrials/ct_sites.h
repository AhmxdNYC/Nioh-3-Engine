// ct_sites.h - the places in the game's code this mod reads offsets from, as byte patterns (no game address anywhere in this mod).
// Each must match exactly once in the executable sections; every ?? is a field offset, read out of the match. Checked on the game dumps by
// tests/ct_patterns_test.py, which reads these lines. Where the stop counter is: ct_freeze.h.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../common/weapon_hand_calc.h"  // the stance and the weapon in hand (Boss Rush reads them too)
// May this follow-up move come now: it asks the character's input object, the second one when the first is not there.
static const char kCtInputPat[] = "4C 8B 4E ?? 66 89 4D 50 4D 85 C9 75 04 4C 8B 4E ??";
// The two questions of the input object: did input n go down in this frame, and is it NOT down.
static const char kCtPressPat[] = "4A 8D 04 21 48 85 9C C7 ?? ?? 00 00 E9 ?? ?? 00 00 48 85 9C CF ?? ?? 00 00 E9 ?? 00 00 00";
static const char kCtHeldPat[] = "4A 8D 04 21 48 85 9C C7 ?? ?? 00 00 EB 08 48 85 9C CF ?? ?? 00 00 0F 94";
// Where is front, for "stick forward / back / left / right": the angle of the character (or what it is turned to) plus an own one.
static const char kCtFrontPat[] = "48 8B 81 ?? ?? 00 00 48 85 C0 75 04 48 8B 41 ?? F3 0F 10 98 ?? ?? 00 00 33 FF F3 0F 58 99 ?? ?? 00 00";
// "This is the stick's direction now": the input object keeps the new angle and the last one.
static const char kCtStickPat[] = "8B 41 ?? F3 0F 11 49 ?? 89 81 ?? ?? 00 00 C3";
// How far the current move is, in 60ths of a second; and until when its next move may come: "this end of a window (-102) is the mark in the move's row".
static const char kCtFramePat[] = "0F B6 C2 F3 0F 10 44 81 ?? C3 CC CC 0F B6 C2 8B 44 81 ?? C3";
static const char kCtWindowPat[] = "66 83 F8 9A 75 09 0F BF 8A ?? ?? 00 00";
// Which follow-up the game took for the current move: "a move begins" keeps the last row of its list (+260) as the cause of this one (+290), eight bytes for each layer.
// And "may this follow-up come now": the up to three inputs a row asks for; FF and more = none.
static const char kCtCausePat[] = "4A 8B 84 E7 ?? ?? 00 00 4A 8B 8C E7 ?? ?? 00 00 48 89 45 CF 4A 89 8C E7 ?? ?? 00 00";
static const char kCtAsksPat[] = "8A 43 ?? 0F B7 4B ?? EB 15 41 3B FC 75 09 8A 43 ?? 0F B7 4B ?? EB 07 8A 43 ?? 0F B7 4B ??";
// ---- "Show me" (ct_show.h). The input object's update asks its own methods: what is down, then where the stick is.
static const char kCtUpdatePat[] = "40 53 48 83 EC 30 48 8B 01 48 8B D9 0F 29 74 24 20 0F 28 F1 FF 90 ?? ?? 00 00 48 8B 03 0F 28 CE 48 8B CB FF 90 ?? ?? 00 00";
// "What is down": the history of the last 16 states, noting this one in it and telling itself; the older press it takes instead, if any; keeping the answer.
static const char kCtRingPat[] = "48 8D BB ?? ?? 00 00 F2 0F 10 4D ?? 48 8D 55 ?? 48 8B CF 0F 29 74 24";
static const char kCtPushPat[] = "E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90 ?? ?? 00 00 48 8B 43 08 F6 00 02 0F 84";
static const char kCtLatePat[] = "48 8B D0 48 89 83 ?? ?? 00 00 48 8D 4C 24 ?? E8 ?? ?? ?? ?? 44 0F 28 4C 24";
static const char kCtPutPat[] = "FF 50 ?? 48 8B 03 40 8A D6 48 8B CB FF 90 ?? ?? 00 00 48 8B CB E8";
// "Where is the stick": the second call is the camera's angle.
static const char kCtCameraPat[] = "66 44 89 87 ?? ?? 00 00 E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 0F 28 C8 48 8D 4D ?? E8";
// ---- a body of its own (ct_double.h). "Fill in a request for a character" and "queue it"; the script switches "no damage" / "no hit" (three, one byte apart), "does not push",
// and "no lock-on" (the fourth of a row of small setters).
static const char kCtSummonPat[] = "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 33 F6 48 8B D9 48 89 31 E8 ?? ?? ?? ?? 0F 28 00";
static const char kCtQueuePat[] = "48 83 EC 28 4C 8B C1 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 ?? 48 81 C1 C0 0B 00 00 48 8D 54 24 38 E8";
static const char kCtHarmPat[] = "48 8B 41 08 88 90 ?? ?? 00 00 C3 CC 88 91 ?? ?? 00 00 C3 CC 48 8B 41 08 88 90 ?? ?? 00 00 C3 CC 88 91 ?? ?? 00 00 C3 CC 48 8B 41 08 88 90 ?? ?? 00 00 C3 CC 88 91 ?? ?? 00 00 C3";
static const char kCtPushOffPat[] = "4C 8B 82 C0 03 00 00 4D 85 C0 74 ?? 8A 41 08 41 88 80 ?? ?? 00 00 C3";
static const char kCtLockOffPat[] = "C2 00 00 CC CC CC CC CC CC CC CC CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3";
// The model's opacity, asked before an after image is made.
static const char kCtFadePat[] = "41 0F 2F B5 ?? ?? 00 00 73 ?? 41 0F 2F 75 04 73 ?? 45 38 A5 ?? ?? 00 00";
// ---- the ghost (ct_ghost.h). What it hooks is in common/rvas_gen.h. "Make a copy of this model"; a copy's age, and how long one record of it is.
static const char kCtCopyPat[] = "48 89 5C 24 08 57 48 83 EC 20 8A 44 24 50 48 8B D9 48 8B 7C 24 58 88 41 25 48 8B D7 F3 0F 11 49 18 F3 0F 11 51 1C F3 0F 11 59 20 C6 41 24 01";
static const char kCtAgePat[] = "F3 0F 58 47 14 F3 0F 11 47 14 48 83 C7 50";
// "The pose jumped": how long a frame is, times ten, and with that the copy's cloth is settled anew before it is drawn.
static const char kCtSettlePat[] = "E8 ?? ?? ?? ?? F3 0F 59 05 ?? ?? ?? ?? 41 B1 01 48 8B 8E ?? ?? 00 00 45 8A C1 0F 28 C8 E8";
// Going through the models a character wears: one that is not in use now is left out.
static const char kCtUnusedPat[] = "45 84 F6 74 ?? 80 BB ?? ?? 00 00 00 75 ?? 48 8B 03 48 85 C0 74 ?? 48 8B 50 20";
// The models of a character: another list of them and its length, else his own; their bytes. His weapons: is it one that is copied, and where they are listed.
static const char kCtPartsPat[] = "48 8B 83 ?? ?? 00 00 F3 0F 7F 45 E0 48 85 C0 74 09 83 BB ?? ?? 00 00 00 75 07 48 8D 83 ?? ?? 00 00 48 8B 4D E8 48 8D B8 ?? ?? 00 00";
static const char kCtThingPat[] = "F6 86 ?? ?? 00 00 10 74 ?? C6 81 ?? ?? 00 00 01 49 8B CE";
static const char kCtThingsPat[] = "49 8B 9F ?? ?? 00 00 F3 44 0F 10 0D ?? ?? ?? ?? 48 8B 1B 49 3B 9F ?? ?? 00 00";
// The colours of the copies: the table, and the question for one row of it.
static const char kCtKindPat[] = "48 8B 0D ?? ?? ?? ?? 0F 10 85 80 00 00 00 0F BE 56 1D 0F 10 8D 90 00 00 00 0F 29 44 24 30 0F 29 4C 24 40 48 8B 89 ?? ?? 00 00 E8";
// A model's skeleton, and its "worked out already" flag.
static const char kCtSkelPat[] = "48 8B 5D 10 48 8B BB ?? ?? 00 00 48 85 FF 0F 84 ?? ?? ?? ?? 83 BD";
static const char kCtBuiltPat[] = "48 83 BB ?? ?? 00 00 00 0F 85 ?? ?? ?? ?? F6 87 ?? ?? 00 00 02 0F 85";
#define CT_ROW_STANCE 0x0B  // byte of a move row: its stance number (0..2; 3 none, 4 stays as it is). If this were wrong, the votes would not agree
typedef struct { uint32_t row, in[3]; } CtCauseOffs;  // row 0 = not known
static inline int CtCauseOffsOf(const uint8_t* cause, const uint8_t* asks, CtCauseOffs* o) {
    memset(o, 0, sizeof *o);
    if (!cause || !asks) return 0;
    const uint32_t row = CtAt(cause, 4);
    if (row != CtAt(cause, 24) || row == CtAt(cause, 12) || row > 0x4000 || row & 7) return 0;
    o->in[0] = asks[6]; o->in[1] = asks[20]; o->in[2] = asks[29];
    if ((o->in[0] | o->in[1] | o->in[2]) & 1) return 0;
    o->row = row;
    return 1;
}
typedef struct { uint32_t in1, in2, pressed, held, stick; uint32_t to1, to2, yaw, more; } CtInputOffs;  // to1..more: only for the stick's direction, yaw 0 = not known
// 1 = in1 .. held are good. front / stick may be null.
static inline int CtInputOffsOf(const uint8_t* input, const uint8_t* press, const uint8_t* held, const uint8_t* front, const uint8_t* stick, CtInputOffs* o) {
    memset(o, 0, sizeof *o);
    if (!input || !press || !held) return 0;
    o->in1 = input[3]; o->in2 = input[16]; o->pressed = CtAt(press, 8); o->held = CtAt(held, 8);
    if (o->in1 == o->in2 || o->in1 & 7 || o->in2 & 7 || o->pressed == o->held || o->pressed > 0x4000 || o->held > 0x4000 || (o->pressed | o->held) & 7) return 0;
    if (front && stick) {
        o->to1 = CtAt(front, 3); o->to2 = front[15]; o->yaw = CtAt(front, 20); o->more = CtAt(front, 30); o->stick = stick[7];
        if (o->to1 > 0x4000 || o->yaw > 0x4000 || o->more > 0x4000 || (o->yaw | o->more | o->stick) & 3) o->yaw = 0;
    }
    return 1;
}
