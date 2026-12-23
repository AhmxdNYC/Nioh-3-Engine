// hm_mod_test.c - the whole of Heavier Movement with stand-ins: a gravity step with the game's first bytes, characters, the parameter
// table, Core. Who is changed and who is not, the hook, the sliders read live, online, transformed, leaps, the mod turned off.
#include "../heaviermove.c"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
#define F(p, o) (*(float*)((uint8_t*)(p) + (o)))
#define Q(p, o) (*(uint64_t*)((uint8_t*)(p) + (o)))

static float g_G = -0.5f, g_C = -20.f, g_lastStep;
static int g_calls, g_landNow, g_claimOk = 1, g_claims, g_adds;
static void Gravity(uint64_t body, float step, uint8_t dbl) {  // as read in the game's code
    float v = F(body, 0x14); const float lim = dbl ? g_C * 2.f : g_C;
    ++g_calls; g_lastStep = step;
    if (v < 0.f && g_landNow) { F(body, 0x14) = 0.f; return; }
    if (!(step > 0.f)) return;
    v += g_G * step; F(body, 0x14) = v < lim ? lim : v;
}
static float Lookup(uint64_t t, uint32_t id) { CHECK(t == 0x7777); return id == HM_P_GRAVITY ? g_G : id == HM_P_LIMIT ? g_C : 0.f; }
static int Claim(uintptr_t a, uint32_t n, const char* who) { ++g_claims; CHECK((a == (uintptr_t)g_hm_site || a == (uintptr_t)g_hm_rateSite || a == (uintptr_t)g_hm_turnSite) ? n == HM_HEAD : a == (uintptr_t)g_hm_hitSite && n == HM_HIT_HEAD); CHECK(!strcmp(who, HM_MOD)); return g_claimOk; }
static volatile long g_flag = 1;
static volatile long* Flag(const char* n) { CHECK(!strcmp(n, HM_MOD)); return &g_flag; }
static int Add(int o, void (*fn)(void*), void* c, volatile long* gate, const char* who) { (void)o; (void)c; (void)who; ++g_adds; CHECK(fn == HmTick && gate == &g_flag); return 1; }

typedef struct { uint8_t chr[0xC000], anim[0x1400], act[0x40], row[0x40], ai[0x40], ctrl[0x1100], body[0x200], st[0x200]; } Man;
static Man g_me, g_foe;
static void Make(Man* m) {
    memset(m, 0, sizeof *m);
    Q(m->chr, 0x3B0) = (uint64_t)m->ai; Q(m->chr, 0x3A0) = (uint64_t)m->st; Q(m->ai, 8) = (uint64_t)m->ctrl;
    Q(m->chr, 0x40) = (uint64_t)m->anim; Q(m->ctrl, 0xE8) = (uint64_t)m->act; Q(m->act, 0x20) = (uint64_t)m->row; F(m->anim, 0x324) = 1.f;
    for (int i = 0; i < 5; ++i) F(m->anim, 0xDE8 + i * 0x90) = 1.f;
    Q(m->ctrl, 0xE0) = (uint64_t)m->chr; Q(m->ctrl, 0x20) = (uint64_t)m->body; Q(m->body, 0x180) = (uint64_t)m->chr;
}
// high up like the game's code: Wine gives low addresses, and the search for memory near the hook starts 0x70000000 below it
static uint8_t* CodePage(void) {
    for (uintptr_t a = 0x240000000; a < 0x260000000; a += 0x100000) { void* p = VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (p) return (uint8_t*)p; }
    return 0;
}
static float g_buff = 1.f; static int g_plays;
static float Rate(uint64_t ctrl) { (void)ctrl; return g_buff; }              // the game's own factor
static void Play(uint64_t anim, float v, uint8_t layer) { ++g_plays; F(anim, layer ? 0xDE8 + (layer - 1) * 0x90 : 0x324) = v; }
static uint8_t* g_ratePage;
// the game's call for a character: his own controller in rbx, in rcx that one or his owner's
static float SpeedFor(uint64_t self, uint64_t given) {
    static uint8_t* p;
    static const uint8_t call[] = {0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB, 0x48, 0x89, 0xD1, 0x41, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
    if (!p) { p = CodePage(); memcpy(p, call, sizeof call); }  // push rbx; sub rsp,20; mov rbx,rcx; mov rcx,rdx; call r8; add rsp,20; pop rbx; ret
    return ((float (*)(uint64_t, uint64_t, void*))(void*)p)(self, given, g_ratePage);
}
static float Speed(Man* m) { return ((HmRateFn)(void*)g_ratePage)((uint64_t)m->ctrl); }
static int Near(float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; }
static void Act(Man* m, int id, int nograv) { *(uint16_t*)(m->row + 0xC) = (uint16_t)id; Q(m->row, 0) = nograv ? 1ull << 32 : 0; }
static float g_yawAim, g_sawSpeed; static int g_turnSets;
static void Turn(uint64_t ctrl, uint64_t body) {  // the game's turn step for a steered move, as read in its code (without the easing in)
    g_sawSpeed = F(body, 0x138);
    const float most = g_sawSpeed * F(ctrl, 0x40), d = g_yawAim - F(body, 0xA4);
    F(body, 0xA4) += d > most ? most : d < -most ? -most : d;
    if (g_turnSets) F(body, 0x138) = 0.2f;
}
static uint8_t* g_turnPage;
static float TurnStep(Man* m) { ((HmTurnFn)(void*)g_turnPage)((uint64_t)m->ctrl, (uint64_t)m->body); return g_sawSpeed; }
static void SetTurnKey(const char* key, int pct) {
    char t[16]; snprintf(t, sizeof t, "%d", pct); WritePrivateProfileStringA(HM_MOD, key, t, g_hm_ini);
    WritePrivateProfileStringA(0, 0, 0, g_hm_ini);
    HmLoadIni();
}
static void SetTurn(int pct) { SetTurnKey("TurnSpeed", pct); }
static void SetAttackTurn(int pct) { SetTurnKey("AttackTurnSpeed", pct); }
// one hit, as read in the game's code
static struct { uint8_t raw[0x400]; } g_hit; static uint8_t g_hitRow[0x40]; static Man *g_hitA, *g_hitB; static int g_counts = 1, g_hits;
static uint8_t HitCounts(uint64_t h) { CHECK(h == (uint64_t)&g_hit); return (uint8_t)g_counts; }
static uint64_t HitA(uint64_t h) { (void)h; return g_hitA ? (uint64_t)g_hitA->ctrl : 0; }
static uint64_t HitB(uint64_t h) { (void)h; return (uint64_t)g_hitB->ctrl; }
static uint64_t HitFn(uint64_t h) {
    ++g_hits; if (!g_counts) return 7;
    const int w = g_hitRow[0x22], n = *(uint16_t*)(g_hitRow + 0x24), o = *(int*)(h + 0x2E4); const float t = F(h, 0x2E8);
    if (w <= 2 && n != 0xFFFF) { if (w && g_hitA) F(g_hitA->ctrl, 0x490) = (float)n; if (w != 1) F(g_hitB->ctrl, 0x488) = (float)n; }
    if (o >= 0 && o <= 2 && t >= 0.f) { if (o && g_hitA) F(g_hitA->ctrl, 0x490) = t; if (o != 1) F(g_hitB->ctrl, 0x488) = t; }
    return 7;
}
static uint8_t* g_hitPage; static float g_fa, g_fb;
static void Hit(Man* a, Man* b, int who, int time) {
    g_hitA = a; g_hitB = b; g_hitRow[0x22] = (uint8_t)who; *(uint16_t*)(g_hitRow + 0x24) = (uint16_t)time;
    if (a) F(a->ctrl, 0x490) = 0.f; F(b->ctrl, 0x488) = 0.f;
    CHECK(((HmHitFn)(void*)g_hitPage)((uint64_t)&g_hit) == 7);
    g_fa = a ? F(a->ctrl, 0x490) : -1.f; g_fb = F(b->ctrl, 0x488);
}
static uint8_t *g_page; static uint8_t g_img[0x3000];
static float Step(Man* m, float v, float step, int dbl) {  // one step through the hooked code
    F(m->body, 0x14) = v;
    ((HmGravityFn)(void*)g_page)((uint64_t)m->body, step, (uint8_t)dbl);
    return F(m->body, 0x14);
}
static void SetJump(int rise, int drop) {
    char t[16];
    snprintf(t, sizeof t, "%d", rise); WritePrivateProfileStringA(HM_MOD, "JumpRise", t, g_hm_ini);
    snprintf(t, sizeof t, "%d", drop); WritePrivateProfileStringA(HM_MOD, "JumpFall", t, g_hm_ini);
    WritePrivateProfileStringA(0, 0, 0, g_hm_ini);
    HmLoadIni();
}
static void Set(int fall, int top) {
    char t[16];
    snprintf(t, sizeof t, "%d", fall); WritePrivateProfileStringA(HM_MOD, "FallWeight", t, g_hm_ini);
    snprintf(t, sizeof t, "%d", top); WritePrivateProfileStringA(HM_MOD, "TopFallSpeed", t, g_hm_ini);
    WritePrivateProfileStringA(0, 0, 0, g_hm_ini);
    HmLoadIni();
}
static void SetStop(int pct) {
    char t[16]; snprintf(t, sizeof t, "%d", pct); WritePrivateProfileStringA(HM_MOD, "HitStop", t, g_hm_ini);
    WritePrivateProfileStringA(0, 0, 0, g_hm_ini);
    HmLoadIni();
}
static void SetAnim(int pct) {
    char t[16]; snprintf(t, sizeof t, "%d", pct); WritePrivateProfileStringA(HM_MOD, "AnimationSpeed", t, g_hm_ini);
    WritePrivateProfileStringA(0, 0, 0, g_hm_ini);
    HmLoadIni();
}
static void Wait(DWORD ms) { const DWORD t = GetTickCount(); do { HmTick(0); Sleep(10); } while (GetTickCount() - t < ms); }

int main(void) {
    static uint64_t players[0x400], pmode, tabObj[0x60], tab; static uint8_t mode[0x40];
    InitializeCriticalSection(&g_logcs);
    GetTempPathA(sizeof g_dir, g_dir); { char* s = strrchr(g_dir, '\\'); if (s && !s[1]) *s = 0; }
    snprintf(g_hm_ini, sizeof g_hm_ini, "%s\\hm_mod_test_%lu.ini", g_dir, GetCurrentProcessId());
    Make(&g_me); Make(&g_foe);
    // the game's gravity step: its real first two instructions, then the stand-in
    g_page = CodePage();
    static const uint8_t head[HM_HEAD] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08};
    const uint64_t to = (uint64_t)(uintptr_t)Gravity;
    memcpy(g_page, head, HM_HEAD); g_page[7] = 0xFF; g_page[8] = 0x25; memset(g_page + 9, 0, 4); memcpy(g_page + 13, &to, 8);
    g_ratePage = CodePage();
    const uint64_t toRate = (uint64_t)(uintptr_t)Rate;
    memcpy(g_ratePage, g_page, 13); memcpy(g_ratePage + 13, &toRate, 8);
    g_hm_rateSite = g_ratePage; g_hm_play = Play;
    g_hm_site = g_page; g_hm_lookup = Lookup; tabObj[0x230 / 8] = 0x7777; tab = (uint64_t)tabObj; g_hm_table = &tab;
    // the player table and the online check
    B = (uintptr_t)g_img; g_gr_base = B; g_gr_known = 0; g_tr_dlc2 = 0;
    *(uint64_t*)(g_img + 0x2000) = (uint64_t)players;
    const int gi = GrIndex(0x4745348); CHECK(gi >= 0); g_gr_cache[gi] = 0x2000 + 1;
    CHECK(PlayerChar() == 0);
    pmode = (uint64_t)mode; g_n3_pm = (uint64_t)&pmode; g_n3_pm_state = 1;
    static Nioh3CoreApi core; core.version = 4; core.size = sizeof core; core.hook_claim = Claim; core.mod_flag = Flag; core.tick_add = Add;
    CHECK(MtStart(&core, HM_MOD, 420, HmTick, 1) && g_adds == 1);

    Set(0, 0); Wait(30);
    CHECK(!g_hm_hooked && !memcmp(g_page, head, HM_HEAD));                    // code not unpacked yet, sliders at 0
    g_hm_places = 1; players[0xCD * 3] = (uint64_t)g_me.chr; Wait(30);
    CHECK(!g_hm_hooked && !g_claims && !memcmp(g_page, head, HM_HEAD));       // found, but at 0 nothing is hooked
    Set(100, 0); Wait(30);
    CHECK(g_hm_hooked && g_claims == 1 && g_page[0] == 0xE9 && g_hm_act == 1 && g_hm_cap == g_C && g_hm_g == g_G);

    CHECK(Step(&g_me, -5.f, 1.f, 0) == -6.f && g_lastStep == 2.f && g_calls == 1);  // twice the gravity, the game's code ran once
    CHECK(Step(&g_me, 5.f, 1.f, 0) == 4.5f && Step(&g_me, 0.f, 1.f, 0) == -0.5f);   // rising, the top of a jump
    CHECK(Step(&g_me, -5.f, 0.f, 0) == -5.f);                                 // paused / a move without gravity
    CHECK(Step(&g_me, -19.8f, 1.f, 0) == g_C);                                // the game's limit holds
    CHECK(Step(&g_foe, -5.f, 1.f, 0) == -5.5f);                               // an enemy
    Set(100, 50);
    CHECK(Step(&g_me, -19.8f, 1.f, 0) == -20.8f && Step(&g_me, -29.9f, 1.f, 0) == -30.f && Step(&g_foe, -19.8f, 1.f, 0) == g_C);
    CHECK(Step(&g_me, -39.8f, 1.f, 1) == g_C * 2.f);
    g_landNow = 1; CHECK(Step(&g_me, -25.f, 1.f, 0) == 0.f); g_landNow = 0;   // landing stays the game's
    Q(g_me.ctrl, 0x1060) = 1ull << 0x2B; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f);  // leaps
    Q(g_me.ctrl, 0x1060) = 1ull << 0x2A; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f && g_hm_nLeap == 2);
    Q(g_me.ctrl, 0x1060) = ~(3ull << 0x2A); CHECK(Step(&g_me, -5.f, 1.f, 0) == -6.f); Q(g_me.ctrl, 0x1060) = 0;
    g_me.st[0x188] = 2; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f && g_hm_nForm == 1); g_me.st[0x188] = 0xFD; CHECK(Step(&g_me, -5.f, 1.f, 0) == -6.f);  // transformed
    static uint8_t other[0x200]; Q(g_me.ctrl, 0xA0) = (uint64_t)other; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f); Q(g_me.ctrl, 0xA0) = 0;  // not the body that moves him
    Q(g_me.ctrl, 0xE0) = 0; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f); Q(g_me.ctrl, 0xE0) = (uint64_t)g_me.chr;
    Q(g_me.chr, 0x3B0) = 0x10; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f); Q(g_me.chr, 0x3B0) = (uint64_t)g_me.ai;  // unreadable: the game's own
    g_flag = 0; CHECK(Step(&g_me, -5.f, 1.f, 0) == -5.5f); g_flag = 1;        // turned off on the Mods page
    Wait(500); CHECK(!g_hm_n && !g_hm_nLeap && !g_hm_nForm);                  // the fall was said and forgotten

    *(int32_t*)(mode + 0x34) = 2; Wait(300); CHECK(!g_hm_act && Step(&g_me, -5.f, 1.f, 0) == -5.5f);  // co-op
    *(int32_t*)(mode + 0x34) = 0; Wait(300); CHECK(g_hm_act);
    g_n3_pm_state = -1; Wait(300); CHECK(!g_hm_act); g_n3_pm_state = 1; Wait(300); CHECK(g_hm_act);    // cannot tell: off
    Set(0, 0); Wait(30); CHECK(!g_hm_act && Step(&g_me, -5.f, 1.f, 0) == -5.5f && Step(&g_me, -19.8f, 1.f, 0) == g_C);
    Set(1000, -7); CHECK(g_hm_fall == HM_FALL_MAX && g_hm_top == 0); Wait(30); CHECK(g_hm_act && g_claims == 1);

    // jumps
    CHECK(!g_hm_rateHooked && !memcmp(g_ratePage, head, HM_HEAD) && Speed(&g_me) == 1.f);  // fall sliders alone do not touch the play speed
    Set(0, 0); SetJump(25, 50); Wait(30);
    CHECK(g_hm_rateHooked && g_claims == 2 && g_ratePage[0] == 0xE9 && g_hm_act);
    static uint8_t row2[0x40];
    #define H(h) (F(g_me.body, 0x18C) = (h), Speed(&g_me))
    F(g_me.body, 0x18C) = 900.f;  // from the last jump
    g_buff = 1.1f; Act(&g_me, 2101, 1); CHECK(Speed(&g_me) == 1.1f && !g_plays);       // the takeoff keeps its speed
    Act(&g_me, 2102, 1); Act(&g_foe, 2102, 1);
    CHECK(Near(Speed(&g_me), 1.1f * 1.25f) && g_plays == 6 && Near(F(g_me.anim, 0x324), 1.25f) && Near(F(g_me.anim, 0xDE8 + 4 * 0x90), 1.25f));
    CHECK(Near(Speed(&g_me), 1.1f * 1.25f) && g_plays == 6 && Speed(&g_foe) == 1.1f);  // told once; an enemy's jump is his own
    H(6.f); H(94.f); H(90.f); CHECK(Near(Speed(&g_me), 1.1f * 1.25f));                  // ground, standing height, a dip: no way down yet
    for (float h = 100.f; h <= 300.f; h += 20.f) H(h);
     CHECK(Near(Speed(&g_me), 1.1f * 1.25f));
    SetJump(100, 100); H(299.f); CHECK(Near(Speed(&g_me), 1.1f * 1.25f));              // the slider counts from the next jump on
    H(290.f); CHECK(Near(Speed(&g_me), 1.1f * 1.5f) && g_plays == 12 && Near(F(g_me.anim, 0x324), 1.5f));
    memcpy(row2, g_me.row, sizeof row2); *(uint16_t*)(row2 + 0xC) = 2109; Q(g_me.act, 0x20) = (uint64_t)row2;  // double jump: up again
    CHECK(Near(Speed(&g_me), 1.1f * 2.f) && g_hm_doneFull && g_hm_done.j.id == 2102 && g_hm_done.j.down && g_hm_done.j.top == 300.f && g_hm_done.j.last == 290.f);
    Wait(30); CHECK(!g_hm_doneFull);
    Q(g_me.act, 0x20) = (uint64_t)g_me.row; Act(&g_me, 1063, 0);                        // air attack: its own speed, the animation back to 1
    CHECK(Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f) && Step(&g_me, -5.f, 1.f, 0) == -5.5f);
    Act(&g_me, 777, 1); CHECK(Speed(&g_me) == 1.1f); Step(&g_me, 0.f, 0.f, 0); Step(&g_me, 0.f, 0.f, 0); CHECK(g_hm_otherN == 1 && g_hm_other[0] == 777);  // unknown: written down only
    g_flag = 0; Act(&g_me, 778, 1); Step(&g_me, 0.f, 0.f, 0); CHECK(g_hm_act && g_hm_otherN == 1); g_flag = 1;  // the mod is off: not even written down
    Act(&g_me, 2102, 0); CHECK(Speed(&g_me) == 1.1f);                                    // the number alone is not enough
    Act(&g_me, 2102, 1);
    Q(g_me.ctrl, 0x1060) = 1ull << 0x2A; CHECK(Speed(&g_me) == 1.1f); Q(g_me.ctrl, 0x1060) = 0;
    g_me.st[0x188] = 2; CHECK(Speed(&g_me) == 1.1f); g_me.st[0x188] = 0;
    CHECK(Near(Speed(&g_me), 2.2f)); g_flag = 0; CHECK(Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f)); g_flag = 1;  // off in mid-jump
    CHECK(Near(Speed(&g_me), 2.2f)); *(int32_t*)(mode + 0x34) = 2; Wait(300); CHECK(Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f));  // co-op
    *(int32_t*)(mode + 0x34) = 0; Wait(300);
    Q(g_me.chr, 0x40) = 0; CHECK(Near(Speed(&g_me), 2.2f)); Q(g_me.chr, 0x40) = (uint64_t)g_me.anim;
    Q(g_me.ctrl, 0xE8) = 0x10; CHECK(Speed(&g_me) == 1.1f); Q(g_me.ctrl, 0xE8) = (uint64_t)g_me.act;  // unreadable
    Act(&g_me, 2000, 0); Speed(&g_me); SetJump(0, 0); Act(&g_me, 2102, 1); Wait(30); CHECK(!g_hm_act && Speed(&g_me) == 1.1f);
    Act(&g_me, 2000, 0); Act(&g_foe, 2000, 0); Set(100, 0); Wait(30); CHECK(g_hm_act);

    players[0xCD * 3] = 0; Wait(30); CHECK(!g_hm_act);                        // a load
    g_C = 20.f; players[0xCD * 3] = (uint64_t)g_foe.chr; Wait(30); CHECK(!g_hm_act);  // the game's values make no sense: off
    g_C = -20.f; Wait(2300); CHECK(g_hm_act && Step(&g_foe, -5.f, 1.f, 0) == -6.f && Step(&g_me, -5.f, 1.f, 0) == -5.5f);  // later they do; the new character

    // animation speed: a factor on everything the player does, alone or with the jump sliders; nobody else, not online
    players[0xCD * 3] = (uint64_t)g_me.chr; Set(0, 0); Speed(&g_me); Wait(300); Speed(&g_me);
    F(g_me.anim, 0x324) = 1.f; for (int i = 0; i < 5; ++i) F(g_me.anim, 0xDE8 + i * 0x90) = 1.f;  // it was taken away in mid-jump above
    CHECK(!g_hm_act && Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f));
    SetAnim(150); Wait(300); CHECK(g_hm_act);
    CHECK(Near(Speed(&g_me), 1.65f) && Near(F(g_me.anim, 0x324), 1.5f) && Near(F(g_me.anim, 0xDE8), 1.5f) && Speed(&g_foe) == 1.1f);
    Act(&g_me, 1063, 0); CHECK(Near(Speed(&g_me), 1.65f) && Step(&g_me, -5.f, 1.f, 0) == -5.5f);          // an attack; gravity is the game's
    g_me.st[0x188] = 2; Q(g_me.ctrl, 0x1060) = 1ull << 0x2A; CHECK(Near(Speed(&g_me), 1.65f)); g_me.st[0x188] = 0; Q(g_me.ctrl, 0x1060) = 0;  // transformed, a leap
    SetAnim(50); CHECK(Near(Speed(&g_me), 0.55f) && Near(F(g_me.anim, 0x324), 0.5f));                       // live
    SetJump(100, 0); Act(&g_me, 2102, 1); Wait(300); CHECK(Near(Speed(&g_me), 1.1f) && Near(F(g_me.anim, 0x324), 1.f));  // both: 2 x 0.5
    Act(&g_me, 2000, 0); CHECK(Near(Speed(&g_me), 0.55f)); SetJump(0, 0); Wait(30);
    *(int32_t*)(mode + 0x34) = 2; Wait(300); CHECK(Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f)); *(int32_t*)(mode + 0x34) = 0; Wait(300);
    CHECK(Near(Speed(&g_me), 0.55f)); g_flag = 0; CHECK(Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f)); g_flag = 1;
    Speed(&g_me); SetAnim(9999); CHECK(g_hm_anim == HM_ANIM_MAX); SetAnim(-3); CHECK(g_hm_anim == HM_ANIM_MIN);
    g_C = 20.f; players[0xCD * 3] = 0; Wait(30); players[0xCD * 3] = (uint64_t)g_me.chr; Wait(300); CHECK(g_hm_act);  // it needs no gravity value
    g_C = -20.f; SetAnim(100); Wait(30); CHECK(!g_hm_act && Speed(&g_me) == 1.1f && Near(F(g_me.anim, 0x324), 1.f));
    {   // a companion of his: the game asks with the player's controller for it, and it stays as it is; nothing happens to the player either
        SetAnim(150); Wait(30); const uint64_t me = (uint64_t)g_me.ctrl, pet = (uint64_t)g_foe.ctrl; static uint64_t junk[0x40];
        CHECK(Near(SpeedFor(me, me), 1.65f) && SpeedFor(pet, me) == 1.1f && Near(F(g_me.anim, 0x324), 1.5f) && SpeedFor(pet, pet) == 1.1f);
        CHECK(Near(SpeedFor(me, pet), 1.65f));                                                 // and the other way round: his step, somebody else's controller
        CHECK(Near(SpeedFor(0x12345678, me), 1.65f) && Near(SpeedFor((uint64_t)junk, me), 1.65f) && Near(SpeedFor(0, me), 1.65f));  // rbx is something else: the game's own word
        SetAnim(100); Speed(&g_me); Wait(30);
    }
    {   // a respawn: a new animation or a new character at the addresses the rest keeps gets the whole factor, and only once
        static uint8_t anim2[0x1400], chr2[0xC000]; F(anim2, 0x324) = 1.f; for (int i = 0; i < 5; ++i) F(anim2, 0xDE8 + i * 0x90) = 1.f;
        SetAnim(150); Wait(30); CHECK(Near(Speed(&g_me), 1.65f) && Near(F(g_me.anim, 0x324), 1.5f));
        Q(g_me.chr, 0x40) = 0; Speed(&g_me); Q(g_me.chr, 0x40) = (uint64_t)g_me.anim; Speed(&g_me); CHECK(Near(F(g_me.anim, 0x324), 1.5f));  // away for a moment
        Q(g_me.chr, 0x40) = (uint64_t)anim2; Speed(&g_me); Speed(&g_me); CHECK(Near(F(anim2, 0x324), 1.5f) && Near(F(anim2, 0xDE8 + 4 * 0x90), 1.5f));
        memcpy(chr2, g_me.chr, sizeof chr2); F(anim2, 0x324) = 1.f; for (int i = 0; i < 5; ++i) F(anim2, 0xDE8 + i * 0x90) = 1.f;  // made anew, same address
        Q(g_me.ctrl, 0xE0) = (uint64_t)chr2; players[0xCD * 3] = (uint64_t)chr2; Wait(300); Speed(&g_me); Speed(&g_me); CHECK(Near(F(anim2, 0x324), 1.5f));
        Q(g_me.ctrl, 0xE0) = (uint64_t)g_me.chr; Q(g_me.chr, 0x40) = (uint64_t)g_me.anim; players[0xCD * 3] = (uint64_t)g_me.chr;
        F(g_me.anim, 0x324) = 1.f; for (int i = 0; i < 5; ++i) F(g_me.anim, 0xDE8 + i * 0x90) = 1.f;
        Wait(300); Speed(&g_me); SetAnim(100); Speed(&g_me); Wait(30); CHECK(Near(F(g_me.anim, 0x324), 1.f));
    }
    {   // another mod has the gravity step: only the fall sliders are off, whatever is set with them
        const int h = g_hm_hooked, r = g_hm_rateHooked; uint8_t *const s = g_hm_rateSite, *const gs = g_hm_site; const HmRateFn o = g_hm_rateOrig; const HmGravityFn go = g_hm_orig;
        uint8_t *const page = CodePage(), *const gpage = CodePage(); memcpy(page, head, HM_HEAD); memcpy(gpage, head, HM_HEAD);
        g_hm_rateSite = page; g_hm_site = gpage; g_hm_hooked = g_hm_rateHooked = 0; g_claimOk = 0;
        Set(50, 0); Wait(30); CHECK(!g_hm_hooked && g_hm_refused && !g_hm_act && gpage[0] == head[0]);
        g_claimOk = 1; SetAnim(120); Wait(30); CHECK(g_hm_rateHooked && !g_hm_hooked && g_hm_act);
        Set(0, 0); SetAnim(100); Wait(30); CHECK(!g_hm_act); g_hm_rateHooked = 0; memcpy(page, head, HM_HEAD);
        SetJump(10, 0); Wait(30); CHECK(g_hm_rateHooked && g_hm_act); SetJump(0, 0); Wait(30);  // the jump sliders do not need it either
        g_hm_refused = 0; g_hm_rateSite = s; g_hm_rateOrig = o; g_hm_site = gs; g_hm_orig = go; g_hm_hooked = h; g_hm_rateHooked = r;
    }
    {   // the gravity values are of no use: Animation speed works, the fall stays the game's own
        g_C = 20.f; players[0xCD * 3] = (uint64_t)g_foe.chr; Set(100, 0); SetAnim(120); Wait(30); players[0xCD * 3] = (uint64_t)g_me.chr; Wait(300);
        CHECK(g_hm_act && !g_hm_fallOk && (Step(&g_me, -5.f, 1.f, 0), g_lastStep == 1.f) && Near(Speed(&g_me), 1.32f));
        g_C = -20.f; SetAnim(100); Set(0, 0); Speed(&g_me); Wait(30);
    }
    {   // alone it hooks the play speed and leaves the gravity step
        const int h = g_hm_hooked, r = g_hm_rateHooked; uint8_t* const s = g_hm_rateSite; const HmRateFn o = g_hm_rateOrig;
        uint8_t* const page = CodePage(); memcpy(page, head, HM_HEAD); g_hm_rateSite = page; g_hm_hooked = g_hm_rateHooked = 0;
        const int claims = g_claims; SetAnim(120); Wait(30); CHECK(!g_hm_hooked && g_hm_rateHooked && page[0] == 0xE9 && g_claims == claims + 1 && g_hm_act);
        SetAnim(100); Wait(30); g_hm_rateSite = s; g_hm_rateOrig = o; g_hm_hooked = h; g_hm_rateHooked = r;
    }
    // hit stop: alone, both sides alike, only hits by or on the player
    static Man third; Make(&third);
    static const uint8_t hitHead[HM_HIT_HEAD] = {0x48, 0x89, 0x5C, 0x24, 0x08}; const uint64_t toHit = (uint64_t)(uintptr_t)HitFn;
    g_hitPage = CodePage(); memcpy(g_hitPage, hitHead, HM_HIT_HEAD); g_hitPage[5] = 0xFF; g_hitPage[6] = 0x25; memset(g_hitPage + 7, 0, 4); memcpy(g_hitPage + 11, &toHit, 8);
    Q(&g_hit, 0x190) = (uint64_t)g_hitRow; *(int*)((uint8_t*)&g_hit + 0x2E4) = 9; g_hm_hitCounts = HitCounts; g_hm_hitA = HitA; g_hm_hitB = HitB; g_hm_hitOwn = 0x2E4;
    SetStop(50); Wait(30); CHECK(!g_hm_act && !g_hm_hitHooked);                // the place was not found: off, without a word more
    SetAnim(150); Wait(300); CHECK(g_hm_act && Near(Speed(&g_me), 1.65f)); SetAnim(100); SetStop(100); Wait(30); Speed(&g_me);  // the others still work
    g_hm_hitSite = g_hitPage; Wait(30); CHECK(!memcmp(g_hitPage, hitHead, HM_HIT_HEAD));  // at 100 nothing is hooked
    { const int c = g_claims; SetStop(200); Wait(300); CHECK(g_hm_act && g_hm_hitHooked && g_hitPage[0] == 0xE9 && g_claims == c + 1 && Speed(&g_me) == 1.1f); }
    Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 16.f && g_fb == 16.f && g_hm_hitFull && g_hm_hitSaid.mine && g_hm_hitSaid.a == 8.f); Wait(30); CHECK(!g_hm_hitFull);
    Hit(&g_foe, &g_me, 2, 8); CHECK(g_fa == 16.f && g_fb == 16.f); Hit(&g_me, &g_foe, 0, 6); CHECK(g_fa == 0.f && g_fb == 12.f);
    Hit(&g_me, &g_foe, 1, 6); CHECK(g_fa == 12.f && g_fb == 0.f); Hit(0, &g_me, 2, 8); CHECK(g_fb == 16.f);                      // a trap has no attacker
    Wait(30); Hit(&g_foe, &third, 2, 8); CHECK(g_fa == 8.f && g_fb == 8.f); Hit(&g_me, &g_foe, 2, 0xFFFF); CHECK(g_fa == 0.f && g_fb == 0.f && g_hm_hitNone == 1 && !g_hm_hitFull);  // others; no freeze: counted, not scaled
    Hit(&g_me, &g_foe, 0, 0); CHECK(g_fb == 0.f && g_hm_hitNone == 2); Hit(&g_foe, &third, 2, 0xFFFF); CHECK(g_hm_hitNone == 2); Wait(30);  // length 0; not his
    *(int*)((uint8_t*)&g_hit + 0x2E4) = 2; F(&g_hit, 0x2E8) = 5.f; Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 10.f && g_fb == 10.f); *(int*)((uint8_t*)&g_hit + 0x2E4) = 9;  // the hit's own time
    F(g_foe.ctrl, 0x488) = 0.f; g_counts = 0; Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 0.f && g_fb == 0.f); g_counts = 1;
    SetStop(0); Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 0.f && g_fb == 0.f); Hit(&g_foe, &third, 2, 8); CHECK(g_fa == 8.f && g_fb == 8.f);  // live
    g_flag = 0; Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 8.f && g_fb == 8.f); g_flag = 1;
    *(int32_t*)(mode + 0x34) = 2; Wait(300); Hit(&g_me, &g_foe, 2, 8); CHECK(g_fa == 8.f && g_fb == 8.f); *(int32_t*)(mode + 0x34) = 0; Wait(300);
    Q(&g_hit, 0x190) = 0x10; CHECK(!HmHitOf((uint64_t)&g_hit, &(uint64_t){0}, &(uint64_t){0}, &(HmFreeze){0}, &(int){0})); Q(&g_hit, 0x190) = (uint64_t)g_hitRow;  // unreadable
    SetStop(999); CHECK(g_hm_stop == HM_STOP_MAX); SetStop(-5); CHECK(g_hm_stop == 0); SetStop(100); Wait(30); Hit(&g_me, &g_foe, 2, 8); CHECK(!g_hm_act && g_fa == 8.f && g_fb == 8.f);
    players[0xCD * 3] = (uint64_t)g_foe.chr; Set(100, 0); Wait(300);

    // turn speed: only the player, only in moves steered with the stick, the game's own number is back after each step
    {
        static const uint8_t thead[HM_HEAD] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18};
        const uint64_t MOVE = 1ull << 51, own = (uint64_t)(uintptr_t)Turn;
        players[0xCD * 3] = (uint64_t)g_me.chr; Set(0, 0); Wait(300); CHECK(!g_hm_act);
        g_turnPage = CodePage(); memcpy(g_turnPage, g_page, 13); memcpy(g_turnPage, thead, HM_HEAD);
        g_turnPage[7] = 0xFF; g_turnPage[8] = 0x25; memset(g_turnPage + 9, 0, 4); memcpy(g_turnPage + 13, &own, 8);
        SetTurn(100); Wait(30); CHECK(!g_hm_turnHooked && !g_hm_act);                            // not on this game version: nothing happens
        SetAnim(120); Wait(30); CHECK(g_hm_act); SetAnim(100);                                   // and the others still work
        SetTurn(0); SetAttackTurn(100); g_hm_turnSite = g_turnPage; Wait(30); CHECK(!g_hm_turnHooked && !g_hm_act); SetAttackTurn(0);  // no part for attacks here
        SetTurn(0); g_hm_turnSite = g_turnPage; Wait(30); CHECK(!g_hm_turnHooked && !memcmp(g_turnPage, thead, HM_HEAD));  // at 0 nothing is hooked
        SetTurn(100); Wait(30); CHECK(g_hm_turnHooked && g_turnPage[0] == 0xE9 && g_hm_act);
        F(g_me.body, 0x138) = F(g_foe.body, 0x138) = 0.0872665f; F(g_me.ctrl, 0x40) = F(g_foe.ctrl, 0x40) = 0.5f;
        *(uint16_t*)(g_me.row + 0xC) = 25133; Q(g_me.row, 0) = Q(g_foe.row, 0) = MOVE | 1;
        g_yawAim = 0.f; CHECK(Near(TurnStep(&g_me), 0.174533f) && F(g_me.body, 0x138) == 0.0872665f && TurnStep(&g_foe) == 0.0872665f);
        g_yawAim = 3.f; for (int i = 0; i < 40; ++i) { Sleep(2); TurnStep(&g_me); CHECK(F(g_me.body, 0x138) == 0.0872665f); }
        CHECK(g_hm_tFull && g_hm_tDone.id == 25133 && g_hm_tDone.pct == 100 && Near(g_hm_tDone.turned, 3.f)); Wait(30); CHECK(!g_hm_tFull);  // said
        Q(g_me.row, 0) = MOVE | 0x100; CHECK(TurnStep(&g_me) == 0.0872665f);                     // not steered
        Q(g_me.row, 0) = 0x10000000000ull; CHECK(TurnStep(&g_me) == 0.0872665f);                 // an attack
        Q(g_me.row, 0) = MOVE; g_me.st[0x188] = 2; CHECK(TurnStep(&g_me) == 0.0872665f); g_me.st[0x188] = 0;  // transformed
        F(g_me.body, 0x138) = -1.f; CHECK(TurnStep(&g_me) == -1.f); F(g_me.body, 0x138) = 0.0872665f;
        g_turnSets = 1; TurnStep(&g_me); CHECK(F(g_me.body, 0x138) == 0.2f); g_turnSets = 0; F(g_me.body, 0x138) = 0.0872665f;  // the game's new number stays
        *(int32_t*)(mode + 0x34) = 2; Wait(300); CHECK(TurnStep(&g_me) == 0.0872665f); *(int32_t*)(mode + 0x34) = 0; Wait(300);
        g_flag = 0; CHECK(TurnStep(&g_me) == 0.0872665f); g_flag = 1;
        Q(g_me.ctrl, 0xE8) = 0x10; CHECK(TurnStep(&g_me) == 0.0872665f); Q(g_me.ctrl, 0xE8) = (uint64_t)g_me.act;  // unreadable
        SetTurn(9999); CHECK(g_hm_turn == HM_TURN_MAX && Near(TurnStep(&g_me), 0.2617995f));
        SetTurn(0); Wait(30); CHECK(!g_hm_act && TurnStep(&g_me) == 0.0872665f);

        // in attacks: a slider of its own, by the attack marks; the two do not touch each other
        const uint64_t LIGHT = 1ull << 40, STRONG = 1ull << 41;
        SetAttackTurn(100); Wait(30); Q(g_me.row, 0) = LIGHT; CHECK(!g_hm_act && TurnStep(&g_me) == 0.0872665f);  // the part for attacks was not found
        g_hm_attackOk = 1; Wait(30); CHECK(g_hm_act && Near(TurnStep(&g_me), 0.174533f) && F(g_me.body, 0x138) == 0.0872665f);
        Q(g_me.row, 0) = STRONG; CHECK(Near(TurnStep(&g_me), 0.174533f)); Q(g_foe.row, 0) = LIGHT; CHECK(TurnStep(&g_foe) == 0.0872665f);
        Q(g_me.row, 0) = MOVE; CHECK(TurnStep(&g_me) == 0.0872665f); SetTurn(200); CHECK(Near(TurnStep(&g_me), 0.2617995f));
        Q(g_me.row, 0) = LIGHT; CHECK(Near(TurnStep(&g_me), 0.174533f)); SetAttackTurn(0); CHECK(TurnStep(&g_me) == 0.0872665f); SetAttackTurn(100); SetTurn(0);
        F(g_me.body, 0x138) = 0.f; g_yawAim = 1.f; F(g_me.body, 0xA4) = 0.f; CHECK(TurnStep(&g_me) == 0.f && F(g_me.body, 0xA4) == 0.f);  // the game's 0 stays 0
        F(g_me.body, 0x138) = 0.314159f; Wait(30); g_hm_tFull = 0; *(uint16_t*)(g_me.row + 0xC) = 25160;  // 18 degrees, as in the sword's first light attack
        g_yawAim = 1.5f; TurnStep(&g_me); for (int i = 0; i < 12; ++i) { Sleep(2); TurnStep(&g_me); }
        CHECK(F(g_me.body, 0xA4) == 1.5f && g_hm_tFull && g_hm_tDone.attack && g_hm_tDone.id == 25160 && g_hm_tDone.pct == 100);  // not past the aim, and said
        F(g_me.body, 0x138) = 0.0872665f; g_me.st[0x188] = 2; CHECK(TurnStep(&g_me) == 0.0872665f); g_me.st[0x188] = 0;
        *(int32_t*)(mode + 0x34) = 2; Wait(300); CHECK(TurnStep(&g_me) == 0.0872665f); *(int32_t*)(mode + 0x34) = 0; Wait(300);
        SetAttackTurn(9999); CHECK(g_hm_attack == HM_ATTACK_TURN_MAX && Near(TurnStep(&g_me), 0.2617995f));
        SetAttackTurn(0); Wait(30); CHECK(!g_hm_act && TurnStep(&g_me) == 0.0872665f);
        players[0xCD * 3] = (uint64_t)g_foe.chr; Set(100, 0); Wait(300);
    }

    // the ini is read when it changed, and only then
    Wait(1100); InterlockedExchange(&g_hm_fall, 55); Wait(1100); CHECK(g_hm_fall == 55);
    WritePrivateProfileStringA(HM_MOD, "FallWeight", "40", g_hm_ini); WritePrivateProfileStringA(0, 0, 0, g_hm_ini); Wait(1100); CHECK(g_hm_fall == 40);
    DeleteFileA(g_hm_ini); Wait(1100); CHECK(g_hm_fall == 0);  // gone: the defaults
    Set(100, 0); Wait(30); CHECK(g_hm_act);

    // places not found, another mod's claim, foreign code: nothing is written
    const uint8_t* const hooked = g_page; static uint8_t before[16];
    g_page = CodePage(); g_hm_site = g_page; (void)hooked;
    memset(g_page, 0xCC, 16); memcpy(before, g_page, 16); CHECK(!HmHook() && !memcmp(g_page, before, 16));
    memcpy(g_page, head, HM_HEAD); memcpy(before, g_page, 16); g_claimOk = 0; CHECK(!HmHook() && !memcmp(g_page, before, 16));
    g_hm_places = -1; g_hm_hooked = 0; Wait(30); CHECK(!g_hm_act);
    DeleteFileA(g_hm_ini);
    printf("hm_mod_test: %s\n", bad ? "FAILED" : "PASS");
    return bad != 0;
}
