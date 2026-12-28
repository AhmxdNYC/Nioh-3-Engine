// trips_writers.h - the game's save writers, hooked once for every trip of the tool: who holds them back is asked at each call (WrBlocks: an empty scroll
// arena, trips_scroll_game.h; every other mode, trips_saves.h). Also the game's own save, asked for and seen through until it is on the disk.
// Boss Matches holds them for its own trips in the same way and finds the first call by the function it calls, so these hooks are put on only when a
// trip is asked for, long after that: each then asks its own trip and passes everything else on.
#pragma once
#include "../../common/trip_save.h"
#include "../../common/writer_calls.h"
#include "trips_save_job.h"

static __attribute__((noinline)) int SgCopy(void* d, const void* s, size_t n) { __try { memcpy(d, s, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static void SgNote(const char* fmt, ...) {
    char b[220]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, NULL);
    if (o && o->note) o->note(b);
}
static int WrBlocks(void);  // trips_saves.h
// trips_run_game.h: a run with another character. Asked first by every hook here, and nobody else can lift it
static int RnOn(void); static int RnHeld(void); static int RnBakHeld(void); static int RnRollHeld(void);
static uint8_t RnSave(void* dir, void* name, void* buf, uint32_t size, uint32_t* err);
static void RnSysNext(void* dir, void* name, void* buf, uint32_t size);
static SwSaveFn o_sh_save; static SwBackupFn o_sh_bak[2];
static SwWriters g_sw_w;
static SjJob g_sj;               // the game's own save job, busy = 0: not known on this version
static volatile LONG g_sh_last;  // the main writer's last call was held
static uint8_t h_sh_save(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {
    if (RnOn()) return g_sh_last = RnHeld(), RnSave(dir, name, buf, size, err);
    const int held = WrBlocks();
    g_sh_last = held;
    if (held) { if (err) *err = 0; return 1; }
    RnSysNext(dir, name, buf, size);
    return SwSave(&g_sw_w, o_sh_save, dir, name, buf, size, err);
}
// Never held, only counted: the game writes these two when a save is loaded. It has deleted the old BACKUP.BIN by then, and what it writes is the
// SAVEDATA.BIN it has just read from the disk: with the main writer held, the one from before the trip. Held = the player has no BACKUP.BIN.
// In a run the delete is held as well (its file guard), so there the old BACKUP.BIN stays.
static uint8_t ShBak(int i, void* a, void* b, void* c, uint32_t n) { if (RnBakHeld()) return 1; return SwBackup(&g_sw_w, o_sh_bak[i], a, b, c, n); }
static uint8_t h_sh_bak0(void* a, void* b, void* c, uint32_t n) { return ShBak(0, a, b, c, n); }
static uint8_t h_sh_bak1(void* a, void* b, void* c, uint32_t n) { return ShBak(1, a, b, c, n); }
// 3.00.x: the rolling backup and the menu that restores one (common/writer_calls.h). The rolling one writes the bytes of the save before it, so it
// goes with that save: one that was held has no backup either, also when the player has just come home.
static SwBackupFn o_sh_roll[2], o_sh_restore;
static uint8_t ShRoll(int i, void* a, void* b, void* n, uint32_t d) {
    if (RnRollHeld()) return 1;
    if (WrBlocks()) return 1;
    if (g_sh_last) return 1;
    return SwBackup(&g_sw_w, o_sh_roll[i], a, b, n, d);
}
static uint8_t h_sh_roll0(void* a, void* b, void* n, uint32_t d) { return ShRoll(0, a, b, n, d); }
static uint8_t h_sh_roll1(void* a, void* b, void* n, uint32_t d) { return ShRoll(1, a, b, n, d); }
static uint8_t h_sh_restore(void* menu, void* b, void* c, uint32_t d) { return RnHeld() || WrBlocks() ? 0 : SwBackup(&g_sw_w, o_sh_restore, menu, b, c, d); }  // 0 = the game's own "it failed"
static void ShPublish(void* slot, uintptr_t prev) { *(uintptr_t*)slot = prev; }
static int ShHookAt(uint32_t r, void* fn, void* slot, uint8_t* stub) {
    uintptr_t prev = 0; uint8_t op = 0;
    if (!r || !SgCopy(&op, (const void*)(B + r), 1) || op != 0xE8) return 0;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &fn, 8);  // jmp [rip+0]
    FlushInstructionCache(GetCurrentProcess(), stub, 14);
    return HcChainCall((uint8_t*)(B + r), (uintptr_t)stub, ShPublish, slot, &prev) == HC_OK;
}
static int ShHook(uint32_t v202, void* fn, void* slot, uint8_t* stub) { return ShHookAt(Grva(v202), fn, slot, stub); }
// 1 = every way the game writes a save is ours to hold; any thread, tried once more each time it is asked for
static uint8_t g_wr_is[6][5]; static uint32_t g_wr_at[6];  // the calls that are ours, 0 = this game version has none
static int WrGuardsIn(char* why, int n) {
    static int on; static uint8_t* page; static int done[6]; static WcCalls wc;
    if (on) return 1;
    if (!Grva(0x5B635C) || !Grva(0x5B6F37)) { snprintf(why, (size_t)n, "your save cannot be protected on this game version"); return 0; }
    if (!wc.writer && !WcFind(B, Grva(0x1FDF2D0), Grva(0x1FDF62A), &wc)) {  // before the first hook: where a backup can still be written, nothing starts
        Log("SAVES: OFF, %s (+%X)", wc.why, wc.at); wc.writer = 0; PSkip_Off("Trips", "Boss Rush, Training, Combo Trials and Picture Scroll arenas (a save backup that cannot be held)", NULL);
        snprintf(why, (size_t)n, "your save backups cannot be protected on this game version"); return 0;
    }
    if (!page && !(page = HcNearPage((const uint8_t*)(B + Grva(0x5B6F37)), 0x1000))) { snprintf(why, (size_t)n, "no memory near the game code"); return 0; }
    static const struct { uint32_t rva; void* fn; void* slot; } k[3] = {{0x5B6F37, (void*)h_sh_save, &o_sh_save}, {0x1FDF2D0, (void*)h_sh_bak0, &o_sh_bak[0]}, {0x1FDF62A, (void*)h_sh_bak1, &o_sh_bak[1]}};
    for (int i = 0; i < 3; ++i) if (!done[i] && !(done[i] = ShHook(k[i].rva, k[i].fn, k[i].slot, page + i * 16))) { snprintf(why, (size_t)n, "your save cannot be protected on this game version"); return 0; }
    const struct { uint32_t at; void* fn; void* slot; } m[3] = {{wc.roll[0], (void*)h_sh_roll0, &o_sh_roll[0]}, {wc.roll[1], (void*)h_sh_roll1, &o_sh_roll[1]}, {wc.restore, (void*)h_sh_restore, &o_sh_restore}};
    for (int i = 0; i < 3; ++i) if (m[i].at && !done[3 + i] && !(done[3 + i] = ShHookAt(m[i].at, m[i].fn, m[i].slot, page + (3 + i) * 16))) { snprintf(why, (size_t)n, "your save backups cannot be protected on this game version"); return 0; }
    for (int i = 0; i < 3; ++i) { g_wr_at[i] = Grva(k[i].rva); g_wr_at[3 + i] = m[i].at; }
    for (int i = 0; i < 6; ++i) if (g_wr_at[i] && !SgCopy(g_wr_is[i], (const void*)(B + g_wr_at[i]), 5)) { snprintf(why, (size_t)n, "the save guards cannot be read back"); return 0; }
    { SjJob j; int ok = 0; __try { ok = SjFind((const uint8_t*)B, (uint32_t)(GdImageEnd() - B), Grva(0x5B635C), Grva(0x5B6F37), wc.roll[0] && wc.roll[1] && wc.roll[1] < wc.roll[0] ? wc.roll[1] : wc.roll[0], &j); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; j.why = "the code is not readable"; }
      if (ok) { g_sj = j; Log("SAVES: the end of a save is read from the game itself (manager +%X, +%X)", j.mgr, j.busy); } else Log("SAVES: the end of a save is not seen (%s): the fixed times stay", j.why); }
    on = 1; Log("SAVES: guards on: the game's save writers, %s", wc.rollFn ? "the rolling save backup and the restore menu" : "no more save backups in this game version");
    return 1;
}
static int WrGuards(char* why, int n) {
    static SRWLOCK mx = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&mx); const int on = WrGuardsIn(why, n); ReleaseSRWLockExclusive(&mx);
    return on;
}
// -- the game's own save (common/trip_save.h SwStep). Game thread
// How long nothing may be written before a save counts as done, backups included: a second, or, where the game's own save job is known (trips_save_job.h), until
// that job is over. A job that is said to run while nobody writes for WR_STALE_MS is not believed: the second decides, as on a version where it is not known.
#define WR_STALE_MS 5000u
static int WrJob(void) {  // 1 = a save is waiting or under way, 0 = none, -1 = not known
    uint64_t m = 0, j = 0, list[2]; uint8_t busy = 0;
    if (!g_sj.busy || !SgCopy(&m, (const void*)(B + g_sj.mgr), 8) || !m || !SgCopy(&j, (const void*)(uintptr_t)m, 8) || !j) return -1;
    if (!SgCopy(list, (const void*)(uintptr_t)(m + SJ_LIST), 16) || !SgCopy(&busy, (const void*)(uintptr_t)(j + g_sj.busy), 1)) return -1;
    return busy || list[0] != list[1];
}
static SwIn WrRead(int* seen) {  // what SwStep goes by. seen: the job told
    SwIn i = SwRead(&g_sw_w, GetTickCount()); const int j = WrJob();
    *seen = j == 0 || (j > 0 && (i.busy || i.now - i.tLast < WR_STALE_MS));
    if (j > 0 && *seen) i.busy = 1; else if (!j && !i.busy) i.tLast = i.now - SW_QUIET_MS;
    return i;
}
static int WrQuiet(void) { int seen; const SwIn i = WrRead(&seen); return !i.busy && i.now - i.tLast >= SW_QUIET_MS; }
static void SwBegin(SwState* s) { memset(s, 0, sizeof *s); s->t0 = GetTickCount(); }
static int SwRun(SwState* s) {
    int seen; const SwIn i = WrRead(&seen); const uint32_t t0 = s->t0;
    if (seen && !i.busy && i.now - s->t0 < SW_QUIET_MS) s->t0 = i.now - SW_QUIET_MS;  // no save waits or runs: nothing to wait for before ours
    const int r = SwStep(s, &i);
    if (r == SW_DONE) Log("SAVES: the save and its backups are done, %lu ms after the game was asked (%s)", (unsigned long)(i.now - s->tAsk), seen ? "its own word" : "a second without a write");
    else if (r == SW_WAIT && !s->asked) s->t0 = t0;
    if (r == SW_ASK) { __try { ((void (*)(void))GrFn(0x5B635C))(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SAVES: the game's autosave raised an exception (try %d)", s->tries); } }
    return r;
}
