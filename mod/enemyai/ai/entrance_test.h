// entrance_test.h - developer test (Nioh3EnemyAI_dev.ini [Spawns] TestEntrance = 1): can an enemy we build make the game's own wave entrance? The placements of wave enemies
// (Demon scrolls, lesser crucibles) carry start action 588 at +64; the game turns it into an action of that character's move file with 25E941C (ctrl, 588) (0xFFFF = none).
// Typing TEST into "Enter A Code": three Gaki and a Yoki, one after the other, in front of you. 1 = entrance, watch; 2 = entrance close to you, hit him in it; 3 = no entrance, to
// compare; 4 = Yoki with entrance. Everything is logged as ENTRANCE. With the switch on it also logs which entrance every enemy type has that you meet.
#pragma once
#define TE_CAMP (GV_CAMP + 1)
#define TE_START LW_START
static int g_te_on;
static struct { uint32_t chr; float dist; int ent; const char* what; } const kTe[4] = {
    {986563, 900.0f, 1, "Gaki, entrance, watch him"}, {986563, 450.0f, 1, "Gaki, entrance, hit him while he appears"}, {986563, 900.0f, 0, "Gaki, NO entrance"}, {999088, 1000.0f, 1, "Yoki, entrance"}};
static struct { int step, st; ULONGLONG t, first; uint32_t h; uint64_t hp; int act, mo; float al, y; int n; uint32_t want; } g_te;   // st 0 = off, 1 = pause, 2 = ordered, 3 = he is there
static uint32_t TeLook(uint64_t ctrl) { return LwLook(ctrl); }   // late_tick.h
static void TeInstall(void) {
    g_te_on = DevIniInt("Spawns", "TestEntrance", 0); if (!g_te_on) return;
    Log("ENTRANCE test ON (dev ini): type TEST 1 .. TEST 48 (wave ideas, wave_show.h) or TEST (entrance) into Enter A Code");
}
static int TeTyped(const char* s) { if (!g_te_on) return 0; if (WsTyped(s)) return 1; if (_stricmp(s, "TEST")) return 0; memset(&g_te, 0, sizeof g_te); g_te.st = 1; g_te.t = GetTickCount64() + 4000; Log("ENTRANCE test starts in 4 s"); return 1; }
static void TeDone(uint32_t h) { if (WsDone(h) || g_te.st != 2) return; g_te.h = h; g_te.st = h ? 3 : 1; g_te.t = GetTickCount64() + (h ? 0 : 2000); Log("ENTRANCE step %d: %s -> 0x%X", g_te.step + 1, kTe[g_te.step].what, h); if (!h && ++g_te.step >= 4) g_te.st = 0; }
static float TeAlpha(uint64_t c) { uint64_t m = 0; float a = -1; return Rd64(c + 0x20, &m) && m && RxRdF(m + 0x270, &a) ? a : -1; }
static void TeNext(ULONGLONG now, const char* why) { Log("ENTRANCE step %d over: %s", g_te.step + 1, why); const int s = g_te.step + 1; memset(&g_te, 0, sizeof g_te); g_te.step = s; if (s < 4) { g_te.st = 1; g_te.t = now + 4000; } else Log("ENTRANCE test finished"); }
static void TeTick(void) {
    if (!g_te_on) return; const ULONGLONG now = GetTickCount64(); const uint64_t me = PlayerChar(); if (!me) return;
    { static ULONGLONG last; static uint32_t seen[128]; static int ns; if (g_lw_map && now - last > 1000 && ns < 128 && !AiLoading()) { last = now;   // which entrance has every type you meet
        uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); for (int i = 0; i < n && ns < 128; ++i) { uint32_t k = 0; if (!RxAliveEnemy(list[i], me) || !RxRd32(list[i], &k)) continue; k >>= 4; int old = 0; for (int j = 0; j < ns; ++j) old |= seen[j] == k; if (old) continue;
            const uint64_t ct = RxCtrl(list[i]), rw = RxRow(ct); if (!rw) continue; seen[ns++] = k; const int f = RxFileOf(list[i], rw, (DWORD)now), t = PlFind(k); const uint32_t a = TeLook(ct); Log("ENTRANCE table: chr %u %s file %08X: start %d -> act 0x%X", k, t >= 0 ? kPlName[kPlType[t].name] : "?", f >= 0 ? kRxFileKey[f] : 0, TE_START, a); } } }
    if (!g_te.st) return; if (AiLoading()) { if (g_te.st != 1 || g_te.step) { Log("ENTRANCE test stopped by a load"); g_te.st = 0; } return; }
    if (g_te.st == 1) { float p[4], fx = 0, fz = 0; if (now < g_te.t || AiStop() != 0 || g_elq_n || g_ai_cur || !PlayerPos(p) || !RxRdF(me + 0x140, &fx) || !RxRdF(me + 0x148, &fz)) return;
        const float l = sqrtf(fx * fx + fz * fz); if (l < 0.1f) return; __typeof__(g_elqa[0])* q = &g_elqa[g_elq_n]; memset(q, 0, sizeof *q); const float d = kTe[g_te.step].dist;
        q->chr = kTe[g_te.step].chr; q->p[0] = p[0] + fx / l * d; q->p[1] = p[1]; q->p[2] = p[2] + fz / l * d; q->yaw = atan2f(-fx, -fz) * 57.2957795f; q->camp = TE_CAMP; q->add = 2; ++g_elq_n; g_te.st = 2; g_te.t = now; return; }
    if (g_te.st == 2) { if (now - g_te.t > 25000) TeNext(now, "he never came"); return; }
    const uint64_t c = ActorByHandle(g_te.h); if (!c) { if (g_te.first) TeNext(now, "he is gone"); else if (now - g_te.t > 15000) TeNext(now, "no actor"); return; }
    const uint64_t ct = RxCtrl(c), rw = RxRow(ct); uint16_t mo = 0, id = 0; if (!rw || !RxRd16(rw + 0x20, &mo) || !RxRd16(rw + 0x0C, &id)) return;
    float fr = 0, y = 0; RxRdF(ct + 0x78, &fr); RxRdF(c + 0x114, &y); uint64_t hp = 0, mx = 0; ActorHp(c, &hp, &mx); const float al = TeAlpha(c);
    if (!g_te.first) { g_te.first = now; g_te.hp = hp; g_te.act = id; g_te.mo = mo; g_te.al = al; g_te.y = y; const uint32_t a = TeLook(ct);
        Log("ENTRANCE step %d: first frame, act 0x%X motion %d, visible %.2f, height %.0f, HP %llu of %llu; start %d -> act 0x%X", g_te.step + 1, id, mo, al, y, (unsigned long long)hp, (unsigned long long)mx, TE_START, a);
        g_te.want = kTe[g_te.step].ent && a != 0xFFFF ? a : 0; }
    const int ms = (int)(now - g_te.first);
    if (g_te.want) { const int am = RpnOwnMotion(c, g_te.want), safe = am >= 0 && !RxEngineMotion(am);   // 9000-9199 = acts only the game itself may start (crash of 2026-12-21)
        if (safe || ms > 500) { Log("ENTRANCE step %d +%d ms: act 0x%X has motion %d -> %s", g_te.step + 1, ms, g_te.want, am, !safe ? "not played" : RxCall(ct, g_te.want) ? "PLAYED" : "faulted"); g_te.want = 0; } }
    if ((id != g_te.act || mo != g_te.mo) && g_te.n < 60) { ++g_te.n; Log("ENTRANCE step %d +%d ms: act 0x%X motion %d -> act 0x%X motion %d (frame %.0f), visible %.2f, height %+.0f, aware %d", g_te.step + 1, ms, g_te.act, g_te.mo, id, mo, fr, al, y - g_te.y, RxAware(c, (DWORD)now)); g_te.act = id; g_te.mo = mo; }
    if (fabsf(al - g_te.al) >= 0.25f) { Log("ENTRANCE step %d +%d ms: visible %.2f", g_te.step + 1, ms, al); g_te.al = al; }
    if (hp != g_te.hp) { Log("ENTRANCE step %d +%d ms: HP %llu -> %llu in act 0x%X motion %d frame %.0f", g_te.step + 1, ms, (unsigned long long)g_te.hp, (unsigned long long)hp, id, mo, fr); g_te.hp = hp; }
    if (mx && !hp) TeNext(now, "killed");
}
