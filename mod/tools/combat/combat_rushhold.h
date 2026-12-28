// combat_rushhold.h - Boss Rush: the rhythm's two hands in the game (included once by combat_rush.h; the rhythm itself: rush_bar.h).
// "Not now": his next action is chosen by 35EF04(state, record), called twice inside TransitionByRecord 35CF28 (his AI and the follow-ups of his own moves
// both come through it). Its answer goes straight into SetAction; FFFF, the game's own "nothing", is refused there before anything is written, so the running
// move plays on into its own recovery. Both calls are found by their bytes, the same on 2.02, 3.00.01 and 3.00.02. Steps, turns, hit reactions and
// whatever was not seen as an attack of his pass.
// "Now this one": the same call answers with the bar's attack instead of his own choice, so the game changes over where and how it always does. Only when he
// stands and says nothing it is begun with 66C4A8(state, id, 0, 0), the game's own forced start: out of a running move that shows as a jump.
static volatile LONG64 g_rush_holdState;  // the action state of the boss the beat follows, 0 = nobody
static volatile LONG g_rush_holdOn, g_rush_holdN, g_rush_hold_state, g_rush_holdAsked;  // he begins no attack of his own now; refused so often; 0 not tried, 1 on, 2 not found; the action asked for
static volatile LONG g_rush_noneN;  // asked while the bar's attack waits, and he had no answer
static volatile LONG g_rush_swapN;  // his choice answered with the bar's attack so often
static uint32_t g_rush_holdChr;
typedef uint32_t (*RushPickFn)(uint64_t, uint64_t);
static volatile RushPickFn o_rush_pick[2];
static void RushPickPublish(void* c, uintptr_t prev) { o_rush_pick[(intptr_t)c] = (RushPickFn)prev; }
static uint32_t RushMoveId(uint32_t chr, int id) { return chr * 2654435761u ^ (uint32_t)id; }
static unsigned RushRowId(uint64_t row) { uint16_t v = 0; return N3DlRd(&v, row + 0x0C, 2) ? v : 0xFFFF; }
// Which record a choice of his comes from, each kind once: his links are records of the running move, a new choice comes from his mind. For telling them apart by the record.
static void RushPickSeen(int k, uint64_t state, uint64_t record, int raw) {
    static uint32_t s_seen[600]; static int s_n; uint64_t act = 0, row = 0; Rd64(state + EA_OFF_ACT_MAIN, &act); if (act) Rd64(act + 0x20, &row);
    const uint32_t key = (uint32_t)(record >> 3) * 31u + (uint32_t)raw + (uint32_t)(row >> 4) * 17u; for (int i = 0; i < s_n; ++i) if (s_seen[i] == key) return;
    if (s_n >= 600) return;
    s_seen[s_n++] = key; Log("BOSS RUSH pick: %X out of %X at frame %.0f (last blow %d), call %d, record %+lld from the move's", raw, row ? RushRowId(row) : 0, g_rush_bt.frames, g_rush_bt.end, k + 1, (long long)(record - row));
}
// Does his running attack still have a blow to come, and is this a new choice instead of the string it belongs to? A move's list holds both: the links of its own string, and
// the records of his mind, one for every attack, the same ones in the lists of nearly all his moves. So a record met in the lists of three different moves is a new choice.
// 24 December, 23:20: 21 of 165 attacks were dropped half way by such a record (4E4E left at 15 of 59, 4E6C at 116 of 158); in the untouched fight one after the other played out.
// Refused, the move plays on and he is asked again: nothing is started or cut here. What the move names as its next part passes always.
static volatile LONG g_rush_dropN, g_rush_feint;  // refused so often; this attack may be a feint
static volatile LONG64 g_rush_freeNow;  // the row he runs, as the last pick read it
static volatile LONG64 g_rush_freeRow;  // the attack the cancel lock lets go early; any other one plays its recovery out as well
static volatile LONG g_rush_openAt, g_rush_cutHold, g_rush_cutAt, g_rush_cutTo;  // the free row: a new attack from this frame on (0 = right after its last blow); or after one of its blows: his string is held from .. on, he may leave from .. to
#define RUSH_EMPTY_N 0x800
static uint8_t g_rush_empty[RUSH_EMPTY_N];   // his actions that ran without any blow, as seen since the start
static volatile LONG g_rush_tail, g_rush_wantBlow;   // an opening comes in this attack's recovery: his string waits for it; a move without a blow does not fit now (N3EvWantsBlow)
static volatile LONG g_rush_linkId = -1, g_rush_ban = -1;  // the string's part that was let through last; the attack he did twice in a row: not a third time
static volatile LONG g_rush_wish[64], g_rush_wishW, g_rush_noStep;   // what he wanted to begin, by his own choice, let through or not (rush_press.h); the player is in reach: no steps
static const int g_rush_whole = 0;  // 1 = the song: strings only go on with their own parts. 0 = every string of his is free
static volatile LONG g_rush_song, g_rush_linkOk = 1;  // the song leads (rush_song.h): 1 = only what it asks for and his own strings, 2 = no step either; his string may go on
static volatile LONG g_rush_free;       // a big reaction runs: nothing is refused
static volatile double g_rush_topRate = 0.096;   // his highest speed in this difficulty, frames in a ms
static volatile double g_rush_floor;    // his next blow lands no earlier than this (RushMs), 0 = any time
static volatile LONG g_rush_lockOn;     // the rhythm runs: 0 = the plain boss, nothing is refused here
#define RUSH_REC_N 4096
static int RushStruck(uint64_t state, uint64_t record, int raw, int* clock, int* last, int* link) {
    static uint64_t s_rec[RUSH_REC_N], s_rows[160], s_state; static uint8_t s_in[RUSH_REC_N]; static int s_n, s_rn, s_ok; int mine = 0, next = 0xFFFF, id = 0; *clock = *last = *link = 0;
    __try {
        const uint64_t act = *(volatile uint64_t*)(state + EA_OFF_ACT_MAIN); if (!act) return 0;
        const uint64_t row = *(volatile uint64_t*)(act + 0x20); if (!row) return 0;
        if (s_state != state || s_n > RUSH_REC_N * 3 / 4 || s_rn >= 160) { s_state = state; s_n = s_rn = 0; memset(s_rec, 0, sizeof s_rec); memset(s_in, 0, sizeof s_in); }
        const uint64_t arr = *(volatile uint64_t*)(act + 0x50); const int first = *(volatile uint16_t*)(act + 0x58), n = *(volatile uint16_t*)(act + 0x5A); int seen = 0;
        for (int i = 0; i < s_rn && !seen; ++i) seen = s_rows[i] == row;
        if (!seen) s_rows[s_rn++] = row;
        if (arr && n <= 512) for (int i = 0; i < n; ++i) {
            const uint64_t r = *(volatile uint64_t*)(arr + (uint64_t)(first + i) * 8); if (!r) continue;
            mine |= r == record; if (seen) { if (mine) break; continue; }
            unsigned h = (unsigned)((r >> 3) * 2654435761u >> 7) % RUSH_REC_N; while (s_rec[h] && s_rec[h] != r) h = (h + 1) % RUSH_REC_N;
            if (!s_rec[h]) { if (s_n > RUSH_REC_N * 7 / 8) continue; s_rec[h] = r; ++s_n; }
            if (s_in[h] < 255) ++s_in[h];
        }
        *clock = (int)*(volatile float*)(state + 0x78); const int ea = *(volatile int16_t*)(row + EA_OFF_FRAME); next = *(volatile uint16_t*)(row + 0xE0); id = *(volatile uint16_t*)(row + 0x0C); g_rush_freeNow = (LONG64)row;
        *last = EaHitEndSafe(state, row); if (*last > 0 && (LONG64)row == g_rush_freeRow && g_rush_openAt > *last) *last = (int)g_rush_openAt;
        if (EaNative(*(volatile uint32_t*)(row + 0x18), ea) && ea > 0 && (ea < *last || (*last > 0 && (LONG64)row != g_rush_freeRow))) *last = ea;   // from his own decide frame on the game itself lets him choose anew
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (mine && !s_ok) { s_ok = 1; Log("BOSS RUSH pick: his own links are known by the running move's list"); }
    unsigned h = (unsigned)((record >> 3) * 2654435761u >> 7) % RUSH_REC_N; while (s_rec[h] && s_rec[h] != record) h = (h + 1) % RUSH_REC_N;
    *link = raw == next ? 2 : mine && s_in[h] < 3 && id >= 0x4E20;          // his string goes on: by itself, or by a record only this move has
    if (raw != next && !*link && g_rush_cutAt > 0 && g_rush_freeNow == g_rush_freeRow && *clock >= g_rush_cutAt && *clock <= g_rush_cutTo) return 0;   // the cancel after a blow
    if (*last <= 0 || *clock < 0 || *clock >= *last || raw == next) return 0;
    if (!mine) return s_ok;
    if (s_in[h] < 3) return 0;
    if (raw >= 0x4E20 && *clock * 10 >= *last * 6 && InterlockedCompareExchange(&g_rush_feint, 0, 1) == 1) { Log("BOSS RUSH pick: a feint, %X at frame %d of %d", raw, *clock, *last); return 0; }
    return 1;
}
// The motion number of his action `raw`, from his own action file (the running action +0x30 = the file, +0x90 its rows, +0x98 how many; as Training's auto_moves_game.h reads it). -1 = not known.
static __attribute__((noinline)) int RushMotion(uint64_t state, int raw) {
    static uint16_t s_mo[0x10000]; static uint64_t s_state, s_x[8]; static int s_n;
    __try {
        const uint64_t act = *(volatile uint64_t*)(state + EA_OFF_ACT_MAIN), row = act ? *(volatile uint64_t*)(act + 0x20) : 0, x = row ? *(volatile uint64_t*)(act + 0x30) : 0; int known = !x;
        if (s_state != state) { s_state = state; s_n = 0; memset(s_mo, 0, sizeof s_mo); }
        for (int i = 0; i < s_n && !known; ++i) known = s_x[i] == x;
        if (!known) {
            if (s_n < 8) s_x[s_n++] = x;
            const uint64_t rp = *(volatile uint64_t*)(x + 0x90); const int n = *(volatile uint16_t*)(x + 0x98); int mine = 0, react = 0, rows = 0;
            if (rp && n && n <= 4096) for (int i = 0; i < n && !mine; ++i) mine = *(volatile uint64_t*)(rp + (uint64_t)i * 8) == row;
            if (mine) for (int i = 0; i < n; ++i) { const uint64_t r = *(volatile uint64_t*)(rp + (uint64_t)i * 8); if (!r) continue;
                const int m = *(volatile uint16_t*)(r + 0x20); if (m < 0xFFFF) { s_mo[*(volatile uint16_t*)(r + 0x0C)] = (uint16_t)(m + 1); ++rows; react += N3MotionKind(m) >= N3MO_OTHER; } }
            Log("BOSS RUSH pick: his actions are read: %d, %d of them reactions or getting up; those are never refused%s", rows, react, mine ? "" : " (the file does not look as expected: nothing of it is refused)");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return raw >= 0 && raw < 0xFFFF && s_mo[raw] ? s_mo[raw] - 1 : -1;
}
// May this answer be refused at all? Only an attack or a plain move of his own, and never in a big reaction.
static int RushMayRefuse(uint64_t state, int raw, int* motion) {
    static int s_raw, s_n, s_said; static double s_at, s_saidAt; const double now = RushMs(); s_n = raw == s_raw && now - s_at < 100 ? s_n + 1 : 1; s_raw = raw; s_at = now;
    *motion = raw >= 0x4E20 ? RushMotion(state, raw) : raw >= 0x3FB && raw <= 0x3FD ? 0 : raw >= 0x3FE ? 0xFFFE : 0;
    const int may = !g_rush_free && N3MotionMayRefuse(*motion, s_n); static volatile LONG k;
    if (raw >= 0x4E20 && (*motion < 0 || N3MotionKind(*motion) >= N3MO_OTHER || (!may && !g_rush_free)) && (raw != s_said || now - s_saidAt > 5000) && InterlockedIncrement(&k) <= 400) { s_said = raw; s_saidAt = now;
        Log("BOSS RUSH pick: %X goes through: %s (motion %d, asked %d times)", raw, *motion < 0 ? "not known what it is" : N3MotionKind(*motion) == N3MO_MOVE ? "the game insists" : "a reaction, not a choice of his", *motion, s_n); }
    return may;
}
static uint32_t RushPick(int k, uint64_t state, uint64_t record) {
    const uint32_t id = o_rush_pick[k](state, record);
    const LONG want = g_rush_holdAsked; const int raw = (int)(id & 0xFFFF);
    if (raw == 0xFFFF && want >= 0 && state && (LONG64)state == g_rush_holdState) InterlockedIncrement(&g_rush_noneN);
    if (state && (LONG64)state == g_rush_holdState && raw != 0xFFFF) RushPickSeen(k, state, record, raw);
    if (raw != 0xFFFF && g_rush_live && state && (LONG64)state == g_rush_holdState) {
        int motion; if (!RushMayRefuse(state, raw, &motion)) return id;     // his reactions first, whatever is held
        if (g_rush_lockOn && N3MotionKind(motion) == N3MO_ATTACK) {         // the pause is over but his blow would land too soon after it began: a moment later, or another attack
            const N3BeatMove* const m = N3BarMove(&g_rush_moves, RushMoveId(g_rush_holdChr, raw)); int hit = m ? m->hit : 0; if (m && m->cross > 0 && (!hit || m->cross < hit)) hit = m->cross;
            const double f = g_rush_floor, left = f > 0 ? f - RushMs() : 0; if (N3EvTooSoon(left, hit, g_rush_topRate)) { InterlockedIncrement(&g_rush_holdN); return 0xFFFF; }   // counted at his highest speed
        }
    }
    if (g_rush_lockOn && state && (LONG64)state == g_rush_holdState && g_rush_live && GetTickCount() - g_rush_holdT <= 300u && (raw >= 0x4E20 || (raw >= 0x3FB && raw <= 0x3FD)) && raw != 0xFFFF) {
        int clock, last, link; const int struck = RushStruck(state, record, raw, &clock, &last, &link);
        if (!link && raw >= 0x4E20 && N3MotionKind(RushMotion(state, raw)) == N3MO_ATTACK) g_rush_wish[(InterlockedIncrement(&g_rush_wishW) - 1) & 63] = raw;
        if (!link && g_rush_noStep && raw < 0x4E20) {                       // likewise for half a second at the most
            static double s_from, s_last; const double t = RushMs(); if (t - s_last > 400) s_from = t; if (t - s_from < 500) { s_last = t; InterlockedIncrement(&g_rush_holdN); return 0xFFFF; } }
        if (link == 1 && g_rush_tail && g_rush_freeNow == g_rush_freeRow) return 0xFFFF;
        if (!link && g_rush_wantBlow && raw >= 0x4E20 && raw < 0x4E20 + RUSH_EMPTY_N && g_rush_empty[raw - 0x4E20]) {   // for half a second at the most, then he may
            static double s_from, s_last; const double t = RushMs(); if (t - s_last > 400) s_from = t; if (t - s_from < 500) { s_last = t; InterlockedIncrement(&g_rush_holdN); return 0xFFFF; } }
        if (raw == g_rush_ban && !link) return 0xFFFF;                      // his own string may
        // in the song a string only goes on with its own parts: an attack he also begins by himself (4E4E > 4E64, 4E68, 4E53) is another place of the phrase
        const N3BeatMove* const to = link == 1 && g_rush_song ? N3BarMove(&g_rush_moves, RushMoveId(g_rush_holdChr, raw)) : 0; const int whole = g_rush_whole && to && to->own == 1 && to->chose >= 3 && !(to->part && to->chose < 6);
        if (link == 1 && g_rush_cutAt > 0 && g_rush_freeNow == g_rush_freeRow && clock >= g_rush_cutHold && clock <= g_rush_cutTo) return 0xFFFF;   // his string waits for a few frames: he may leave it here
        if (link && !(raw == g_rush_ban && link != 2) && (link == 2 || (g_rush_linkOk && !whole))) { InterlockedExchange(&g_rush_linkId, raw); return id; }
        if (struck || link) {
            const LONG n = InterlockedIncrement(&g_rush_dropN); if (n <= 60 || n % 50 == 0) Log("BOSS RUSH pick: %X at frame %d before the last blow at %d is a new choice: not yet (%ld)", raw, clock, last, (long)n);
            return 0xFFFF; }
    }
    if (g_rush_song && g_rush_live && state && (LONG64)state == g_rush_holdState && raw != 0xFFFF && GetTickCount() - g_rush_holdT <= 300u && !(raw >= 0x3FE && raw < 0x4E20)) {
        if (raw == want) return id;
        if (want >= 0) { InterlockedIncrement(&g_rush_swapN); return (id & 0xFFFF0000u) | (uint32_t)want; }
        const int step = raw >= 0x3FB && raw <= 0x3FD; if ((step && g_rush_song == 2) || (!step && raw >= 0x4E20 && N3BarRefuse(&g_rush_moves, RushMoveId(g_rush_holdChr, raw), 1))) { InterlockedIncrement(&g_rush_holdN); return 0xFFFF; }
        return id;
    }
    if ((!g_rush_holdOn && want < 0) || (LONG64)state != g_rush_holdState || !state || raw == 0xFFFF || raw == want) return id;
    if (!g_rush_live || GetTickCount() - g_rush_holdT > 300u) return id;      // the rhythm does not run now (paused, over)
    if (raw >= 0x3FE && raw < 0x4E20) return id;                              // the moves all bosses share: a change of form, getting up, a stagger
    const uint32_t me = RushMoveId(g_rush_holdChr, raw), bar = want >= 0 ? RushMoveId(g_rush_holdChr, (int)want) : 0, out = N3BarAnswer(&g_rush_moves, me, raw == 2 || (raw >= 0x3FB && raw <= 0x3FD), bar, g_rush_holdOn == 3 ? 2 : g_rush_holdOn != 0);
    if (out == me && (g_rush_holdOn != 2 || raw < 0x3FB || raw > 0x3FD)) return id;
    if (out == bar && bar) { InterlockedIncrement(&g_rush_swapN); return (id & 0xFFFF0000u) | (uint32_t)want; }   // he goes on now, by his own transition: with the attack of the bar
    InterlockedIncrement(&g_rush_holdN); return 0xFFFF;
}
static uint32_t RushPick0(uint64_t s, uint64_t r) { return RushPick(0, s, r); }
static uint32_t RushPick1(uint64_t s, uint64_t r) { return RushPick(1, s, r); }
static void RushHoldInstall(void) {
    static const char* const pat[2] = {"94 FE 60 02 00 00 48 8B B8 F8 00 00 00 0F B6 5A 39 E8 ?? ?? ?? ?? 44 8D 4B FF 44 88 7C 24 20 45 33 C0 8B D0 48 8B CE FF D7",
                                       "48 8B 06 48 8B CE 0F B6 5A 39 48 8B B8 F8 00 00 00 E8 ?? ?? ?? ?? 44 8D 4B FF 44 88 7C 24 20 45 33 C0 8B D0 48 8B CE FF D7"};
    if (g_rush_hold_state) return;
    g_rush_hold_state = 2; uint8_t* site[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
        GrPat p; const uint8_t* hit = 0; const int n = GrParse(pat[k], &p) ? GrScan(&p, &hit) : -1;
        if (n != 1 || hit[17] != 0xE8) { Log("BOSS RUSH rhythm: the place where a boss picks his next move was not found (%d of 2, %d matches): his own follow-ups can still run into the player's time", k + 1, n); PSkip_Off("Combat", "boss next move", NULL); return; }
        site[k] = (uint8_t*)hit + 17;
    }
    int ok = 0;
    for (int k = 0; k < 2; ++k) {
        if (!CbClaim((uintptr_t)site[k], 5, "boss next move")) break;
        uint8_t* const s = CbNear(site[k]); const uint64_t fn = (uint64_t)(uintptr_t)(k ? RushPick1 : RushPick0); if (!s) break;
        s[0] = 0x48; s[1] = 0xB8; memcpy(s + 2, &fn, 8); s[10] = 0xFF; s[11] = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 12);  // mov rax, fn | jmp rax
        ok += HcChainCall(site[k], (uintptr_t)s, RushPickPublish, (void*)(intptr_t)k, 0) == HC_OK;
    }
    if (ok == 2) g_rush_hold_state = 1;
    Log("BOSS RUSH rhythm: his next move is asked first at +%llX and +%llX (%d of 2 in)", (unsigned long long)((uintptr_t)site[0] - B), (unsigned long long)((uintptr_t)site[1] - B), ok);
}
static uint64_t RushState(uint64_t actor) { uint64_t c = 0, s = 0; return actor && Rd64(actor + 0x3B0, &c) && c && Rd64(c + 8, &s) ? s : 0; }
// Start his attack `id` now.
static __attribute__((noinline)) int RushStart(uint64_t state, uint32_t id) {
    if (!state || !Grva(0x66C4A8)) return 0;
    __try { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(state, (uint64_t)id, 0, 0.0f); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// The same, blended into over 8 frames, as the game's own calls do it: also out of a running move.
static __attribute__((noinline)) int RushStartSoft(uint64_t state, uint32_t id) {
    if (!state || !Grva(0x66C4A8)) return 0;
    __try { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(state, (uint64_t)id, 2, 8.0f); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// How far the player is from him, in cm; 0 = not known.
static int RushFar(uint64_t actor) {
    float p[4], q[4]; if (!actor || !PlayerPos(p) || !N3DlRd(q, actor + 0x110, 16)) return 0;
    const float x = p[0] - q[0], y = p[1] - q[1], z = p[2] - q[2], d = sqrtf(x * x + y * y + z * z); return d > 0 && d < 100000 ? (int)d : 0;
}
