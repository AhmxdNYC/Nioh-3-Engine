// sl_mod_test.c - the whole of Soft Lock with stand-ins: a function table with a turn step, a start of a move and an input check that do what was read in the
// game's code, characters, Core. Who is aimed and who is not, everything back after each call, a string and a flick, locked on, online, off, unreadable.
#include "../softlock.c"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
#define F(p, o) (*(float*)((uint8_t*)(p) + (o)))
#define Q(p, o) (*(uint64_t*)((uint8_t*)(p) + (o)))
#define D(p, o) (*(uint32_t*)((uint8_t*)(p) + (o)))
typedef struct { uint8_t chr[0xC000], ai[0x40], ctrl[0x1100], body[0x200], in[0x40], lock[0x60], st[0x80], act[0x40], row[0x150], team[0x20]; } Man;
static Man g_me, g_f[4];
static void Make(Man* m, uint32_t id, int side, float deg, float cm) {
    memset(m, 0, sizeof *m);
    D(m->chr, 4) = id; F(m->chr, 0x110) = sinf(deg / SL_DEG) * cm; F(m->chr, 0x118) = cosf(deg / SL_DEG) * cm;
    Q(m->chr, 0x3B0) = (uint64_t)m->ai; Q(m->chr, 0x3A0) = (uint64_t)m->st; Q(m->chr, 0xB0) = (uint64_t)m->team; D(m->team, 0x10) = (uint32_t)side; Q(m->st, 0x58) = Q(m->st, 0x50) = 100;
    Q(m->ai, 8) = (uint64_t)m->ctrl; Q(m->ctrl, 8) = (uint64_t)m->lock; Q(m->lock, 0x38) = 0xF; Q(m->ctrl, 0x10) = (uint64_t)m->in; Q(m->ctrl, 0x20) = (uint64_t)m->body;
    *(uint16_t*)(m->row + 0xDC) = 0xFFFF; D(m->chr, 0x18) = id * 7;
    Q(m->ctrl, 0xE0) = (uint64_t)m->chr; Q(m->ctrl, 0xE8) = (uint64_t)m->act; Q(m->act, 0x20) = (uint64_t)m->row; F(m->ctrl, 0x40) = 1.f; F(m->in, 0x18) = 6.2831853f;
}
static int g_air, g_locked, g_hole, g_rays, g_moreAsked, g_looks; static float g_sawStick; static uint64_t g_sawQuiet;
static float g_ledge;           // ground at this height, too
static float g_wallAt = 1e9f;  // a wall: everything farther to -x than this
// as read in the game's code: at most body+138 toward the stick, for an attack; nothing with the stick let go
static void Turn(uint64_t c, uint64_t b) {
    const uint64_t in = Q(c, 0x18) ? Q(c, 0x18) : Q(c, 0x10); const float s = g_sawStick = F(in, 0x18), most = F(b, 0x138) * F(c, 0x40);
    if (!(Q(Q(Q(c, 0xE8), 0x20), 0) & SL_ATTACK_BITS) || s > 6.2f || Q(Q(Q(c, 0xE8), 0x20), 0) & 0x20000000000000ull) return;  // bit 53: the game does not turn him
    const float d = SlWrap(s - F(b, 0xA4)); F(b, 0xA4) = SlWrap(F(b, 0xA4) + (d > most ? most : d < -most ? -most : d));
}
static int g_snap;
static void Start(uint64_t c, uint64_t b) { const uint64_t in = Q(c, 0x18) ? Q(c, 0x18) : Q(c, 0x10); g_sawStick = F(in, 0x18); g_sawQuiet = Q(Q(c, 8), 0x48); if (g_snap && g_sawStick <= 6.2f) F(b, 0xA4) = g_sawStick; }
static uint8_t Press(uint64_t c, uint64_t k) {  // "the stick is in the quarter in front"
    const uint64_t in = Q(c, 0x10), b = Q(c, 0x20); (void)k; ++g_moreAsked;
    return F(in, 0x18) <= 6.2f && SlOff(F(b, 0xA4) + F(c, 0x310), F(in, 0x18)) < SL_PI / 4.f;
}
static uint8_t State(uint64_t c, uint32_t n) { (void)c; return n == 2 && g_air; }
static uint8_t IsLocked(uint64_t o) { if (g_locked) return 1; for (int i = 0; i < 4; ++i) if (Q(o, 0x38) == Q(g_f[i].chr, 0) && D(o, 0x40) == D(g_f[i].chr, 0x18)) return 1; return 0; }   // as read: his first 8 bytes and his number
static uint64_t g_sawLock; static uint32_t g_sawNo; static uint64_t Event(uint64_t c, uint64_t e, uint64_t a, uint64_t b) { (void)a; (void)b; g_sawLock = Q(Q(c, 8), 0x38); g_sawNo = D(Q(c, 8), 0x40); if (e == 7) ((SlStepFn)(uintptr_t)g_sl_table[SL_SLOT_START / 8])(c, Q(c, 0x20)); return e; }
static uint64_t Ray(uint64_t w, const float* a, const float* b, float* h, float* n, uint64_t m, uint8_t o, uint64_t z) {
    (void)w; (void)o; (void)z;
    if (m == 0x4313) {  // chest to chest: a wall along x = -g_wallAt
        ++g_looks; CHECK(a[1] == 110.f && !((uintptr_t)b & 15));
        if (b[0] >= -g_wallAt || a[0] <= -g_wallAt) return 0;
        const float t = (-g_wallAt - a[0]) / (b[0] - a[0]); h[0] = -g_wallAt; h[1] = 110.f; h[2] = a[2] + (b[2] - a[2]) * t; return 1;
    }
    ++g_rays; CHECK(m == 0x4013 && !((uintptr_t)a & 15) && !((uintptr_t)h & 15));
    if (g_hole) return 0;
    if (g_ledge > 0.f && a[1] > g_ledge && b[1] < g_ledge) { h[0] = a[0]; h[1] = g_ledge; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }
    if (a[1] < 0.f || b[1] > 0.f) return 0;
    h[0] = a[0]; h[1] = 0; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1;
}
static uint64_t g_shotBy, g_shotTo; static uint64_t ShotBy(uint64_t s) { (void)s; return g_shotBy; } static uint64_t ShotWho(uint64_t s, uint32_t k) { (void)s; (void)k; return g_shotTo; }
static int g_claimOk = 1; static int Claim(uintptr_t a, uint32_t n, const char* who) { CHECK((n == 8 || n == SL_HEAD5) && a && !strcmp(who, SL_MOD)); return g_claimOk; }
static volatile long g_flag = 1; static volatile long* Flag(const char* n) { CHECK(!strcmp(n, SL_MOD)); return &g_flag; }
static int Add(int o, void (*fn)(void*), void* c, volatile long* gate, const char* who) { (void)o; (void)c; (void)who; CHECK(fn == SlTick && gate == &g_flag); return 1; }
static uint64_t g_tab[0x40]; static uint8_t g_key[0x40];
static void Key(int a, int b, int c) { *(uint16_t*)(g_key + 0x10) = (uint16_t)a; *(uint16_t*)(g_key + 0x12) = (uint16_t)b; *(uint16_t*)(g_key + 0x14) = (uint16_t)c; }
static void Stick(float deg) { F(g_me.in, 0x18) = deg > 360.f ? 6.2831853f : SlWrap(deg / SL_DEG); }
#define FREE 999.f
static void Swing(uint64_t flags) {  // a new move: the game makes a new record for it
    static uint8_t rec[64][0x40]; static int k; uint8_t* const r = rec[k++ & 63];
    Q(r, 0x20) = (uint64_t)g_me.row; Q(g_me.row, 0) = flags; *(uint16_t*)(g_me.row + 0xC) = (uint16_t)(1000 + k); Q(g_me.ctrl, 0xE8) = (uint64_t)r;
    ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body);
}
static void StepOf(Man* m) { ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_TURN / 8])((uint64_t)m->ctrl, (uint64_t)m->body); }
static void Steps(int n) { while (n-- > 0) StepOf(&g_me); }
static int Asked(void) { return ((SlPressFn)(uintptr_t)g_tab[SL_SLOT_PRESS / 8])((uint64_t)g_me.ctrl, (uint64_t)g_key); }
static float Yaw(void) { return F(g_me.body, 0xA4) * SL_DEG; }
static int Near(float a, float b) { return SlOff(a / SL_DEG, b / SL_DEG) * SL_DEG < .6f; }
static void Wait(DWORD ms) { const DWORD t = GetTickCount(); do { SlTick(0); Sleep(10); } while (GetTickCount() - t < ms); }
static void Set(const char* k, int v) { char t[16]; snprintf(t, sizeof t, "%d", v); WritePrivateProfileStringA(SL_MOD, k, t, g_sl_ini); WritePrivateProfileStringA(0, 0, 0, g_sl_ini); SlLoadIni(); }
#define QUICK (1ull << 40)
#define STRONG (1ull << 41)

int main(void) {
    static uint64_t players[0x400], pmode, bucket[32]; static uint8_t mode[0x40], img[0x3000]; static uint64_t world = 1;
    InitializeCriticalSection(&g_logcs);
    GetTempPathA(sizeof g_dir, g_dir); { char* s = strrchr(g_dir, '\\'); if (s && !s[1]) *s = 0; }
    snprintf(g_sl_ini, sizeof g_sl_ini, "%s\\sl_mod_test_%lu.ini", g_dir, GetCurrentProcessId());
    Make(&g_me, 1, 0, 0, 0); Make(&g_f[0], 2, 1, 0, 150); Make(&g_f[1], 3, 1, -90, 160); Make(&g_f[2], 4, 1, 135, 170); Make(&g_f[3], 5, 1, 0, 600);
    // the player table with the list of characters behind it, and the online check
    B = (uintptr_t)img; g_gr_base = B; g_gr_known = 0; g_tr_dlc2 = 0;
    *(uint64_t*)(img + 0x2000) = (uint64_t)players;
    const int gi = GrIndex(0x4745348); CHECK(gi >= 0); g_gr_cache[gi] = 0x2000 + 1;
    pmode = (uint64_t)mode; g_n3_pm = (uint64_t)&pmode; g_n3_pm_state = 1;
    *(uint64_t*)((uint8_t*)players + 0xB98 + 8) = (uint64_t)bucket;
    { Man* const all[5] = {&g_me, &g_f[0], &g_f[1], &g_f[2], &g_f[3]}; uint64_t next = 0; for (int i = 4; i >= 0; --i) { Q(all[i]->chr, 0xE0) = next; next = (uint64_t)all[i]->chr + 0xE0; } bucket[0] = next; }
    static Nioh3CoreApi core; core.version = 4; core.size = sizeof core; core.hook_claim = Claim; core.mod_flag = Flag; core.tick_add = Add;
    CHECK(MtStart(&core, SL_MOD, 418, SlTick, 1));
    g_tab[SL_SLOT_TURN / 8] = (uint64_t)Turn; g_tab[SL_SLOT_START / 8] = (uint64_t)Start; g_tab[SL_SLOT_PRESS / 8] = (uint64_t)Press; g_tab[SL_SLOT_STATE / 8] = (uint64_t)State;
    g_sl_table = g_tab; g_sl_isLocked = IsLocked; g_sl_ray = Ray; g_sl_world = &world; g_sl_once = 1; g_sl_noLock = 0xB3BC;
    Key(0, 0xFFFF, 0xFFFF); Q(g_me.ctrl, 0x260) = (uint64_t)g_key; F(g_me.body, 0x138) = 8.f / SL_DEG;

    Wait(30); CHECK(!g_sl_hook && g_tab[SL_SLOT_TURN / 8] == (uint64_t)Turn && !g_sl_act);                 // the game's code is not there yet
    g_sl_places = 1; Wait(30); CHECK(g_sl_hook == 1 && !g_sl_act);                                         // no character loaded
    players[0xCD * 3] = (uint64_t)g_me.chr; Wait(30); CHECK(g_sl_act && g_sl_list[g_sl_now].n == 4);

    // aimed: the enemy the stick roughly points at, exactly, within six steps; stick and turn speed are the game's again after each call
    CHECK(g_sl_turn == 2 && g_sl_pull == 140 && g_sl_range == 700 && g_sl_forward && g_sl_noHit); Set("Reach", 80); Set("TurnFrames", 3); Stick(FREE); Swing(QUICK); Steps(2); Stick(130); Steps(4); CHECK(g_sl.cid == 4 && Near(Yaw(), 135)); F(g_me.body, 0xA4) = 0; Set("TurnFrames", 6);  // a late flick gets the whole turn
    Stick(-70); Swing(QUICK); CHECK(g_sl.cid == 3 && F(g_me.in, 0x18) == SlWrap(-70 / SL_DEG));
    for (int i = 0; i < 6; ++i) { Steps(1); CHECK(F(g_me.in, 0x18) == SlWrap(-70 / SL_DEG) && F(g_me.body, 0x138) == 8.f / SL_DEG && Near(g_sawStick * SL_DEG, -90)); }
    CHECK(Near(Yaw(), -90));
    F(g_f[1].chr, 0x110) = sinf(-60 / SL_DEG) * 160; F(g_f[1].chr, 0x118) = cosf(-60 / SL_DEG) * 160; Steps(10); CHECK(Near(Yaw(), -60));  // he walks: followed at the game's own speed
    Make(&g_f[1], 3, 1, -90, 160); Q(g_f[1].chr, 0xE0) = (uint64_t)g_f[2].chr + 0xE0; Wait(20);
    // the string: let go it stays on him; a flick takes the next hit to somebody else, a flick right after the button too
    Stick(FREE); Swing(STRONG); Steps(6); CHECK(g_sl.cid == 3 && Near(Yaw(), -90) && F(g_me.in, 0x18) == 6.2831853f);
    Stick(130); Swing(QUICK); Steps(6); CHECK(g_sl.cid == 4 && Near(Yaw(), 135));
    Stick(FREE); Swing(QUICK); Steps(2); Stick(-85); Steps(6); CHECK(g_sl.cid == 3 && Near(Yaw(), -90) && g_sl_say.bits & 1);
    // a swing that finds nobody does not forget him: 54 degrees beside the stick he is his again; and what a swing did is known when it is over
    Sleep(90); Stick(-90); Swing(QUICK); CHECK(g_sl.cid == 3); Stick(20 + 180); Make(&g_f[2], 4, 1, 135, 1500); Q(g_f[2].chr, 0xE0) = (uint64_t)g_f[3].chr + 0xE0; Wait(20); Stick(170); Swing(QUICK); CHECK(!g_sl.c && g_sl_mem); Stick(-144); Swing(QUICK); CHECK(g_sl.cid == 3);
    Q(g_f[1].st, 0x58) = 90; g_sl_doneFull = 0; SlSwingOver(); CHECK(g_sl_done.hit == 1 && !g_sl_done.others); g_sl_doneFull = 0; Swing(QUICK); Q(g_f[0].st, 0x58) = 70; SlSwingOver(); CHECK(!g_sl_done.hit && g_sl_done.others == 1); g_sl_doneFull = 0; Swing(QUICK); SlSwingOver(); CHECK(!g_sl_done.hit && !g_sl_done.others); g_sl_doneFull = 0;
    Make(&g_f[2], 4, 1, 135, 170); Q(g_f[2].chr, 0xE0) = (uint64_t)g_f[3].chr + 0xE0; Wait(20); Stick(-85); Swing(QUICK); CHECK(g_sl.cid == 3);
    // a part that follows by itself stays on him, whatever the stick does
    Key(0xFFFF, 0xFFFF, 0xFFFF); Stick(130); Swing(QUICK); Steps(6); CHECK(g_sl.cid == 3 && Near(Yaw(), -90)); Key(0, 0xFFFF, 0xFFFF);
    // nobody there, not an attack, a leap: the game's own
    F(g_me.body, 0xA4) = 0; Stick(65); Swing(QUICK); Steps(1); CHECK(!g_sl.c && Near(Yaw(), 8) && Near(g_sawStick * SL_DEG, 65));
    Stick(-70); Swing(1ull << 51); Steps(1); CHECK(Near(g_sawStick * SL_DEG, -70));
    Q(g_me.ctrl, 0x1060) = 1ull << 0x2A; Swing(QUICK); Steps(1); CHECK(Near(g_sawStick * SL_DEG, -70)); Q(g_me.ctrl, 0x1060) = 0;
    Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x1638; Steps(1); CHECK(Near(g_sawStick * SL_DEG, -70)); ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); CHECK(Near(g_sawStick * SL_DEG, -70));  // a finishing move
    // a move that faces the stick at its start, and the enemy the game would face instead
    g_snap = 1; F(g_me.body, 0xA4) = 0; Q(g_me.lock, 0x48) = (uint64_t)g_f[0].chr; Stick(-70); Swing(QUICK); CHECK(Near(Yaw(), -90) && g_sawQuiet == (uint64_t)g_f[1].chr && Q(g_me.lock, 0x48) == (uint64_t)g_f[0].chr);
    Q(g_me.lock, 0x48) = 0; Swing(QUICK); CHECK(!g_sawQuiet && !Q(g_me.lock, 0x48)); g_snap = 0;
    // in the air, 3.6 m up: a swing and a kunai go to him; on a ledge that high only the kunai (user 2026-12-30)
    F(g_f[1].chr, 0x114) = 360; Wait(60); CHECK(g_sl_list[g_sl_now].f[SlHas(g_sl_list[g_sl_now].f, 4, (uint64_t)g_f[1].chr, 3)].air == 1); F(g_me.body, 0xA4) = 0; Stick(-70); Swing(QUICK); Steps(6); CHECK(g_sl.cid == 3 && Near(Yaw(), -90) && g_sl_say.bits & 16 && g_sl_say.up == 360);
    g_ledge = 360; Wait(60); Sleep(90); Stick(-70); Swing(QUICK); CHECK(g_sl.cid != 3); *(uint16_t*)(g_me.row + 0xC) = 0x853C; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); CHECK(g_sl.cid == 3); g_ledge = 0; F(g_f[1].chr, 0x114) = 0; Wait(60); Swing(QUICK); CHECK(g_sl.cid == 3 && !(g_sl_say.bits & 16));
    // the lock is lent: to the steps of a move and to the flight of what he throws, only then, only to his target, never while he is really locked on, never to somebody else's
    g_sl_eventOrig = Event; g_sl_aimOrig = Event; Stick(-70); Swing(QUICK); CHECK(g_sl.cid == 3); D(g_me.lock, 0x40) = 5;
    CHECK(SlEventHook((uint64_t)g_me.ctrl, 9, 0, 0) == 9 && g_sawLock == Q(g_f[1].chr, 0) && g_sawNo == 21 && Q(g_me.lock, 0x38) == 0xF && D(g_me.lock, 0x40) == 5 && !g_sl_lentTo); CHECK(SlAimHook((uint64_t)g_me.ctrl, 9, 0, 0) == 9 && g_sawLock == Q(g_f[1].chr, 0));
    SlEventHook((uint64_t)g_f[0].ctrl, 9, 0, 0); CHECK(g_sawLock == 0xF); { const LONG n = g_sl_locked; SlEventHook((uint64_t)g_me.ctrl, 7, 0, 0); CHECK(g_sl_locked == n && g_sl.cid == 3 && Q(g_me.lock, 0x38) == 0xF); }   // a move that begins in there is not one begun locked on
    g_locked = 1; Q(g_me.lock, 0x38) = 0x123; SlEventHook((uint64_t)g_me.ctrl, 9, 0, 0); CHECK(g_sawLock == 0x123); g_locked = 0; Q(g_me.lock, 0x38) = 0xF; Sleep(1600); SlEventHook((uint64_t)g_me.ctrl, 9, 0, 0); CHECK(g_sawLock == 0xF);
    // Severing Spin: on the spot; Heaven Flash: both parts on him, the second although it follows; Haze II: on him although the game does not turn him, and brought to him
    { const int pull = (int)g_sl_pull; Set("Reach", 140); uint16_t* const skill = (uint16_t*)(g_me.row + 0xDC); float* const way = (float*)(g_me.body + 0x170); const uint64_t nt = QUICK | 1ull << 53;
      #define ART(act, sk, fl) do { Swing(fl); *(uint16_t*)(g_me.row + 0xC) = act; *skill = sk; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); } while (0)
      Make(&g_f[1], 3, 1, -90, 300); Q(g_f[1].chr, 0xE0) = (uint64_t)g_f[2].chr + 0xE0; Wait(60); Sleep(90); F(g_me.body, 0xA4) = 0; way[0] = way[2] = 0; Stick(-80); ART(0x6334, 0xAC06, nt); *(uint16_t*)(g_me.row + 0x20) = 5513; Steps(8); CHECK(g_sl.cid == 3 && Near(Yaw(), -90) && !g_sl.pulled && !way[0] && !way[2]);
      Sleep(90); F(g_me.body, 0xA4) = 0; *(uint16_t*)(g_me.row + 0x20) = 1080; ART(0x62A7, 0xAC88, nt); Steps(6); CHECK(Near(Yaw(), -90)); F(g_me.body, 0xA4) = 1.5f; Key(0xFFFF, 0xFFFF, 0xFFFF); ART(0x62A8, 0xAC88, nt); CHECK(!g_sl.own && g_sl.turns); Steps(6); CHECK(Near(Yaw(), -90) && !g_sl.pulled); Key(0, 0xFFFF, 0xFFFF);
      Sleep(90); F(g_me.body, 0xA4) = 0; const float own = F(g_me.body, 0x138); F(g_me.body, 0x138) = 0; way[0] = way[2] = 0; ART(0x6251, 0x6CE4, QUICK); Steps(6); CHECK(Near(Yaw(), -90)); F(g_f[1].chr, 0x110) = sinf(-60 / SL_DEG) * 400; F(g_f[1].chr, 0x118) = cosf(-60 / SL_DEG) * 400; Steps(5); CHECK(Near(Yaw(), -60) && g_sl.pulled > 100.f); F(g_me.body, 0x138) = own;
      *skill = 0xFFFF; *(uint16_t*)(g_me.row + 0x20) = 0; Set("Reach", pull); Make(&g_f[1], 3, 1, -90, 160); Q(g_f[1].chr, 0xE0) = (uint64_t)g_f[2].chr + 0xE0; Wait(60); way[0] = way[2] = 0; F(g_me.body, 0xA4) = 0; Stick(-70); Swing(QUICK); CHECK(g_sl.cid == 3); }
    // somebody else's step
    F(g_f[0].in, 0x18) = 1.f; Q(g_f[0].row, 0) = QUICK; F(g_f[0].body, 0x138) = 8.f / SL_DEG; StepOf(&g_f[0]); CHECK(g_sawStick == 1.f && Near(F(g_f[0].body, 0xA4) * SL_DEG, 8));

    // the first attack of a string through a move in between: its key names no button, it is his own all the same, with the fast turn and a flick; the part right after it follows
    Sleep(90); Key(0xFFFF, 0xFFFF, 0xFFFF); F(g_me.body, 0xA4) = 0; Stick(-70); Swing(QUICK); CHECK(g_sl.own); Steps(6); CHECK(Near(Yaw(), -90)); Swing(QUICK); CHECK(!g_sl.own);
    Sleep(90); Stick(FREE); Swing(QUICK); Steps(2); Stick(130); Steps(1); CHECK(g_sl.cid == 4);
    // the end of a leap, and an action that began locked on: no new swing of his
    Sleep(90); Stick(130); F(g_me.body, 0xA4) = 0; Q(g_me.ctrl, 0x1060) = 1ull << 0x2A; Swing(QUICK); Steps(3); Q(g_me.ctrl, 0x1060) = 0; Sleep(90); Steps(1); CHECK(g_sl.rec && !g_sl.own);
    // the game locks on in the middle of a swing (its option after a hit): counted, and he is left alone from there
    Key(0, 0xFFFF, 0xFFFF); Stick(-70); Swing(QUICK); Steps(1); { const LONG n = g_sl_auto; Q(g_me.lock, 0x38) = 0x123; g_locked = 1; Steps(2); CHECK(g_sl_auto == n + 1 && !g_sl.rec); g_locked = 0; Q(g_me.lock, 0x38) = 0xF; Sleep(90); Steps(1); CHECK(g_sl.rec && !g_sl.own); }
    // 120 steps a second: as many milliseconds
    F(g_me.ctrl, 0x40) = .5f; F(g_me.body, 0xA4) = 0; Swing(QUICK); Steps(6); CHECK(!Near(Yaw(), -90)); Steps(6); CHECK(Near(Yaw(), -90)); F(g_me.ctrl, 0x40) = 1.f;

    // locked on: hands off; the handle of a dead one is nobody
    Q(g_me.lock, 0x38) = 0x123; g_locked = 1; F(g_me.body, 0xA4) = 0; Stick(-70); Swing(QUICK); Steps(3); CHECK(Near(g_sawStick * SL_DEG, -70) && Near(Yaw(), -24) && g_sl_locked == 1);
    g_locked = 0; Swing(QUICK); Steps(1); CHECK(Near(g_sawStick * SL_DEG, -90)); Q(g_me.lock, 0x38) = 0xF;

    // who counts: the living, not his friends, not neutrals, nobody who cannot be locked on to, only characters
    D(g_f[1].team, 0x10) = 0; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); D(g_f[1].team, 0x10) = 2; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); D(g_f[1].team, 0x10) = 1;
    Q(g_f[1].st, 0x58) = 0; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); Q(g_f[1].st, 0x58) = 5; D(g_f[1].st, 0x48) = 1; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); D(g_f[1].st, 0x48) = 0;
    g_f[1].chr[0xB3BC] = 1; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); g_f[1].chr[0xB3BC] = 0; g_f[1].chr[0] = 4; Wait(20); CHECK(g_sl_list[g_sl_now].n == 3); g_f[1].chr[0] = 0x10;
    Q(g_f[1].chr, 0xB0) = 0x10; Wait(20); CHECK(g_sl_list[g_sl_now].n < 4 && g_sl_act); Q(g_f[1].chr, 0xB0) = (uint64_t)g_f[1].team; Wait(20); CHECK(g_sl_list[g_sl_now].n == 4);
    // he dies in the middle of the swing, or his address is somebody new: no target from then on
    Stick(-70); F(g_me.body, 0xA4) = 0; Swing(QUICK); Steps(1); CHECK(g_sl.cid == 3); Q(g_f[1].st, 0x58) = 0; Wait(20); Stick(FREE); Steps(1); CHECK(!g_sl.c && g_sl_lost == 1); Q(g_f[1].st, 0x58) = 5; Wait(20);
    Stick(-70); Swing(QUICK); D(g_f[1].chr, 4) = 77; Steps(1); CHECK(!g_sl.c); D(g_f[1].chr, 4) = 3; Wait(20);

    // a wall between: not aimed at; the wall right behind him is none; gone again: aimed at
    g_wallAt = 60.f; Wait(60); F(g_me.body, 0xA4) = 0; Stick(-70); Swing(QUICK); Steps(1); CHECK(!g_sl.c && Near(g_sawStick * SL_DEG, -70) && g_sl_walls == 1);
    Stick(FREE); Swing(QUICK); CHECK(g_sl.cid == 2);
    g_wallAt = 130.f; Wait(60); Stick(-70); Swing(QUICK); CHECK(g_sl.cid == 3); g_wallAt = 1e9f; Wait(60); CHECK(g_looks > 20 && g_sl_walls == 1);

    // forward + button: forward is toward the one the stick points at, his own number is back afterwards; a dodge with a direction asks as before
    F(g_me.body, 0xA4) = 0; F(g_me.ctrl, 0x310) = .05f; Stick(-80); Key(0x1F, 1, 0xFFFF); CHECK(Asked() == 1 && F(g_me.ctrl, 0x310) == .05f);
    Key(0x1F, 2, 0xFFFF); CHECK(Asked() == 0); Key(0x1F, 1, 0xFFFF); Stick(65); CHECK(Asked() == 0); Stick(FREE); CHECK(Asked() == 0);
    Stick(-80); Set("Forward", 0); CHECK(Asked() == 0); Set("Forward", 1); CHECK(Asked() == 1); g_locked = 1; Q(g_me.lock, 0x38) = 5; CHECK(Asked() == 0); g_locked = 0; Q(g_me.lock, 0x38) = 0xF;
    { static _Alignas(16) uint8_t pad[0x700]; pad[0x61C] = 1; F(pad, 0x618) = .1f; SlFwdAfter((uint64_t)pad); CHECK(Near(F(pad, 0x618) * SL_DEG, -90)); F(pad, 0x618) = .1f; Stick(65); SlFwdAfter((uint64_t)pad); CHECK(F(pad, 0x618) == .1f);
      Stick(-80); pad[0x61C] = 0; SlFwdAfter((uint64_t)pad); CHECK(F(pad, 0x618) == .1f); SlFwdAfter(0x10); }
    F(g_me.ctrl, 0x310) = 0; Key(0, 0xFFFF, 0xFFFF);

    // reach: somebody just out of reach
    #define WAY F(g_me.body, 0x178)
    Make(&g_f[0], 2, 1, 0, 250); Q(g_f[0].chr, 0xE0) = (uint64_t)g_f[1].chr + 0xE0; Wait(20); Stick(0); F(g_me.body, 0xA4) = 0;
    { float z = 0; Swing(QUICK); for (int i = 0; i < 20; ++i) { WAY = 3.f; Steps(1); const float by = WAY - 3.f; CHECK(by >= 0.f && by <= SL_PULL_SPEED + .01f); z += by; F(g_me.chr, 0x118) += by; } CHECK(z > 55.f && z <= 250.f - SL_REACH + .1f && fabsf(g_sl.pulled - z) < .1f); }  // added to what is there
    F(g_me.chr, 0x118) = 0; WAY = 0; const int rays = g_rays; Swing(QUICK); Steps(3); CHECK(WAY > 0.f && g_rays - rays <= 4);
    WAY = 0; g_hole = 1; Swing(QUICK); Steps(5); CHECK(WAY == 0.f && g_sl_say.bits & 2); g_hole = 0;                                                            // no ground in front of him
    WAY = 0; Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x42B7; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(5); CHECK(g_sl.cid == 2 && WAY == 0.f && Near(g_sawStick * SL_DEG, 0));  // a Guardian Spirit skill: aimed, not carried
    WAY = 0; Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x28B6; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(5); CHECK(g_sl.cid == 2 && WAY == 0.f && Near(g_sawStick * SL_DEG, 0));  // a talisman: the same
    WAY = 0; Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x84D0; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(5); CHECK(g_sl.cid == 2 && WAY == 0.f && Near(g_sawStick * SL_DEG, 0));  // ninjutsu: the same
    // what he throws gets the target: only kind 1, only if the shot asks for a lock-on target, only his own, not locked on, not a gun, not long after, not when somebody has one already
    { static uint8_t shot[0x200]; g_sl_shotFlag = 0x1C9; shot[0x1C9] = 1; g_shotBy = (uint64_t)g_me.chr; g_sl_shotOwner = ShotBy; g_sl_shotOrig = ShotWho; const uint64_t s = (uint64_t)shot, he = (uint64_t)g_f[0].chr; const LONG n = g_sl_shots;
      CHECK(SlShotHook(s, 1) == he && g_sl_shots == n + 1); CHECK(!SlShotHook(s, 0) && !SlShotHook(s, 2) && !SlShotHook(s, 3)); g_shotTo = 77; CHECK(SlShotHook(s, 1) == 77); g_shotTo = 0; shot[0x1C9] = 0; CHECK(!SlShotHook(s, 1)); shot[0x1C9] = 1; g_shotBy = he; CHECK(!SlShotHook(s, 1)); g_shotBy = (uint64_t)g_me.chr;
      Q(g_me.lock, 0x38) = 0x123; g_locked = 1; CHECK(!SlShotHook(s, 1)); g_locked = 0; Q(g_me.lock, 0x38) = 0xF; *(uint16_t*)(g_me.row + 0xC) = 0x6D64; CHECK(!SlShotHook(s, 1)); *(uint16_t*)(g_me.row + 0xC) = 0x84D0; g_flag = 0; CHECK(!SlShotHook(s, 1)); g_flag = 1; CHECK(SlShotHook(s, 1) == he);
      const LONGLONG was = g_sl_last; LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_sl_last = was - 2 * f.QuadPart; CHECK(!SlShotHook(s, 1)); g_sl_last = SlNow(); g_sl_shotOwner = (uint64_t (*)(uint64_t))(uintptr_t)16; CHECK(!SlShotHook(s, 1)); g_sl_shotOwner = ShotBy; }
    // ninjutsu the game does not turn: he turns to his target, and the mark is there again after every call; a martial art with the same mark turns in its first frames only; a step or a change of stance with it stays the game's
    { const uint64_t mark = QUICK | SL_NOTURN_BIT; F(g_me.body, 0xA4) = 2.f; Stick(0); Swing(QUICK); Q(g_me.row, 0) = mark; *(uint16_t*)(g_me.row + 0xC) = 0x853B; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body);
      for (int k = 0; k < 6; ++k) { Steps(1); CHECK(Q(g_me.row, 0) == mark); } CHECK(g_sl.cid == 2 && Near(Yaw(), 0));
      F(g_me.body, 0xA4) = 2.f; *(uint16_t*)(g_me.row + 0xC) = 0x6248; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); g_sl_say.bits = 0; F(g_me.body, 0x138) = 0;
      for (int k = 0; k < 6; ++k) { Steps(1); CHECK(Q(g_me.row, 0) == mark && F(g_me.body, 0x138) == 0.f); } CHECK(g_sl.cid == 2 && Near(Yaw(), 0) && g_sl_say.bits & 8);
      F(g_me.body, 0xA4) = 1.f; F(g_me.body, 0x138) = .1f; Steps(3); CHECK(F(g_me.body, 0xA4) == 1.f); F(g_me.body, 0x138) = 0;   // later in it the direction is the game's
      Set("TurnFrames", 2);
      F(g_me.body, 0xA4) = 3.f; Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x6334; Q(g_me.row, 0) = mark | 0x200; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(3); CHECK(Near(Yaw(), 0));
      #define NOT_(FL, MO) do { F(g_me.body, 0xA4) = 2.f; Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x62A7; *(uint16_t*)(g_me.row + 0x20) = (MO); Q(g_me.row, 0) = (FL); ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(5); CHECK(F(g_me.body, 0xA4) == 2.f && Q(g_me.row, 0) == (FL)); *(uint16_t*)(g_me.row + 0x20) = 0; } while (0)
      NOT_(mark | 0x8400, 5000); NOT_(mark | 0x1000000000ull, 5000); NOT_(mark, 1080); Set("TurnFrames", 0); NOT_(mark, 5000); Set("TurnFrames", 6);
      F(g_me.body, 0x138) = 8.f / SL_DEG; F(g_me.body, 0xA4) = 0; WAY = 0; }
    // the stick held the same: somebody steps in between them, the string stays on the far one; a Ki Pulse or a Flux of 1.2 s in between does not end it; after two seconds it is a new string
    { Swing(QUICK); CHECK(g_sl.cid == 2); Make(&g_f[1], 3, 1, 5, 120); Q(g_f[1].chr, 0xE0) = (uint64_t)g_f[2].chr + 0xE0; Wait(20); Swing(QUICK); CHECK(g_sl.cid == 2); Stick(FREE); Sleep(1200); Swing(QUICK); CHECK(g_sl.cid == 2 && g_sl.own); Sleep(2100); Swing(QUICK); CHECK(g_sl.cid == 3);
      Stick(5); Swing(QUICK); CHECK(g_sl.cid == 3); Stick(0); Make(&g_f[1], 3, 1, -90, 160); Q(g_f[1].chr, 0xE0) = (uint64_t)g_f[2].chr + 0xE0; Wait(20); Sleep(2100); }
    WAY = 0; Stick(20); Swing(QUICK); *(uint16_t*)(g_me.row + 0xC) = 0x6D61; ((SlStepFn)(uintptr_t)g_tab[SL_SLOT_START / 8])((uint64_t)g_me.ctrl, (uint64_t)g_me.body); Steps(5); CHECK(WAY == 0.f && Near(g_sawStick * SL_DEG, 20) && !g_sl.rec); Stick(0); F(g_me.body, 0xA4) = 0;  // the bow: not touched, the game gets his own stick
    g_air = 1; Swing(QUICK); Steps(5); CHECK(WAY == 0.f); g_air = 0; Set("Reach", 0); Swing(QUICK); Steps(5); CHECK(WAY == 0.f); Set("Reach", 80);
    F(g_f[0].chr, 0x118) = 400; Swing(QUICK); Steps(5); CHECK(g_sl.cid == 2 && WAY == 0.f);                                                                       // too far: aimed at, not slid to
    F(g_f[0].chr, 0x118) = 250; F(g_f[0].chr, 0x114) = 120; Swing(QUICK); Steps(5); CHECK(g_sl.cid == 2 && WAY == 0.f); F(g_f[0].chr, 0x114) = 0;                   // on a ledge
    F(g_me.body, 0xA4) = SL_PI; Swing(QUICK); Steps(1); CHECK(WAY == 0.f); Steps(5); CHECK(WAY > 0.f);                                                             // he looks at him first
    WAY = 0; Key(0xFFFF, 0xFFFF, 0xFFFF); Swing(QUICK); Steps(5); CHECK(WAY == 0.f); Key(0, 0xFFFF, 0xFFFF);

    // settings, off, online, loads, unreadable
    F(g_me.body, 0xA4) = 0; Stick(-70); Set("TurnFrames", 0); Swing(QUICK); Steps(1); CHECK(Near(Yaw(), -8)); Set("TurnFrames", 6);
    Set("Range", 9999); CHECK(g_sl_range == 1200); Set("Range", 1); CHECK(g_sl_range == 300); Set("Range", 700); Set("Reach", -4); CHECK(g_sl_pull == 0); Set("Reach", 80);
    #define OWN() (F(g_me.body, 0xA4) = 0, Stick(-70), Swing(QUICK), Steps(1), Near(g_sawStick * SL_DEG, -70) && Near(Yaw(), -8))
    CHECK(!OWN()); g_flag = 0; CHECK(OWN()); g_flag = 1; CHECK(!OWN());
    D(mode, 0x34) = 2; Wait(300); CHECK(!g_sl_act && OWN()); D(mode, 0x34) = 1; Wait(300); CHECK(OWN()); D(mode, 0x34) = 0; Wait(300); CHECK(!OWN());
    g_n3_pm_state = -1; Wait(300); CHECK(OWN()); g_n3_pm_state = 1; Wait(300); CHECK(!OWN());
    players[0xCD * 3] = 0; Wait(30); CHECK(!g_sl_act && OWN()); players[0xCD * 3] = (uint64_t)g_me.chr; Wait(300); CHECK(!OWN());
    Q(g_me.ctrl, 0x260) = 0; CHECK(!OWN()); Q(g_me.ctrl, 0x260) = 0x10; F(g_me.body, 0xA4) = 0; Swing(QUICK); Steps(1); CHECK(F(g_me.in, 0x18) == SlWrap(-70 / SL_DEG)); Q(g_me.ctrl, 0x260) = (uint64_t)g_key;
    Q(g_me.ctrl, 8) = 0x10; F(g_me.body, 0xA4) = 0; StepOf(&g_me); CHECK(F(g_me.in, 0x18) == SlWrap(-70 / SL_DEG)); Q(g_me.ctrl, 8) = (uint64_t)g_me.lock;
    // more enemies than the list holds: the closest ones are on it
    { static Man many[40]; uint64_t next = 0; for (int i = 0; i < 40; ++i) { Make(&many[i], (uint32_t)(100 + i), 1, 170, 300.f + (float)((i * 7) % 40) * 10.f); Q(many[i].chr, 0xE0) = next; next = (uint64_t)many[i].chr + 0xE0; }
      bucket[2] = next; Wait(20); const LONG w = g_sl_now; CHECK(g_sl_list[w].n == SL_FOES && SlHas(g_sl_list[w].f, SL_FOES, (uint64_t)g_f[1].chr, 3) >= 0 && SlHas(g_sl_list[w].f, SL_FOES, (uint64_t)g_f[2].chr, 4) >= 0);
      const float me[3] = {0, 0, 0}; float far_ = 0; for (int i = 0; i < SL_FOES; ++i) { const float d = SlDist(&g_sl_list[w].f[i], me); if (d > far_) far_ = d; } CHECK(far_ < 520.f); bucket[2] = 0; }
    // the line test faults: once in the log, then without it
    g_sl_world = (const uint64_t*)0x10; Wait(20); CHECK(!g_sl_ray && g_sl_act && g_sl_list[g_sl_now].n == 4 && !OWN());
    // the game's lock-on after a hit: a call site as in the game, through the real hook. No while the mod acts, else what the game says
    g_sl_world = &world; g_sl_ray = Ray; Q(g_me.ctrl, 8) = (uint64_t)g_me.lock; Wait(300);
    { uint8_t* const code = VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
      static const uint8_t asks[] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3}, yes[] = {0xB0, 0x01, 0xC3};  // sub rsp,28; call +20; add rsp,28; ret | mov al,1; ret
      memcpy(code, asks, sizeof asks); memcpy(code + 0x20, yes, 3); uint8_t (*const ask)(void) = (uint8_t (*)(void))code;
      CHECK(ask() == 1); g_sl_hitSite = code + 4; g_mt_core = &core; core.hook_claim = 0; SlHookHitLock(); core.hook_claim = Claim;
      CHECK(g_sl_act && ask() == 0 && g_sl_kept == 1); Set("NoHitLock", 0); CHECK(ask() == 1); Set("NoHitLock", 1); CHECK(ask() == 0);
      g_flag = 0; CHECK(ask() == 1); g_flag = 1; CHECK(ask() == 0);
      D(mode, 0x34) = 2; Wait(300); CHECK(ask() == 1); D(mode, 0x34) = 0; Wait(300); CHECK(ask() == 0 && g_sl_kept == 4); }
    // another mod has the table: nothing is changed
    { static uint64_t t2[0x40]; memcpy(t2, g_tab, sizeof t2); g_sl_table = t2; g_claimOk = 0; CHECK(SlHook() == -1 && !memcmp(t2, g_tab, sizeof t2)); g_claimOk = 1; g_sl_table = g_tab; }
    DeleteFileA(g_sl_ini);
    puts(bad ? "FAILED" : "soft lock mod: ok");
    return bad != 0;
}
