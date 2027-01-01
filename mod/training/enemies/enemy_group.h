// enemy_group.h - 'Regular enemies': regular enemies come as what they are, through the summon service's enemy queue (shared/abi/summon_abi.h), not as Boss A / B / C: no letter, no boss bar,
// no boss mode (no fog, the map's travel stays), and the Enemy Encounters mod plays them like every other enemy of the game while it is on, and leaves them alone while it is off.
// Included once from enemy_game.h. Menu thread asks, game thread does it. Nothing asked for and nobody there = EnGroupTick returns on two flags.
#include "enemy_spot.h"
#include "../../shared/abi/summon_abi.h"
#define EG_TAG "Training"
#define EG_GROUP 1u
enum { EG_ONCE = 5, EG_ALIVE = 16, EG_WATCH_MS = 40000 };  // at once / together; watched until this long after the last one was asked for
static struct { volatile LONG ask, clear; volatile LONG out; int n, nid, id[EG_ALIVE]; uint32_t chr; DWORD t, tq; char name[EN_NAME]; } g_eg;
static const N3SummonApi* EgApi(void) {
    const N3SummonApi* s = (const N3SummonApi*)N3ToolGet(N3_SUMMON_SVC, 3, N3_BOSSES_DLL);
    return N3_SVC_HAS(s, N3SummonApi, enemy_group_remove) && (s->caps & N3_SUMMON_CAP_ENEMY) ? s : 0;
}
static int EgCount(const N3SummonApi* s) { N3EnemyGroup g; memset(&g, 0, sizeof g); g.size = sizeof g; return s && s->enemy_group(EG_TAG, EG_GROUP, &g) == 1 ? g.waiting + g.alive : 0; }
static void EgSay(const char* why) { Log("ENEMY %u %s: not spawned: %s", g_eg.chr, g_eg.name, why); EnNote("%s: %s", g_eg.name, why); }
static void EgClear(const N3SummonApi* s, const char* why) {
    const int n = s ? s->enemy_group_remove(EG_TAG, EG_GROUP) : 0;
    g_eg.nid = 0; InterlockedExchange(&g_eg.out, 0); if (n) Log("ENEMY spawned enemies: %d taken away (%s)", n, why);
}
static void EgSpawn(const N3SummonApi* s) {
    const int have = EgCount(s); int n = g_eg.n; float pl[4], at[EG_ONCE][3], fx, fz; N3EnemyReq q[EG_ONCE]; int ids[EG_ONCE] = {0};
    if (!s) { EgSay("the Bosses tool is missing or too old."); return; }
    if (GameState() && GameState()[2]) { EgSay("not spawned, the game is loading."); return; }
    if (N3OnlineRead()) { EgSay("not spawned, not in online play or co-op."); return; }
    { const uint64_t gd = EnGameData(); const int can = gd ? EnCanLoad(ScnGameRead, 0, gd, (uint32_t)g_en_st.slot, g_en_st.stride, g_eg.chr) : 0; if (can != 1) { EgSay("the game cannot load this one here."); return; } }
    if (have + n > EG_ALIVE) n = EG_ALIVE - have;
    if (n <= 0) { EgSay("16 are there already. Remove them first."); return; }
    if (!PlayerPos(pl)) { EgSay("not spawned, you are not in the world yet."); return; }
    if (!EsReady()) { EgSay("not spawned, the ground cannot be tested on this game version."); return; }
    FwdVec(CamYawDeg(), &fx, &fz);
    const int k = EsSpots(EsGameRay, pl, fx, fz, n, at);
    if (!k) { EgSay("no room here. Go to open, level ground."); return; }
    memset(q, 0, sizeof q);
    for (int i = 0; i < k; ++i) {
        const float x = at[i][0] - pl[0], z = at[i][2] - pl[2];  // it looks at you
        q[i].size = sizeof q[i]; q[i].chr = g_eg.chr; q[i].flags = N3_EF_FLOOR | N3_EF_CLEAN | N3_EF_KNOWS; q[i].group = EG_GROUP; q[i].pos[0] = at[i][0]; q[i].pos[1] = at[i][1] + 5.0f; q[i].pos[2] = at[i][2]; q[i].pos[3] = 1.0f;
        q[i].yaw = atan2f(-x, -z) * 57.2957795f; snprintf(q[i].owner, sizeof q[i].owner, "%s", EG_TAG);
    }
    if (s->enemy_queue(q, k, ids) != k) { char w[100] = ""; s->last_why(w, sizeof w); Log("ENEMY %u: the queue refused: %s", g_eg.chr, w); EgSay("not spawned, try again in a moment."); return; }
    if (g_eg.nid + k > EG_ALIVE) g_eg.nid = 0;  // the older ones stood long ago
    for (int i = 0; i < k; ++i) g_eg.id[g_eg.nid++] = ids[i];
    g_eg.tq = GetTickCount(); InterlockedExchange(&g_eg.out, have + k);
    Log("ENEMY %u %s: %d of %d asked for as regular enemies, the first %.0f cm from you", g_eg.chr, g_eg.name, k, g_eg.n, sqrtf((at[0][0] - pl[0]) * (at[0][0] - pl[0]) + (at[0][2] - pl[2]) * (at[0][2] - pl[2])));
    if (k < g_eg.n) EnNote("%s: %d of %d, %s", g_eg.name, k, g_eg.n, k < n ? "there is no room for more here." : "16 at most are there at once.");
}
static void EgWatch(const N3SummonApi* s) {  // who never stood in the world is told once
    for (int i = 0; i < g_eg.nid; ++i) {
        N3EnemyInfo in; memset(&in, 0, sizeof in); in.size = sizeof in;
        if (!g_eg.id[i] || (s->enemy_info(g_eg.id[i], &in) == 1 && in.state == N3_BS_LOADING)) continue;
        g_eg.id[i] = 0;
        if (in.state != N3_BS_FAILED || in.why == N3_EW_CANCELLED) continue;
        Log("ENEMY %u: did not come (reason %d)", in.chr, in.why);
        if (in.why == N3_EW_RESOURCES || in.why == N3_EW_NOT_SEEN) EnMark(in.chr, 0);
        EnNote("%s", in.why == N3_EW_RESOURCES ? "This enemy did not load, so it was not spawned." : in.why == N3_EW_FELL ? "An enemy fell through the floor and was taken away." : "An enemy could not be placed here.");
    }
}
static void EnGroupTick(void) {
    if (!g_eg.ask && !g_eg.clear && !g_eg.out) return;
    const DWORD now = GetTickCount(); const int clear = InterlockedExchange(&g_eg.clear, 0), ask = InterlockedExchange(&g_eg.ask, 0);
    if (!clear && !ask && now - g_eg.t < 500) return;
    g_eg.t = now; const N3SummonApi* const s = EgApi();
    if (clear) EgClear(s, "you asked for it");
    if (!TrModOn()) { if (g_eg.out) EgClear(s, "Training is off"); return; }
    if (g_eg.out && N3OnlineRead() > 0) { EgClear(s, "somebody plays with you"); return; }
    if (ask) EgSpawn(s);
    if (!s || !g_eg.out) return;
    if (now - g_eg.tq < EG_WATCH_MS) EgWatch(s);
    InterlockedExchange(&g_eg.out, EgCount(s));
}
// ---- menu thread ----
int TrPagesEnemyAdded(void) { return (int)g_eg.out; }
int TrPagesEnemyClear(void) { if (!g_eg.out) return 0; InterlockedExchange(&g_eg.clear, 1); return 1; }
