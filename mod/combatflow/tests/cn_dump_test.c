// cn_dump_test.c - Combat Flow's Cancel, in the whole mod, on the game's own code: a game dump is mapped, the mod starts in it as in the game, and the game's
// key scan runs with a made-up controller and one key. cn_dump_test.py runs it for each dump and way:
//   cn_dump_test DUMP on|first|module|miss|claimed
// on: every switch, player and enemy, off, paused, the other Cancel mod coming later. first / module: that one is there before this mod.
// miss: a game version without the key scan. claimed: another mod owns the table.
// Mist's Ki window runs on the game's own conditions and on its own place that goes on from Mist's action to the move (Early).
// Real: the scan, the time window, the conditions, keeping a key for later. Stand-ins: the button, one condition, state questions, the
// list of keys and three questions about the running game, and the draw between several actions of one key.
#include "../../common/input_link.h"
static unsigned g_press;
static unsigned TestKey(N3Key* k, const char* mod, const char* section, const char* key) { (void)k; (void)mod; (void)section; (void)key; const unsigned n = g_press; g_press = 0; return n; }
#define N3KeyPressed TestKey
#include "../combatflow.c"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t MapDump(uint8_t** out, const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) return 0;
    _fseeki64(f, 0, SEEK_END); const size_t n = (size_t)_ftelli64(f); _fseeki64(f, 0, SEEK_SET);
    uint8_t* d = (uint8_t*)malloc(n); if (!d || fread(d, 1, n, f) != n) { fclose(f); return 0; }
    fclose(f);
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(d + ((const IMAGE_DOS_HEADER*)d)->e_lfanew);
    const uint32_t size = nt->OptionalHeader.SizeOfImage; const uint64_t base = nt->OptionalHeader.ImageBase;
    uint8_t* img = (uint8_t*)VirtualAlloc(0, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!img) return 0;
    memcpy(img, d, nt->OptionalHeader.SizeOfHeaders);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        size_t raw = s[i].SizeOfRawData; const size_t at = s[i].PointerToRawData;
        if (at >= n) continue;
        if (raw > n - at) raw = n - at;
        if (s[i].Misc.VirtualSize && raw > s[i].Misc.VirtualSize) raw = s[i].Misc.VirtualSize;
        memcpy(img + s[i].VirtualAddress, d + at, raw);
        if (s[i].Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) continue;
        for (size_t o = 0; o + 8 <= raw; o += 8) {  // the pointers in the read-only data (function tables) move with the image
            uint64_t* p = (uint64_t*)(img + s[i].VirtualAddress + o);
            if (*p >= base && *p < base + size) *p += (uint64_t)(uintptr_t)img - base;
        }
    }
    free(d); *out = img;
    return size;
}

// ---- stand-ins the game's code calls ----
static uint16_t g_key[0x40]; static uint16_t* g_list[1];
static int g_button, g_ok, g_conds; static uint32_t g_move = 2100;  // the move that plays
static uint8_t No(void) { return 0; }
static void Nothing(void) {}
static void Keys(uint64_t move, uint16_t*** out, uint8_t a, uint8_t slot) { (void)move; (void)a; (void)slot; g_list[0] = g_key; out[0] = g_list; out[1] = out[2] = g_list + 1; }
static uint32_t Target(uint64_t c, const uint16_t* k) { (void)c; return k[0]; }  // the game draws one of up to six; here there is one
static uint8_t State(uint64_t c, uint32_t id) { (void)c; (void)id; return 0; }
static uint8_t Button(uint64_t c, const uint16_t* k) { (void)c; const int mode = ((const uint8_t*)k)[0x16]; CHECK(k[0] == g_key[0]); return g_button == 1 || (g_button == 2 && !mode); }  // 2 = held since before
typedef uint8_t (*RealCondFn)(uint64_t c, uint32_t id, const uint16_t* k, uint8_t n);
static RealCondFn g_real; static int g_realOn, g_ground, g_asked;
static uint8_t Condition(uint64_t c, uint32_t id, const uint16_t* k, uint8_t n) {
    if (g_realOn) { if (id) return g_real(c, id, k, n); ++g_asked; return (uint8_t)g_ground; }  // "on the ground" asks the running game
#ifdef CN_MIST_LOG
    if (!id && k[0x10]) return 1;  // the log lines ask for the ground on their own
#endif
    (void)c; (void)n; CHECK(k[0] == g_key[0] && (uint16_t)id == k[0x10]); ++g_conds; return (uint8_t)g_ok; }
static void Lead(uint8_t* at, void* to) { const uint64_t t = (uint64_t)(uintptr_t)to; memcpy(at, "\xFF\x25\0\0\0\0", 6); memcpy(at + 6, &t, 8); }
static uint8_t* Callee(uint8_t* call) { int32_t d; CHECK(*call == 0xE8); memcpy(&d, call + 1, 4); return call + 5 + d; }

typedef struct { uint8_t raw[0x2000]; } Ctrl;
typedef const uint16_t* (*ScanFn)(Ctrl* c, uint64_t move, float time, uint8_t slot);
static ScanFn g_scan; static uint64_t* g_table; static uint8_t g_me[0xC000], g_foe[0xC000], g_pc[0x3000];
static Ctrl g_after;
typedef struct { int act, kind, button, ok, late, enemy, early; } Try;  // early: the condition is one of "not yet", else one of the game's rules
static uint16_t g_in[2] = {5, 0xFFFF};
static const uint16_t* Run(const Try* t) {  // one step of the game: the key it takes; g_after = the controller afterwards
    static uint8_t move[0x100], row[0x400]; static Ctrl c;
    memset(&c, 0, sizeof c); memset(g_key, 0, sizeof g_key);
    *(uint32_t*)move = g_move; *(uint64_t*)(c.raw + CN_MOVE) = (uint64_t)(uintptr_t)move;
    *(uint64_t*)(move + 0x20) = (uint64_t)(uintptr_t)row;
    *(uint64_t*)c.raw = (uint64_t)(uintptr_t)g_table; *(uint64_t*)(c.raw + CN_CHR) = (uint64_t)(uintptr_t)(t->enemy ? g_foe : g_me);
    *(float*)(c.raw + 0x40) = 1.f; *(float*)(c.raw + 0x44) = 1.f;
    uint8_t* k = (uint8_t*)g_key;
    g_key[0] = (uint16_t)t->act; g_key[6] = 10; g_key[7] = 50; k[0x19] = (uint8_t)t->kind;
    g_key[8] = g_in[0]; g_key[9] = g_in[1]; g_key[10] = 0xFFFF; k[0x16] = t->act != CN_ACT_HOLD; *(uint32_t*)(k + 0x3C) = 0xFFFFFFFF;
    g_key[0x10] = t->early ? 0x47 : 0x123; for (int i = 1; i < 5; ++i) g_key[0x10 + i] = 0xFFFF;
    *(uint16_t*)(k + 0x3A) = 0xFFFF;
    g_button = t->button; g_ok = t->ok; g_conds = 0;
    // a key of kind 1 only counts in the step its time ends
    const uint16_t* r = g_scan(&c, (uint64_t)(uintptr_t)move, t->late ? 90.f : t->kind == 1 ? 49.5f : 20.f, 0);
    g_after = c;
    return r;
}
// dodge, Mist / Ki Pulse, guard, guard held; then what must never get through: quick and strong attack, item, both weapon swaps, jump, style, draw
static const int kActs[] = {CN_ACT_DODGE, 1071, 1698, CN_ACT_HOLD, 0x27C, 0x27F, 0xC39, 0x5CF, 0x6B0, 0x61, 0x636E, 77};
#define ACTS 12
#define CASES (ACTS * 4 * 3 * 16)
static Try At(int n) { Try t = {kActs[n % ACTS]}; n /= ACTS; t.kind = n % 4; n /= 4; t.button = n % 3; n /= 3; t.ok = n & 1; t.late = n >> 1 & 1; t.enemy = n >> 2 & 1; t.early = n >> 3 & 1; return t; }
static int Index(const Try* t) { int a = 0; while (kActs[a] != t->act) ++a; return a + ACTS * (t->kind + 4 * (t->button + 3 * (t->ok + 2 * (t->late + 2 * (t->enemy + 2 * t->early))))); }
static struct { int took; Ctrl after; } g_own[CASES];
static void Learn(void) { int took = 0; for (int n = 0; n < CASES; ++n) { const Try t = At(n); g_own[n].took = Run(&t) != 0; g_own[n].after = g_after; took += g_own[n].took; } printf("  the game alone takes the key in %d of %d cases\n", took, CASES); CHECK(took >= 20); }
// the one switch a case belongs to, written down here on its own: -1 = none
static int Switch(const Try* t, int ninja) { return t->act == CN_ACT_DODGE ? 0 : t->act == 1071 ? (ninja ? 1 : -1) : t->act == 1698 ? 2 : t->act == CN_ACT_HOLD && ninja && t->button == 1 ? 2 : -1; }
// the outcome of every case against the game's own: a cancel is the same as if its time had come, and it starts at once
static int Same(unsigned mask) {
    const int ninja = *(int*)(g_pc + 0x2470) == 1;
    int changed = 0, wrong = 0;
    for (int n = 0; n < CASES; ++n) {
        const Try t = At(n); Try e = t;
        const int sw = Switch(&t, ninja);
        if (!t.enemy && !t.ok && t.early && sw >= 0 && (mask >> sw & 1)) { e.ok = 1; if (t.kind == 2) e.kind = 0; }
        const int want = Index(&e), took = Run(&t) != 0;
        CHECK(Index(&t) == n);
        if (took != g_own[want].took || memcmp(&g_after, &g_own[want].after, sizeof g_after)) { ++wrong; if (wrong < 5) printf("  wrong: switches %u %s action %d kind %d button %d ok %d late %d enemy %d early %d took %d\n", mask, ninja ? "Ninja" : "Samurai", t.act, t.kind, t.button, t.ok, t.late, t.enemy, t.early, took); }
        changed += took != g_own[n].took || memcmp(&g_after, &g_own[n].after, sizeof g_after);
    }
    CHECK(!wrong);
    return changed;
}
// After a Mist or guard that broke off an attack: what its branch goes on to. cancel = this mod let it through, else the game itself did.
static int Goes(int branch, int cancel, int act, int in, int in2) {
    const Try first = {branch, 0, 1, !cancel, 0, 0, 1}, next = {act, 0, 1, 1, 0, 0, 0};
    g_move = 2100; CHECK(Run(&first) != 0);
    g_move = (uint32_t)branch; g_in[0] = (uint16_t)in; g_in[1] = (uint16_t)in2;
    const int took = Run(&next) != 0;
    g_move = 2100; g_in[0] = 5; g_in[1] = 0xFFFF;
    { const Try other = {77, 0, 1, 1, 0, 0, 0}; g_move = 2080; Run(&other); g_move = 2100; }  // the next move plays: it is over
    return took;
}
static void Branch(int branch) {
    static const int other[][2] = {{0x27C, 0}, {0x27F, 1}, {0xC39, 0x18}, {0x5CF, 0xD1}, {0x6B0, 0xD2}, {0x61, 0x3E}, {0x636E, 0xA8}, {1071, 0x17}, {0x41A, 2}};
    for (int i = 0; i < 9; ++i) { CHECK(!Goes(branch, 1, other[i][0], other[i][1], 0xFFFF)); CHECK(Goes(branch, 0, other[i][0], other[i][1], 0xFFFF)); }  // its own guard keeps every way on
    for (int in = 0x1F; in <= 0x23; ++in) CHECK(Goes(branch, 1, 0x63A4, in, 0xFFFF) && !Goes(branch, 1, 0x632F, in, 0xAF));
    CHECK(Goes(branch, 1, 0x63A8, 0xFFFF, 0xFFFF));
}

// ---- Mist before its Ki window ----
typedef struct { int act, back, free43, chosen, rev; float pool, time, after, ki; int ground, enemy; } Att;  // an attack that plays, and the player's Ki
static const Att kPaid = {1071, 65, 0, 0, 0, 78.f, -1.f, -1.f, 900.f, 1, 0};
static Ctrl g_c;
static const uint16_t* Play(const Att* a, uint8_t* row) {  // one step with Mist's own key: 43, 2EF, 7D
    static uint8_t move[0x100];
    memset(&g_c, 0, sizeof g_c); memset(g_key, 0, sizeof g_key); memset(row, 0, 0x400); memset(move, 0, sizeof move);
    *(uint32_t*)move = 2100; *(uint64_t*)(move + CN_ROW) = (uint64_t)(uintptr_t)row; row[CN_ROW_BACK] = (uint8_t)a->back;
    *(uint64_t*)(g_c.raw + CN_MOVE) = (uint64_t)(uintptr_t)move; *(uint64_t*)g_c.raw = (uint64_t)(uintptr_t)g_table;
    *(uint64_t*)(g_c.raw + CN_CHR) = (uint64_t)(uintptr_t)(a->enemy ? g_foe : g_me); *(float*)(g_c.raw + 0x40) = 1.f; *(float*)(g_c.raw + 0x44) = 1.f;
    g_c.raw[0x870] = (uint8_t)a->free43; *(uint64_t*)(g_c.raw + 0x2E8) = a->chosen ? (uint64_t)(uintptr_t)move : 0;
    *(uint64_t*)(g_foe + CN_STATUS) = (uint64_t)(uintptr_t)g_pc;
    float* const k = (float*)(g_pc + 0x98); k[0x5C / 4] = a->pool; k[0x70 / 4] = a->time; k[0x74 / 4] = a->time; k[0x78 / 4] = a->after; k[0x7C / 4] = a->after; k[0x14 / 4] = a->ki; g_pc[0x98 + 0x82] = 0;
    uint8_t* const b = (uint8_t*)g_key;
    g_key[0] = (uint16_t)a->act; g_key[6] = 0x8000; g_key[7] = 0x7FFF; g_key[8] = 0x17; g_key[9] = g_key[10] = 0xFFFF; b[0x16] = 0x0D;
    g_key[0x10] = 0x43; g_key[0x11] = 0x2EF; g_key[0x12] = g_key[0x13] = 0xFFFF; g_key[0x14] = 0x7D; b[0x2A] = (uint8_t)a->rev;
    *(uint32_t*)(b + 0x3C) = 0xFFFFFFFF; g_key[0x1D] = 0xFFFF;
    g_button = 1; g_ground = a->ground; g_asked = 0;
    return g_scan(&g_c, (uint64_t)(uintptr_t)move, 5.f, 0);
}
static uint8_t (*g_next)(Ctrl* c, const uint16_t* key);  // the game's own "button and conditions" of a key Mist's action goes on to
static int Next(int act, int in, int in2, unsigned skill, int cond) {
    static uint16_t k[0x40]; memset(k, 0xFF, sizeof k); k[0] = (uint16_t)act; k[8] = (uint16_t)in; k[9] = (uint16_t)in2; ((uint8_t*)k)[0x19] = 0; ((uint8_t*)k)[0x2A] = 0; ((uint8_t*)k)[0x38] = 0;
    k[0x10] = (uint16_t)cond; *(uint32_t*)((uint8_t*)k + 0x3C) = skill;
    return g_next(&g_c, k) != 0;
}
static uint8_t Skilled(void) { return 1; }
static void Early(int on, int ninja) {  // on: Mist Cancel
    static uint8_t row[0x400];
    *(int*)(g_pc + 0x2470) = ninja; g_realOn = 1;
    const int yes = on && ninja; const LONG had = g_cn_count[CN_MIST];
    Att a = kPaid; CHECK(!Play(&a, row) == !yes && g_cn_count[CN_MIST] == had + yes && (!yes || g_asked));
    a.free43 = 1; CHECK(!Play(&a, row) == !yes); a = kPaid;       // the attack's own point is there, the Ki window not yet
    a.chosen = 1; CHECK(!Play(&a, row) == !yes); a = kPaid;       // the next attack of the chain is chosen already
    a.back = 0; CHECK(!Play(&a, row)); a = kPaid;                 // walking, guarding, a dodge, a Mist: no attack
    a.pool = 0.f; CHECK(!Play(&a, row) == !yes); a = kPaid;       // nothing to win back: seen in the real game, which opens the window all the same
    a.ki = 0.f; CHECK(!Play(&a, row)); a = kPaid;                 // no Ki
    a.ground = 0; CHECK(!Play(&a, row)); a = kPaid;               // in the air
    a.enemy = 1; CHECK(!Play(&a, row)); a = kPaid;
    a.free43 = 1; a.time = 20.f; a.after = 10.f; const LONG n = g_cn_count[CN_MIST]; CHECK(Play(&a, row) != 0 && g_cn_count[CN_MIST] == n);  // the window is open: the game's own yes
    static const int other[] = {0x27C, 0x27F, 0xC39, 0x5CF, 0x6B0, 0x61, 0x636E, 1012, 77}; a = kPaid;
    for (int i = 0; i < 9; ++i) { a.act = other[i]; CHECK(!Play(&a, row)); }
    // from the action to the move: a Mist of this mod goes on to the plain one only, the game's own Mist to all it has
    for (int own = 0; own < 2; ++own) {
        a = kPaid; if (own) { a.free43 = 1; a.time = 20.f; a.after = 10.f; }
        if (!Play(&a, row)) continue;
        *(const uint16_t**)(g_c.raw + 0x260) = *(const uint16_t**)(g_c.raw + CN_STARTED) = g_key;  // as the game starts it
        CHECK(Next(0x6200, 0x1F, 0xFFFF, ~0u, 0xFFFF) && Next(0x6208, 0xFFFF, 0xFFFF, ~0u, 0xFFFF));
        CHECK(Next(0x62FC, 0x1F, 0xFFFF, 0x26B0, 0xFFFF) == own && Next(0x27C, 0, 0xFFFF, ~0u, 0xFFFF) == own && Next(0xC39, 0x18, 0xFFFF, ~0u, 0xFFFF) == own && Next(0x61, 0x3E, 0xFFFF, ~0u, 0xFFFF) == own && Next(0x632F, 0x20, 0xAF, ~0u, 0xFFFF) == own);
        CHECK(Next(0x6209, 0xFFFF, 0xFFFF, ~0u, 0x2F0) == 0);  // the perfect one still needs the window's last moment
        *(const uint16_t**)(g_c.raw + CN_STARTED) = g_key + 1; CHECK(Next(0x62FC, 0x1F, 0xFFFF, 0x26B0, 0xFFFF));  // another key is started
    }
    g_realOn = 0;
    { const Try t = {77, 0, 1, 1, 0, 0, 0}; g_move = 2080; Run(&t); g_move = 2100; }
}
// the game's code from its button question on to right behind the conditions, called like a function
static void MakeNext(uint8_t* at) {
    uint8_t* const p = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    static const uint8_t in[] = {0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF, 0x49, 0x89, 0xD6}, out[] = {0x48, 0x83, 0xC4, 0x28, 0x41, 0x5E, 0x5F, 0xC3};
    memcpy(p, in, sizeof in); Lead(p + sizeof in, at + 0x22); memcpy(p + 40, out, sizeof out);
    Lead(at + CN_NEXT_RET + 2, p + 40);
    g_next = (uint8_t (*)(Ctrl*, const uint16_t*))(void*)p;
}

// ---- Core ----
static volatile long g_flag = 1; static int g_claims, g_wdClaims, g_claimOk = 1; static void (*g_tick)(void*); static void* g_tickCtx; static const N3PageProvider* g_pub; static char g_toast[64];
static volatile long* Flag(const char* n) { static volatile long on = 1; return strcmp(n, "CombatFlow") ? &on : &g_flag; }  // the start line asks by the name of the file
static int Claim(uintptr_t a, uint32_t n, const char* who) { if (g_wd_table && a >= (uintptr_t)g_wd_table && a < (uintptr_t)(g_wd_table + 0x150 / 8)) ++g_wdClaims; else ++g_claims; CHECK(n == 8 && !strcmp(who, "CombatFlow")); return g_claimOk; }
static int TickAdd(int o, void (*fn)(void*), void* c, volatile long* gate, const char* who) { (void)o; (void)who; CHECK(!gate); g_tick = fn; g_tickCtx = c; return 1; }
static int Publish(const char* n, uint32_t v, const void* t, uint32_t size, const char* who) { if (strncmp(n, "page.", 5)) return 1; CHECK(v == N3PAGES_VERSION && !strcmp(n, "page.CombatFlow") && size == sizeof *g_pub && !strcmp(who, "CombatFlow")); g_pub = (const N3PageProvider*)t; return 1; }
static int Toast(const char* t, uint32_t c, int ms) { (void)c; (void)ms; snprintf(g_toast, sizeof g_toast, "%s", t); return 1; }
static N3OverlayApi g_ov = {.hdr = N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION), .toast = Toast};
static const void* Service(const char* n, uint32_t v, uint32_t* size) { (void)v; if (strcmp(n, N3_OVERLAY_SVC)) return 0; *size = sizeof g_ov; return &g_ov; }
// However late the PC gives this thread its turn: at least 4 ticks, and one after the time is over.
static void Wait(DWORD ms) { const DWORD t = GetTickCount(); for (int n = 0; n < 4 || GetTickCount() - t < ms; ++n) { g_tick(g_tickCtx); Sleep(5); } g_tick(g_tickCtx); }
static void Set(unsigned mask) {
    static const char* const k[] = {"Dodge", "Mist", "Block"};
    for (int i = 0; i < 3; ++i) { Sleep(20); WritePrivateProfileStringA("Cancel", k[i], mask >> i & 1 ? "1" : "0", g_cf_ini); }  // each write with a file time of its own
    WritePrivateProfileStringA(0, 0, 0, g_cf_ini);
    // the mod's log thread reads the file, on a busy PC later than its 250 ms
    LONG want = (LONG)CnMask(mask & 1, mask >> 1 & 1, mask >> 2 & 1);
    for (const DWORD t = GetTickCount(); g_cn_mask != want && GetTickCount() - t < 100000;) Wait(20);
    CHECK(g_cn_mask == want);
    Wait(600);
}
static int Is(int state) { return g_cn_state == state && g_pub != 0; }

static LONG WINAPI Crash(EXCEPTION_POINTERS* e) {  // where in the game's code, or in the test
    const uint64_t a = (uint64_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) printf("crash at %llX (game +%llX)\n", (unsigned long long)a, (unsigned long long)(a - B));
    fflush(stdout);
    return EXCEPTION_CONTINUE_SEARCH;
}
int main(int argc, char** argv) {
    if (argc != 3) { puts("cn_dump_test DUMP WAY"); return 2; }
    const char* way = argv[2]; const int first = !strcmp(way, "first"), module = !strcmp(way, "module"), miss = !strcmp(way, "miss"), claimed = !strcmp(way, "claimed");
    uint8_t* img = 0; if (!MapDump(&img, argv[1])) { puts("FAIL: the dump cannot be mapped"); return 1; }
    InitializeCriticalSection(&g_logcs); SetUnhandledExceptionFilter(Crash);
    GetTempPathA(sizeof g_dir, g_dir); { char* s = strrchr(g_dir, '\\'); if (s && !s[1]) *s = 0; }
    B = (uintptr_t)img; GrInit(B, Log); g_gr_mod = CF_MOD;
    { wchar_t w[MAX_PATH]; GetTempPathW(MAX_PATH, w); wcscat(w, L"cn_dump_test.skipped.txt"); PSkip_SetPathForTest(w); }

    // the test's own way to the scan, then the stand-ins
    const char* why = ""; CHECK(CnFind(&why)); if (bad) { printf("FAIL: %s\n", why); return 1; }
    uint8_t* const one = (uint8_t*)g_cn_scan; uint8_t* head = one; g_table = g_cn_table;
    while (memcmp(head, "\x48\x8B\xC4\x48\x89\x58\x08\x48\x89\x68\x18\x48\x89\x70\x20", 15)) --head;
    CHECK(one - head < 0x420); g_scan = (ScanFn)(void*)head;
    uint8_t* end = one; while (end[0] != 0xE8 || memcmp(end + 5, "\x48\x8B\xC7\x0F\x28\x74", 6)) ++end;
    uint8_t* const f[] = {Callee(head + 0x48), Callee(head + 0x9D), Callee(head + 0x17A), Callee(head + 0x18D), Callee(end), Callee(one + 0x2D)};
    Lead(f[0], (void*)No); Lead(f[1], (void*)No); Lead(f[2], (void*)No); Lead(f[3], (void*)Keys); Lead(f[4], (void*)Nothing); Lead(f[5], (void*)Target);
    g_table[0xC0 / 8] = (uint64_t)(uintptr_t)State; g_table[0x120 / 8] = (uint64_t)(uintptr_t)Button; g_real = (RealCondFn)(uintptr_t)g_table[0x138 / 8]; g_table[0x138 / 8] = (uint64_t)(uintptr_t)Condition; g_table[0xD0 / 8] = (uint64_t)(uintptr_t)Skilled;
    *(uint64_t*)(g_me + 0x3A0) = (uint64_t)(uintptr_t)g_pc;
    const uint64_t cond = g_table[CN_SLOT_COND / 8], keep = g_table[CN_SLOT_KEEP / 8];
    g_cn_scan = 0; g_cn_table = 0;

    static uint8_t force[16] = {0xB0, 0x01, 0xC3}; uint8_t stock[CN_GATES]; memcpy(stock, one, sizeof stock);
    uint8_t* cave = img + 0x400; memcpy(cave, force, 3);  // stands for another Cancel mod: a call to "yes" in the first place, nothing kept for later in the second
    uint8_t other[6] = {0xE8, 0, 0, 0, 0, 0x90}; { const int32_t d = (int32_t)(cave - (one + 5)); memcpy(other + 1, &d, 4); }
    char asi[MAX_PATH] = "";
    if (first) { memcpy(one, other, 6); memcpy(one + CN_GATE2, "\xEB\x1A", 2); }
    Learn();
    if (miss) one[CN_SCAN_AT + 3] ^= 1;
    if (module) {  // any DLL under that name
        char sys[MAX_PATH]; GetSystemDirectoryA(sys, sizeof sys); strcat(sys, "\\version.dll");
        snprintf(asi, sizeof asi, "%s\\cn_dump_test_%lu", g_dir, GetCurrentProcessId()); CreateDirectoryA(asi, 0); strcat(asi, "\\cancel.asi");
        CHECK(CopyFileA(sys, asi, FALSE) && LoadLibraryA(asi));
    }
    g_claimOk = !claimed;

    static Nioh3CoreApi core; core.version = 4; core.size = sizeof core; core.hook_claim = Claim; core.mod_flag = Flag; core.tick_add = TickAdd; core.svc_publish = Publish; core.svc_get = Service;
    CHECK(Nioh3Mod_Init(&core) == 7 && g_tick && g_pub);
    snprintf(g_cf_ini, sizeof g_cf_ini, "%s\\cn_dump_test_%lu.ini", g_dir, GetCurrentProcessId());
    DeleteFileA(g_cf_ini);  // left by a run that was stopped, under the same process number: its switches would be on before the first Set
    IniWatchFile(&g_cf_w, g_cf_ini); IniWatchAgain(&g_cf_w);
    for (int i = 0; i < 3000 && !g_cn_places; ++i) Sleep(10);
    CHECK(g_cn_places == (miss ? -1 : 1));
    for (int i = 0; i < 3000 && !g_wd_places; ++i) Sleep(10);
    CHECK(g_wd_places == 1 && g_wd_add && g_wd_playEnd);  // the game's weapon display (wd_game.h): found, and hooked or refused at once
    for (int i = 0; i < 12000 && GrAheadBusy(); ++i) Sleep(10);
    CHECK(!GrAheadBusy());  // until the mod has looked up its addresses it has no tick (GrTickAdd): a Set before that waits for nothing
    // the player, where the game keeps him
    static uint64_t players[0x400]; const uint32_t tab = Grva(0x4745348); CHECK(tab);
    *(uint64_t*)(img + tab) = (uint64_t)(uintptr_t)players;
    if (miss || claimed || first || module) {
        players[(TrIsDlc2() ? 0x1360 : 0xCD * 0x18) / 8] = (uint64_t)(uintptr_t)g_me;
        Set(7);
        CHECK(Is(miss ? CNS_NOPLACE : claimed ? CNS_REFUSED : CNS_OTHER) && g_table[CN_SLOT_COND / 8] == cond && g_table[CN_SLOT_KEEP / 8] == keep && !g_cn_act);
        CHECK(claimed ? g_claims == 1 : !g_claims);
        g_press = 1; Wait(20); CHECK(!g_cn_paused);
        if (miss) one[CN_SCAN_AT + 3] ^= 1;
        CHECK(Same(0) == 0);
        if (first) { memcpy(one, stock, sizeof stock); Wait(700); CHECK(Is(CNS_ON) && g_claims == 2); }  // it has taken its change back
    } else {
        CHECK(g_cn_mist == 1); MakeNext((uint8_t*)g_cn_next);
        Set(0); printf("  nothing on: state %ld, %d claims, table %s\n", g_cn_state, g_claims, g_table[CN_SLOT_COND / 8] == cond ? "the game's" : "changed");
        CHECK(Is(CNS_NONE)); CHECK(!g_claims && g_table[CN_SLOT_COND / 8] == cond); CHECK(Same(0) == 0);  // nothing on: nothing changed
        Set(3); CHECK(Is(CNS_NOPLAYER) && g_claims == 2 && g_table[CN_SLOT_COND / 8] != cond && Same(0) == 0);  // no player yet
        players[(TrIsDlc2() ? 0x1360 : 0xCD * 0x18) / 8] = (uint64_t)(uintptr_t)g_me; Wait(20); CHECK(Is(CNS_ON));
        for (unsigned m = 0; m < 8; ++m) {
            Set(m); CHECK(Is(m ? CNS_ON : CNS_NONE));
            for (int ninja = 0; ninja < 2; ++ninja) {
                *(int*)(g_pc + 0x2470) = ninja;
                const int n = Same(m); printf("  switches %u, %s: %d cases differ from the game alone\n", m, ninja ? "Ninja" : "Samurai", n);
                CHECK(!(ninja ? m : m & 5) == !n);  // Mist is a Ninja move: in Samurai its switch does nothing
                if (m & 4) Branch(1698);
                if (ninja && m & 4) Branch(CN_ACT_HOLD);
                if (ninja && m & 2) Branch(1071);
                Early(m >> 1 & 1, ninja);
            }
            *(int*)(g_pc + 0x2470) = 0;
        }
        Set(3); CHECK(Same(3) > 0);
        g_press = 1; Wait(20); CHECK(Is(CNS_PAUSED) && !strcmp(g_toast, "Cancel: paused") && Same(0) == 0);
        g_press = 1; Wait(20); CHECK(Is(CNS_ON) && !strcmp(g_toast, "Cancel: on") && Same(3) > 0);
        g_flag = 0; CHECK(Same(0) == 0); g_press = 1; Wait(20); CHECK(Same(0) == 0);  // off on the Mods page, at once, and the key does nothing
        g_flag = 1; Wait(600); CHECK(Is(CNS_ON) && Same(3) > 0);
        CHECK(((CnCondFn)(uintptr_t)g_table[CN_SLOT_COND / 8])((uint64_t)(uintptr_t)&g_after, g_key) == (uint8_t)g_ok);  // another caller gets the game's answer
        memcpy(one, other, 6); memcpy(one + CN_GATE2, "\xEB\x1A", 2); Learn(); CHECK(Same(0) == 0);  // the other Cancel mod comes later: right away only its rules count
        Wait(700); CHECK(Is(CNS_OTHER) && !g_cn_act && Same(0) == 0);
        memcpy(one, stock, sizeof stock); Wait(700); CHECK(Is(CNS_ON));
        g_flag = 0; Learn(); g_flag = 1; CHECK(Same(3) > 0);
        players[(TrIsDlc2() ? 0x1360 : 0xCD * 0x18) / 8] = 0; Wait(20); CHECK(Is(CNS_NOPLAYER) && Same(0) == 0);
        CHECK(g_claims == 2);
    }
    // the weapon display's table: both functions changed, or with another owner none
    CHECK(g_wd_hook == (claimed ? -1 : 1) && g_wdClaims == (claimed ? 1 : 2) && (g_wd_table[1] == (uint64_t)(uintptr_t)WdSetupHook) == !claimed && (g_wd_table[WD_SLOT_LAYER / 8] == (uint64_t)(uintptr_t)WdLayerHook) == !claimed);
    DeleteFileA(g_cf_ini);
    if (asi[0]) { FreeLibrary(GetModuleHandleA("cancel.asi")); DeleteFileA(asi); *strrchr(asi, '\\') = 0; RemoveDirectoryA(asi); }
    printf("cn_dump_test %s: %s\n", way, bad ? "FAILED" : "PASS");
    fflush(stdout);
    return bad != 0;
}
