// Arena walls from the mission scripts (TASK #156432) (part of arena_scan.h, rewrite M8; included only from there).
#pragma once
// TASK #156432: arena walls. A mission's boss fight switches its arena walls on from the script function that starts the battle: Yamagata
// (0x1CBC) sub_event_boss_clear_check = fog gate 66599 -> Stage::EnableCollision('FE4Model[set-col-InvWall-1m][S01_SEN_04_HITOKOTO][0060]')
// -> boss create -> Mission::BossBattleMode; Futamata (0x1C7C) calls invisible_wall_boss_disable (4 InvWalls) first. Rule: boss functions =
// non-library functions that call Mission::BossBattleMode, or a Function:: library function that does (DuelCommonFlow*). Their arena walls =
// literal names passed to Stage::EnableCollision in their body and in the user functions they call (CALL_FN, transitively), plus literal names
// passed to a helper whose body enables its own parameter (Function::Disp_ModelGroup_Flag). Script::Create threads are not followed.
// Name -> hash = the game's own 60C348(name, 0, 1): h += c * m * 31, m *= 31 over signed chars (0x272771F9 for the Yamagata wall).
// Offline twin: tools/arena_walls.py (same rule over data/extract); tests/arena_walls_test.c compares the two.
typedef struct { uint32_t mid, hash; } AsWall;
static AsWall* as_walls; static int as_nwalls;
static uint32_t AsH31(const uint8_t* s, size_t n) {
    uint32_t h = 0, m = 1;
    for (size_t i = 0; i < n && s[i]; ++i) { int32_t c = (int8_t)s[i]; h += (uint32_t)c * m * 31u; m *= 31u; }
    return h;
}
typedef struct { uint8_t kind; uint16_t a; int32_t str[4]; } AsEv;  // 'B' BossBattleMode, 'E' enable / 'D' disable (str[0] = string index, or -1-param), 'C' call fn a
typedef struct { AsEv* ev; int nev, boss, helper, seen, dhelper; uint32_t helperParams, dhelperParams; } AsFn;
static void AsWallsAdd(uint32_t mid, uint32_t h) {
    for (int i = 0; i < as_nwalls; ++i) if (as_walls[i].mid == mid && as_walls[i].hash == h) return;
    as_walls = (AsWall*)realloc(as_walls, (as_nwalls + 1) * sizeof(AsWall)); as_walls[as_nwalls].mid = mid; as_walls[as_nwalls].hash = h; ++as_nwalls;
}
static int AsFnUser(const char** names, const uint16_t* nlen, unsigned cnt, unsigned a) {  // a user function, not a Function:: library one
    return a < cnt && names[a] && !(nlen[a] >= 10 && !memcmp(names[a], "Function::", 10));
}
static int AsWallPut(uint32_t* out, int nout, int cap, uint32_t h) {
    for (int t = 0; t < nout; ++t) if (out[t] == h) return nout;
    if (nout < cap) out[nout++] = h;
    return nout;
}
// script bytes -> hashes of its arena walls (out, up to cap). Returns the count, 0 = none / not decodable.
static int AsScriptArenaWalls(const uint8_t* d, size_t n, uint32_t* out, int cap) {
    int nout = 0; if (!d || n < 4) return 0;
    size_t q = 1 + d[0]; if (q + 2 > n) return 0;
    unsigned cnt = d[q] | (d[q + 1] << 8); q += 2;
    const char** names = (const char**)calloc(cnt + 1, sizeof(char*)); uint16_t* nlen = (uint16_t*)calloc(cnt + 1, 2);
    uint16_t* symA = 0; int32_t* symOf = 0; size_t* soff = 0; uint16_t* slen = 0; AsFn* fn = 0; unsigned ns = 0, nstr = 0;
    for (unsigned i = 0; i < cnt; ++i) { if (q + 6 > n) goto done; unsigned l = d[q] | (d[q + 1] << 8); if (q + 6 + l > n) goto done; names[i] = (const char*)d + q + 6; nlen[i] = (uint16_t)l; q += 6 + l + 1; }
    if (q + 2 > n) goto done;
    ns = d[q] | (d[q + 1] << 8); q += 2;
    if (q + 6 * (size_t)ns > n) goto done;
    symA = (uint16_t*)calloc(ns + 1, 2); symOf = (int32_t*)malloc(65536 * sizeof(int32_t)); for (int i = 0; i < 65536; ++i) symOf[i] = -1;
    for (unsigned i = 0; i < ns; ++i) { unsigned a = d[q + 6 * i] | (d[q + 6 * i + 1] << 8), b = d[q + 6 * i + 2] | (d[q + 6 * i + 3] << 8); symA[i] = (uint16_t)a; symOf[b] = (int32_t)a; }
    q += 6 * (size_t)ns;
    // code start: op 0x35 (function table) with u16 = nSyms + 1 (lfm_disasm.load); string pool = u16 count, then count x {u16 len, bytes, NUL}
    size_t cs = q;
    { const uint8_t sig[4] = {0x35, 0, (uint8_t)((ns + 1) & 0xFF), (uint8_t)((ns + 1) >> 8)}; while (cs + 4 <= n && memcmp(d + cs, sig, 4)) ++cs; }
    if (cs + 4 > n) goto done;
    for (size_t o = q; o + 2 <= cs && !nstr; ++o) {
        unsigned N = d[o] | (d[o + 1] << 8); if (!N || N > 20000) continue;
        size_t p = o + 2; unsigned k = 0;
        for (; k < N; ++k) { if (p + 2 > cs) break; unsigned l = d[p] | (d[p + 1] << 8); if (p + 3 + l > cs || d[p + 2 + l]) break; p += 3 + l; }
        if (k != N || cs - p > 8) continue;
        soff = (size_t*)malloc(N * sizeof(size_t)); slen = (uint16_t*)malloc(N * 2); p = o + 2;
        for (k = 0; k < N; ++k) { unsigned l = d[p] | (d[p + 1] << 8); soff[k] = p + 2; slen[k] = (uint16_t)l; p += 3 + l; }
        nstr = N;
    }
    fn = (AsFn*)calloc(ns + 1, sizeof(AsFn));
    {
        int cur = -1, ro[8] = {0}, nr = 0; uint32_t rv[8] = {0}; size_t i = cs;
        while (i + 2 <= n) {
            unsigned o = d[i] | (d[i + 1] << 8); size_t ln;
            if (o == 0x1b || o == 0x1f || o == 0x3b || o == 0x3a || o == 0x01 || o == 0x2f || o == 0x50 || o == 0x51) ln = 2;
            else if (o == 0x29 || o == 0x2d || o == 0x22 || o == 0x23 || o == 0x24 || o == 0x30 || o == 0x31 || o == 0x05 || o == 0x11 || o == 0x3e || o == 0x3d) ln = 4;
            else if (o == 0x35 || o == 0x2c || o == 0x2e) { if (i + 4 > n) break; ln = 2 + (size_t)(o == 0x35 ? 8 : 4) * (d[i + 2] | (d[i + 3] << 8)); }
            else ln = 0;
            if (o > 0x5f || i + 2 + ln > n) break;
            const uint8_t* x = d + i + 2; const unsigned v = ln >= 2 ? (unsigned)(x[0] | (x[1] << 8)) : 0;
            if (o == 0x3b && v < ns) cur = (int)v;
            else if ((o == 0x1b || o == 0x1f) && cur >= 0) {
                const int si = o == 0x1b ? symOf[v] : (v < ns ? (int)symA[v] : -1); char nm[96] = {0};
                if (si >= 0 && (unsigned)si < cnt && names[si]) snprintf(nm, sizeof nm, "%.*s", nlen[si] < 95 ? nlen[si] : 95, names[si]);
                // call args: the run of arg-ish ops right before the call (lfm_disasm.call_args), oldest first; string = 0x2f u16, param = 0x3e kind 1
                int32_t args[4] = {-100, -100, -100, -100}; int na = 0, j = nr - 1; const int lo = nr - 8 < 0 ? 0 : nr - 8;
                while (j >= lo) { const int op = ro[j % 8]; if (op == 0x29 || op == 0x2f || op == 0x2d || op == 0x3e || op == 0x15 || op == 0x16 || op == 0x2b || op == 0x2a || op == 0x2c || op == 0x2e || op == 0x0a || op == 0x0c) --j; else break; }
                for (j = j + 1; j < nr && na < 4; ++j) {
                    const int op = ro[j % 8]; const uint32_t a = rv[j % 8];
                    args[na++] = op == 0x2f && a < nstr ? (int32_t)a : op == 0x3e && (a & 0xFFFF) == 1 ? -1 - (int32_t)(a >> 16) : -100;
                }
                AsEv e; memset(&e, 0, sizeof e); memcpy(e.str, args, sizeof args);
                if (o == 0x1b && !strcmp(nm, "Mission::BossBattleMode")) e.kind = 'B';
                else if (o == 0x1b && !strcmp(nm, "Stage::EnableCollision")) { e.kind = 'E'; e.str[0] = na ? args[na - 1] : -100; }
                else if (o == 0x1b && !strcmp(nm, "Stage::DisableCollision")) { e.kind = 'D'; e.str[0] = na ? args[na - 1] : -100; }
                else if (o == 0x1f && v < ns) { e.kind = 'C'; e.a = (uint16_t)v; }
                if (e.kind) { fn[cur].ev = (AsEv*)realloc(fn[cur].ev, (fn[cur].nev + 1) * sizeof(AsEv)); fn[cur].ev[fn[cur].nev++] = e; }
            }
            const int s = nr % 8; ro[s] = (int)o; rv[s] = ln == 4 ? AsU32(x) : ln >= 2 ? v : 0; ++nr;
            i += 2 + ln;
        }
    }
    {
        for (unsigned f = 0; f < ns; ++f) for (int k = 0; k < fn[f].nev; ++k) {
            const AsEv* e = &fn[f].ev[k];
            if (e->kind == 'B') fn[f].boss = 1;
            if (e->kind == 'E' && e->str[0] <= -1 && e->str[0] > -33) { fn[f].helper = 1; fn[f].helperParams |= 1u << (-1 - e->str[0]); }
            if (e->kind == 'D' && e->str[0] <= -1 && e->str[0] > -33) { fn[f].dhelper = 1; fn[f].dhelperParams |= 1u << (-1 - e->str[0]); }
        }
        int* stack = (int*)malloc((ns + 1) * sizeof(int));
        for (unsigned f = 0; f < ns; ++f) {
            if (!AsFnUser(names, nlen, cnt, symA[f])) continue;
            int boss = fn[f].boss;
            for (int k = 0; k < fn[f].nev && !boss; ++k) { const AsEv* e = &fn[f].ev[k]; if (e->kind == 'C' && !AsFnUser(names, nlen, cnt, symA[e->a]) && fn[e->a].boss) boss = 1; }
            if (!boss) continue;
            for (unsigned z = 0; z < ns; ++z) fn[z].seen = 0;
            int sp = 0; stack[sp++] = (int)f; fn[f].seen = 1;
            while (sp) {
                const int g = stack[--sp];
                for (int k = 0; k < fn[g].nev; ++k) {
                    const AsEv* e = &fn[g].ev[k];
                    if (e->kind == 'E' && e->str[0] >= 0) nout = AsWallPut(out, nout, cap, AsH31(d + soff[e->str[0]], slen[e->str[0]]));
                    if (e->kind != 'C') continue;
                    if (fn[e->a].helper) {   // helper(name, ...): the name sits in the parameter its body enables (1-based v1.k)
                        for (int pi = 0; pi < 4; ++pi) if (((fn[e->a].helperParams >> (pi + 1)) & 1) && e->str[pi] >= 0) nout = AsWallPut(out, nout, cap, AsH31(d + soff[e->str[pi]], slen[e->str[pi]]));
                        continue;
                    }
                    if (AsFnUser(names, nlen, cnt, symA[e->a]) && !fn[e->a].seen) { fn[e->a].seen = 1; stack[sp++] = e->a; }
                }
            }
        }
        free(stack);
        // Keep only walls the script also switches off somewhere (Stage::DisableCollision on the name, or a helper whose body
        // disables its parameter) = fight-only walls. A collision the script never switches off is scenery that stays (Honnoji
        // 0x401E wreck / BOSS-throne: enabled with SetModelDispFlag at the fight, never disabled); releasing it would make
        // visible props walkable.
        int keep = 0;
        for (int t = 0; t < nout; ++t) {
            int off = 0;
            for (unsigned f = 0; f < ns && !off; ++f) for (int k = 0; k < fn[f].nev && !off; ++k) {
                const AsEv* e = &fn[f].ev[k];
                if (e->kind == 'D' && e->str[0] >= 0 && AsH31(d + soff[e->str[0]], slen[e->str[0]]) == out[t]) off = 1;
                if (e->kind == 'C' && fn[e->a].dhelper)
                    for (int pi = 0; pi < 4 && !off; ++pi)
                        if (((fn[e->a].dhelperParams >> (pi + 1)) & 1) && e->str[pi] >= 0 && AsH31(d + soff[e->str[pi]], slen[e->str[pi]]) == out[t]) off = 1;
            }
            if (off) out[keep++] = out[t];
        }
        nout = keep;
    }
done:
    if (fn) for (unsigned f = 0; f < ns; ++f) free(fn[f].ev);
    free(fn); free(names); free(nlen); free(symA); free(symOf); free(soff); free(slen);
    return nout;
}
// 1 = hash is an arena wall of mission mid, 0 = it is not, -1 = the scan found no arena wall for mid (unknown)
static __attribute__((unused)) int AsArenaWall(uint32_t mid, uint32_t hash) {  // Boss Insert's WallRelease (Training / Trips scan only)
    int any = 0;
    for (int i = 0; i < as_nwalls; ++i) if (as_walls[i].mid == mid) { if (as_walls[i].hash == hash) return 1; any = 1; }
    return any ? 0 : -1;
}
