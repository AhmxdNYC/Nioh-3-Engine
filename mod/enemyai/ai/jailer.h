// jailer.h - [Spawns] JailerOni: the game's Jailer Oni make room for somebody else, everywhere but in the story's Crucibles (user 2026-12-28 07:54: "Review vanilla spawns and remove jailer onis from all locations EXCEPT for
// greater crucibles"). 0 (default) = replaced, 1 = the game's own. Who comes where: jailer_gen.h, 560 placements, the same for everybody.
// Since 2026-12-30 also in the story's Crucibles (user 19:27: "reduce total jailer oni population by 65% .. replace any you replace with thematically relevant adds"): 103 of the 158 you can meet there, chosen by hand (tools/jailer_crucibles.tsv). The
// 55 who stay are those our own fights are built round (greater_hand.h) and the four who open the trials of fire, ice, needles and storm.
// How: a placement of the game is a row of its table (+0 id, +4 character, +64 start action) and a man in the list of placements (id, man; man +0 who lives there, +18 the row, +20 id, +28 character, +118 his files are asked
// for). The game loads his files by man+28 when you come near and builds him by row+4 (3.1.1: 1A16DC, 4ACF58, 6F55C0). Both are changed while nobody stands there and no files are asked for: then the game does the rest itself,
// and the id, the base, the wave and the realm stay. Somebody who stands already goes with the next rest. Put back when the overhaul goes off or somebody else plays with you.
// 16 stay since 2026-12-31 because a script of the game plays an action, a pose, a formation or a button on them that was made for a Jailer Oni (tools/gen_script_ids.py, tests/ai/script_guard_test.c).
#pragma once
#include "jailer_gen.h"
static int JoFind(uint32_t pid) { int a = 0, b = JO_N - 1; while (a <= b) { const int m = (a + b) / 2; if (kJo[m].pid == pid) return m; if (kJo[m].pid < pid) a = m + 1; else b = m - 1; } return -1; }
// what to write: have = the character there now. 0 = nothing
static uint32_t JoWant(const JoRow* r, uint32_t have, int on) { return on ? have == r->was ? r->now : 0 : have == r->now ? r->was : 0; }
#ifndef RX_PURE_ONLY
static int g_jo_stock, g_jo_bad; static uint32_t g_jo_act[JO_N]; static int g_jo_n[3];   // [Spawns] JailerOni; faults; the start action a row had; replaced, put back, waiting because he stands there
// one placement: w the man of the list, was / now who stands there, act the start action for the new one, *old = the one he had. 1 = changed, 2 = later. Also for the Grudge Spirits (grudge.h)
static __attribute__((noinline)) int JoSwap(uint64_t w, uint32_t pid, uint32_t was, uint32_t now, uint32_t act, uint32_t* old, int on) {
    __try { const uint64_t row = *(volatile uint64_t*)(w + 0x18); if (!row || *(volatile uint32_t*)row != pid || *(volatile uint32_t*)(w + 0x20) != pid) return 0;
        const JoRow r = {pid, was, now, (uint16_t)act}; const uint32_t have = *(volatile uint32_t*)(row + 4), to = JoWant(&r, have, on); if (!to || *(volatile uint32_t*)(w + 0x28) != have) return 0; if (DlcShut(to)) return 0;
        if (*(volatile uint64_t*)w) return 2;
        if (*(volatile uint8_t*)(w + 0x118)) { if (!Grva(0x1C1DF80)) return 2; ((void (*)(uint32_t, uint32_t))GrFn(0x1C1DF80))(have, pid); *(volatile uint8_t*)(w + 0x118) = 0; *(volatile uint8_t*)(w + 0x12B) = 0; }   // his files were asked for: given back the way the game does it when you walk away
        *(volatile uint32_t*)(row + 4) = to; *(volatile uint32_t*)(w + 0x28) = to; if (on) { *old = *(volatile uint32_t*)(row + 0x64); if ((*old & 0xFFFF) != act) *(volatile uint32_t*)(row + 0x64) = act; } else *(volatile uint32_t*)(row + 0x64) = *old; return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ++g_jo_bad; return 0; } }
static int JoOne(uint64_t w, int i, int on) { return JoSwap(w, kJo[i].pid, kJo[i].was, kJo[i].now, kJo[i].act, &g_jo_act[i], on); }
static __attribute__((noinline)) void JoTick(void) {   // every frame; the list is walked at a load, when it changes, and once a second
    static uint64_t arr0, cnt0; static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (g_jo_bad > 3) return; const uint64_t c0 = HcMgr(), reg = c0 && Rd64(c0 + 0x48, &arr0) ? arr0 : 0; if (!reg) return;
    uint64_t arr = 0, cnt = 0; static uint64_t a1; if (!Rd64(reg, &arr) || !Rd64(reg + 8, &cnt) || !arr || cnt > 20000) return; if (arr == a1 && cnt == cnt0 && now - t < (AiLoading() || g_jo_n[2] ? 50u : 1000u)) return; a1 = arr; cnt0 = cnt; t = now;
    const int on = !g_jo_stock && g_am_state && !AiSession(); int done = 0, wait = 0; uint32_t last = 0;
    for (uint64_t k = 0; k < cnt; ++k) { uint32_t id = 0; uint64_t w = 0; if (!RxRd32(arr + k * 16, &id)) return; if (!id || id > kJo[JO_N - 1].pid) continue; const int i = JoFind(id); if (i < 0 || !Rd64(arr + k * 16 + 8, &w) || !w) continue; const int r = JoOne(w, i, on); done += r == 1; wait += r == 2; if (r == 1) last = id; }
    g_jo_n[2] = wait; if (done) { g_jo_n[!on] += done; Log("JAILER ONI: %d placements %s (%d stand there already and change with the next rest; the last one %u; %d since the start)", done, on ? "get somebody else" : "are the game's own again", wait, last, g_jo_n[!on]); }
    if (g_jo_bad > 3) Log("JAILER ONI: the list of placements is not as known: left alone"); }
#endif
