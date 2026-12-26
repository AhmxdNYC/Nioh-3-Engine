// enemy_notice.h - when a regular enemy counts as 'worked before': it walked by itself. Alive is not enough (2427 Gaki, real game: alive with
// full health, invisible, never moves). Included once from enemy_game.h; game thread. Nothing added = EnemyTick does not come here.
enum { EN_SETTLE_MS = 1000, EN_PROOF_MS = 60000, EN_QUIET_MS = 1500 };
#define EN_NEAR 250.0f   // closer than this the player can push it
#define EN_WALKED 100.0f
static struct { uint64_t act, hp; uint32_t chr; int slot, step; DWORD t0, tHit; float base[3]; char name[EN_NAME]; } g_enp;
static void EnWalkStart(uint64_t act, uint32_t chr, int slot, const char* name) {
    memset(&g_enp, 0, sizeof g_enp); g_enp.act = act; g_enp.chr = chr; g_enp.slot = slot; g_enp.t0 = GetTickCount(); snprintf(g_enp.name, sizeof g_enp.name, "%s", name);
}
static void EnWalkEnd(const char* why) { Log("ENEMY %u %s: %s", g_enp.chr, g_enp.name, why); g_enp.act = 0; }
static void EnWalkTick(void) {
    int dead = 0; uint64_t hc = 0, hm = 0; float p[3], q[3]; const uint64_t a = g_enp.act, me = PlayerChar(); const DWORD now = GetTickCount(), dt = now - g_enp.t0;
    if (!SlotAlive(g_enp.slot) || g_slot_act[g_enp.slot] != a) { EnWalkEnd("gone before it was seen walking, no mark"); return; }
    if (ActorDeadNow(a, &dead, &hc, &hm)) { EnWalkEnd("dead before it was seen walking, no mark"); return; }
    if (g_sph[g_enp.slot].phase) { g_enp.t0 = now; g_enp.step = 0; return; }  // it stands still because Training holds it: the minute starts with Fight normally
    if (dt < EN_SETTLE_MS || !me || !GameRead(a + 0x110, p, 12) || !GameRead(me + 0x110, q, 12)) return;
    if (!g_enp.step) { g_enp.step = 1; g_enp.hp = hc; memcpy(g_enp.base, p, sizeof p); return; }
    // not while the player is close enough to push it, and not right after a hit that can throw it back
    const float px = p[0] - q[0], pz = p[2] - q[2], dx = p[0] - g_enp.base[0], dz = p[2] - g_enp.base[2];
    if (hc != g_enp.hp) { g_enp.hp = hc; g_enp.tHit = now | 1; }
    if ((g_enp.tHit && (int)(now - g_enp.tHit) < EN_QUIET_MS) || px * px + pz * pz < EN_NEAR * EN_NEAR) memcpy(g_enp.base, p, sizeof p);
    else if (dx * dx + dz * dz >= EN_WALKED * EN_WALKED) { EnMark(g_enp.chr, 1); EnWalkEnd("walked by itself, marked as worked"); return; }
    if (dt >= EN_PROOF_MS) EnWalkEnd("not seen walking by itself in 60 s, no mark");
}
