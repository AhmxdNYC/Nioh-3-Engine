// human #135146 / TASK #135148: a soul core's hit count from the game's own action data, the way Training gets boss hit counts
// (Nioh3Training auto_moves.h AmWindows). Pure logic, no game access (glue: forms_hits.inc SealDataHits; test: mod/soulcores/tests/seal_data_hits_test.cpp).
// The seal (the yokai of a soul-core form) plays a short action chain from its own action file (live log 11-25: 80D5F C52 -> C58 -> C57,
// 5216E C53 -> C54 -> C55 -> C56 -> C57). Each action names its own hitbox rows (192 bytes: u16 +0x08 start frame, +0x0A end frame or FFFF,
// +0x0C length, +0x10 power, +0x12 element, byte +0xA5 hit group). The live counter ([SealHits*]) counts BURSTS: the attack collider pool going
// from empty to non-empty. So here a burst = damaging timed windows of one action merged when they overlap or touch, whatever their group.
// The chain follows the finish link (row +0xE0) from the action the seal is bound in, not into a self loop, max 8 actions.
// The count is only CERTAIN when nothing in the chain can hit outside its own timed rows: no damaging untimed row (fired by a spawned object)
// and no spawn event (+0x40 events, 20000+N) that is not ambient (a spawn at frame 0 present in >= 80 % of the file's actions is a standing
// body / weapon object, the Training rule). Helper characters spawned through 65A8A8 are not in the file: the live burst counter stays the
// fallback, and the bound log line names both numbers so a live run can check them.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

enum { SDH_IDLE_ACT = 0x1, SDH_ROW = 0x150, SDH_HB = 192, SDH_MAXROWS = 64, SDH_MAXCHAIN = 8, SDH_EVENTS = 16 };

struct SdhAction {
    uint16_t id = 0xFFFF, next = 0xFFFF;
    uint16_t ev[SDH_EVENTS] = {}, evFrame[SDH_EVENTS] = {};
    // TASK #141728: 1 = the spawn event's object may hit (default), 0 = its object tree has no damaging hitbox (SdhObjMayHit below).
    uint8_t evHits[SDH_EVENTS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    int nhb = 0;
    const uint8_t* hb = nullptr;  // nhb x 192-byte hitbox rows (caller's buffer)
};

struct SdhResult {
    int bursts = 0;       // merged damaging windows over the chain
    int windows = 0;      // windows before the cross-group merge (AmWindows-like count, for the log)
    int untimed = 0;      // damaging rows with no start frame (fired by something else)
    int spawns = 0;       // non-ambient spawn events in the chain whose object may hit
    int freeSpawns = 0;   // TASK #141728: non-ambient spawn events whose object tree is proven hit-free (not a hit source)
    int chain = 0;        // actions walked
    uint16_t ids[SDH_MAXCHAIN] = {};
    int perAct[SDH_MAXCHAIN] = {};
    uint16_t lastEnd = 0; // end frame of the last burst, in its own action's frames
    // TASK #137323: chain positions of the first / last action with a burst (-1 none) and the first burst's start frame (Fast summon phases)
    int firstIdx = -1, lastIdx = -1;
    uint16_t firstStart = 0;
    // TASK #140119: start frame of the LAST damaging timed row of the last action with a burst (the last hitbox the data lets out),
    // the start of its last merged burst, and whether the chain is fully mapped: loopHits = the chain runs back into an action that
    // hits (self loop / cycle: it can play again), cut = the chain left the file (unknown next action) or hit the SDH_MAXCHAIN cap.
    uint16_t lastStart = 0, lastBurstStart = 0;
    bool loopHits = false, cut = false;
    // TASK #141441: chain position of the last action with ANY hit source (a damaging timed row, a damaging untimed row or a
    // non-ambient spawn event; -1 none) and the last frame of that action at which a source still acts: the end of its last
    // damaging timed row, or its last non-ambient spawn event frame, whichever is later. Past it the seal's own data lets out nothing.
    int srcIdx = -1;
    uint16_t srcEnd = 0;
    // TASK #141595 (regression risk in f939ac13): the last source action holds a damaging UNTIMED row (fired by a spawned object, no frame
    // of its own). Its frame says nothing about when that row can still hit, so that action is done only once the seal has LEFT it.
    bool srcUntimed = false;
    // TASK #141195 made a cut chain never certain (Yasha 5B402: data 3, chain cut after C53, 4 live bursts). Human #145719 (TASK #145723)
    // reverted it: with the count not certain the form learned every burst up to the yokai's own end, including the chained action's
    // projectile (6 bursts, form held 3.8 s), the idle time he does not want. A cut chain counts as certain again: the form ends at the
    // bound action's last burst (a later live burst seen before the despawn still raises the learned count via the tail watch).
    // The 0 ms proofs below keep their own !cut checks.
    bool certain() const { return bursts > 0 && !untimed && !spawns; }
};

static inline uint16_t SdhU16(const uint8_t* p, int o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
// One hitbox row (SDH_HB bytes): start frame +8 (0xFFFF = untimed), end frame +0xA (0xFFFF = start + length +0xC), power +0x10,
// element +0x12. A row damages when power or element is set.
static inline const uint8_t* SdhRow(const SdhAction& a, int i) { return a.hb + (size_t)i * SDH_HB; }
static inline uint16_t SdhRowStart(const uint8_t* r) { return SdhU16(r, 8); }
static inline bool SdhRowDamages(const uint8_t* r) { return SdhU16(r, 0x10) || SdhU16(r, 0x12); }
static inline uint16_t SdhRowEnd(const uint8_t* r, uint16_t s) {  // never before the start
    const uint16_t ef = SdhU16(r, 0xA), ln = SdhU16(r, 0xC);
    const uint16_t e = ef != 0xFFFF ? ef : (uint16_t)(s + ln);
    return e < s ? s : e;
}

// Bursts of one action: damaging timed rows, sorted by start, merged when start <= previous end + 1.
static inline int SdhActionBursts(const SdhAction& a, int* untimed, int* windows, uint16_t* lastEnd, uint16_t* lastBurstStart = nullptr) {
    uint16_t st[SDH_MAXROWS], en[SDH_MAXROWS]; int n = 0;
    for (int i = 0; i < a.nhb && i < SDH_MAXROWS; ++i) {
        const uint8_t* r = SdhRow(a, i);
        const uint16_t s = SdhRowStart(r);
        if (!SdhRowDamages(r)) continue;
        if (s == 0xFFFF) { ++*untimed; continue; }
        st[n] = s; en[n] = SdhRowEnd(r, s); ++n;
    }
    for (int i = 1; i < n; ++i) { uint16_t s = st[i], e = en[i]; int j = i - 1; while (j >= 0 && st[j] > s) { st[j + 1] = st[j]; en[j + 1] = en[j]; --j; } st[j + 1] = s; en[j + 1] = e; }
    // distinct (start) keys ~ windows for the log
    for (int i = 0; i < n; ++i) if (!i || st[i] != st[i - 1]) ++*windows;
    int b = 0; int curEnd = -2, curStart = 0;
    for (int i = 0; i < n; ++i) {
        if (st[i] <= curEnd + 1) { if (en[i] > curEnd) curEnd = en[i]; }
        else { ++b; curEnd = en[i]; curStart = st[i]; }
    }
    if (b) { *lastEnd = (uint16_t)curEnd; if (lastBurstStart) *lastBurstStart = (uint16_t)curStart; }
    return b;
}

// TASK #137323: start frame of the first damaging timed row of one action (0xFFFF none).
static inline uint16_t SdhActionFirstStart(const SdhAction& a) {
    uint16_t best = 0xFFFF;
    for (int i = 0; i < a.nhb && i < SDH_MAXROWS; ++i) {
        const uint8_t* r = SdhRow(a, i);
        const uint16_t s = SdhRowStart(r);
        if (SdhRowDamages(r) && s != 0xFFFF && s < best) best = s;
    }
    return best;
}

// TASK #140119: start frame of the last damaging timed row of one action (0xFFFF none): the last hitbox this action lets out.
static inline uint16_t SdhActionLastStart(const SdhAction& a) {
    uint16_t best = 0xFFFF;
    for (int i = 0; i < a.nhb && i < SDH_MAXROWS; ++i) {
        const uint8_t* r = SdhRow(a, i);
        const uint16_t s = SdhRowStart(r);
        if (SdhRowDamages(r) && s != 0xFFFF && (best == 0xFFFF || s > best)) best = s;
    }
    return best;
}

// TASK #148301: end frame of the last timed hitbox row of one action, power-0 / element-0 rows included (0 none). Not a burst count.
static inline uint16_t SdhActionLastRowEnd(const SdhAction& a) {
    uint16_t best = 0;
    for (int i = 0; i < a.nhb && i < SDH_MAXROWS; ++i) {
        const uint8_t* r = SdhRow(a, i);
        const uint16_t s = SdhRowStart(r);
        if (s == 0xFFFF) continue;
        const uint16_t e = SdhRowEnd(r, s);
        if (e > best) best = e;
    }
    return best;
}
// TASK #141441: end frame of the last damaging timed row of one action (0 none): the frame its last hitbox closes.
static inline uint16_t SdhActionLastEnd(const SdhAction& a) {
    uint16_t best = 0;
    for (int i = 0; i < a.nhb && i < SDH_MAXROWS; ++i) {
        const uint8_t* r = SdhRow(a, i);
        const uint16_t s = SdhRowStart(r);
        if (!SdhRowDamages(r) || s == 0xFFFF) continue;
        const uint16_t e = SdhRowEnd(r, s);
        if (e > best) best = e;
    }
    return best;
}

// SdhCount helpers (split #164678)
static __forceinline void SdhAmbient(const SdhAction* acts, int na, uint16_t (&amb)[64], int& namb) {
    uint16_t seen[256]; int cnt[256]; int ns = 0;
    for (int i = 0; i < na; ++i) {
        uint16_t mine[SDH_EVENTS]; int nm = 0;
        for (int k = 0; k < SDH_EVENTS; ++k) {
            const uint16_t e = acts[i].ev[k];
            if (e < 20000 || e == 0xFFFF || acts[i].evFrame[k] != 0) continue;
            bool dup = false; for (int q = 0; q < nm; ++q) dup |= mine[q] == e;
            if (dup) continue; mine[nm++] = e;
            int s = -1; for (int q = 0; q < ns; ++q) if (seen[q] == e) { s = q; break; }
            if (s < 0 && ns < 256) { s = ns++; seen[s] = e; cnt[s] = 0; }
            if (s >= 0) ++cnt[s];
        }
    }
    for (int q = 0; q < ns && namb < 64; ++q) if (cnt[q] * 5 >= na * 4) amb[namb++] = seen[q];
}
static __forceinline void SdhSpawns(const SdhAction* const& a, const uint16_t (&amb)[64], const int& namb, SdhResult& r, uint16_t& spEnd) {
    for (int k = 0; k < SDH_EVENTS; ++k) {
        const uint16_t e = a->ev[k];
        if (e < 20000 || e == 0xFFFF) continue;
        bool isAmb = false; for (int q = 0; q < namb; ++q) isAmb |= amb[q] == e;
        if (isAmb) continue;
        if (!a->evHits[k]) { ++r.freeSpawns; continue; }  // TASK #141728: a visual / sound object of the move: no hit, no source frame
        ++r.spawns; if (a->evFrame[k] > spEnd) spEnd = a->evFrame[k];
    }
}
// acts = every action of the seal's file (for the ambient rule and the chain lookup); start = the action id the seal is bound in.
static inline SdhResult SdhCount(const SdhAction* acts, int na, uint16_t start) {
    SdhResult r;
    if (!acts || na <= 0) return r;
    // ambient spawn ids: at frame 0 in >= 80 % of the actions
    uint16_t amb[64]; int namb = 0;
    SdhAmbient(acts, na, amb, namb);
    uint16_t cur = start;
    for (int depth = 0; depth < SDH_MAXCHAIN && cur != 0xFFFF; ++depth) {
        const SdhAction* a = nullptr;
        for (int i = 0; i < na; ++i) if (acts[i].id == cur) { a = &acts[i]; break; }
        if (!a) { r.cut = true; break; }
        bool again = false; for (int q = 0; q < r.chain; ++q) if (r.ids[q] == cur) { again = true; r.loopHits |= r.perAct[q] > 0; }
        if (again) break;
        r.ids[r.chain] = cur;
        uint16_t le = 0, lb = 0;
        const int untimedBefore = r.untimed, spawnsBefore = r.spawns;
        const int b = SdhActionBursts(*a, &r.untimed, &r.windows, &le, &lb);
        r.perAct[r.chain] = b; r.bursts += b;
        if (b) { r.lastEnd = le; r.lastIdx = r.chain; r.lastBurstStart = lb; const uint16_t ls = SdhActionLastStart(*a); r.lastStart = ls != 0xFFFF ? ls : lb; }
        if (b && r.firstIdx < 0) { r.firstIdx = r.chain; r.firstStart = SdhActionFirstStart(*a); }
        uint16_t spEnd = 0;
        SdhSpawns(a, amb, namb, r, spEnd);
        // TASK #141441: the idle action (0x1, the game's idle: the seal's attack is over there) is never a hit source; a spawn event
        // in it is the idle's own effect (live 07:36 Onmoraki 72E4F: the idle's spawn made the idle edge the only end).
        if (a->id != SDH_IDLE_ACT && (b || r.untimed > untimedBefore || r.spawns > spawnsBefore)) {  // TASK #141441
            r.srcIdx = r.chain; r.srcEnd = SdhActionLastEnd(*a); r.srcUntimed = r.untimed > untimedBefore;  // TASK #141595
            if (spEnd > r.srcEnd) r.srcEnd = spEnd;
        }
        ++r.chain;
        if (a->next == a->id) { r.loopHits |= b > 0; cur = 0xFFFF; break; }
        cur = a->next;
    }
    if (cur != 0xFFFF && r.chain >= SDH_MAXCHAIN) r.cut = true;
    return r;
}

static inline void SdhDescribe(const SdhResult& r, char* out, size_t cap) {
    size_t p = 0; out[0] = 0;
    for (int i = 0; i < r.chain && p + 16 < cap; ++i) p += (size_t)snprintf(out + p, cap - p, "%s%X:%d", i ? " > " : "", r.ids[i], r.perAct[i]);
    if (p + 64 < cap) snprintf(out + p, cap - p, " (windows %d, untimed %d, spawns %d, hit-free spawns %d, last burst ends f%u, last window opens f%u, last source f%u%s%s)", r.windows, r.untimed,
                               r.spawns, r.freeSpawns, r.lastEnd, r.lastStart, r.srcEnd, r.loopHits ? ", loops" : "", r.cut ? ", chain cut" : "");
}

// TASK #141728 (live 11-27 08:20, BR e038c4d4: SealExitZero turned back 0.66-2.05 s after the last hitbox closed on every not-certain core,
// because srcEnd was a late spawn event frame: Ippon-Datara D15AC last burst f60, spawn f115; Flying Bolt 30744 f35 / f101; Kodama E7421
// f78 / f563; Kyokotsu 54D10 f145 / f183). A spawn event is a hit source only if its object can hit. Same tree walk as Nioh3Training
// auto_moves.h AmObjMayHit (human #123773, checked on all 373 archive_01 action files): spawned object = 336-byte row of the file's
// sub-table 7 (event 20000+N = row N), components = 80-byte rows of sub-table 8. Object byte +0x14 > 2 = may hit; its own hitbox =
// action u16 +0x12, slot byte +0x15 (0xFF none) in that action's hitbox list; +0x110 6 x u16 components (type u16 +0x4C: 33 = hitbox,
// u16 +0x00 action, +0x04 slot; 3 = child object u16 +0x04); +0x100 4 x u16 child objects. A tree with no damaging hitbox row (power and
// element 0) is a visual / sound object. Anything unresolved = may hit (conservative). memo: n7 bytes, 0 unseen, 1 busy, 2 free, 3 hits.
enum { SDH_OBJ = 336, SDH_OBJC = 80 };
static inline int SdhSlotHits(const SdhAction* acts, int na, uint16_t act, uint32_t slot) {
    for (int i = 0; i < na; ++i) if (acts[i].id == act) {
        if (!acts[i].hb || slot >= (uint32_t)acts[i].nhb) return 1;
        return SdhRowDamages(SdhRow(acts[i], (int)slot));
    }
    return 1;  // action not in the file: not resolved
}
static inline int SdhObjMayHit(const SdhAction* acts, int na, const uint8_t* o7, int n7, const uint8_t* o8, int n8, uint32_t ev, uint8_t* memo) {
    if (!o7 || n7 <= 0 || !memo || ev < 20000 || ev == 0xFFFF || ev - 20000 >= (uint32_t)n7) return 1;
    const uint32_t N = ev - 20000; const uint8_t* b = o7 + (size_t)N * SDH_OBJ;
    if (memo[N]) return memo[N] != 2;  // busy (cycle) counts as may hit
    memo[N] = 1;
    int hit = b[0x14] > 2;
    if (!hit && b[0x15] != 0xFF) hit = SdhSlotHits(acts, na, SdhU16(b, 0x12), b[0x15]);
    for (int k = 0; k < 6 && !hit; ++k) {
        const uint16_t c = SdhU16(b, 0x110 + 2 * k);
        if (c == 0xFFFF) continue;
        if (!o8 || c >= n8) { hit = 1; break; }
        const uint8_t* e = o8 + (size_t)c * SDH_OBJC; const uint16_t ty = SdhU16(e, 0x4C);
        if (ty == 33) hit = SdhSlotHits(acts, na, SdhU16(e, 0), SdhU16(e, 4));
        else if (ty == 3) hit = SdhObjMayHit(acts, na, o7, n7, o8, n8, SdhU16(e, 4), memo);
        else for (int z = 0; z < 0x4C && !hit; z += 2) {
            const uint16_t v = SdhU16(e, z);
            if (v >= 20000 && v - 20000u < (uint32_t)n7) hit = 1;
            else if (v >= 1000) for (int i = 0; i < na && !hit; ++i) hit = acts[i].id == v;
        }
    }
    for (int k = 0; k < 4 && !hit; ++k) { const uint16_t c = SdhU16(b, 0x100 + 2 * k); if (c && c != 0xFFFF) hit = SdhObjMayHit(acts, na, o7, n7, o8, n8, c, memo); }
    memo[N] = hit ? 3 : 2;
    return hit;
}
// Fill every action's evHits from the object tables (no tables: every spawn may hit, the rule before #141728).
static inline void SdhMarkSpawnHits(SdhAction* acts, int na, const uint8_t* o7, int n7, const uint8_t* o8, int n8, uint8_t* memo) {
    for (int i = 0; i < na; ++i) for (int k = 0; k < SDH_EVENTS; ++k) {
        const uint16_t e = acts[i].ev[k];
        acts[i].evHits[k] = (e < 20000 || e == 0xFFFF) ? 1 : (uint8_t)SdhObjMayHit(acts, na, o7, n7, o8, n8, e, memo);
    }
}

// TASK #135408 (regression gap in f3b2e14f): the form's wanted burst count from game data. Seal data at bind, plus every helper
// actor's data, whether the helper joined BEFORE the seal bound (pre-bind sources) or after, from either source list. Each actor is
// read once. Never below the learned count; a helper whose data is not certain/unreadable drops the data count (learned or idle fallback).
struct SdhWant {
    int learned = 0, sealData = 0, helperData = 0, want = 0;
    bool fromData = false;
    uint64_t seen[16] = {}; int nSeen = 0;  // helpers already folded in (cap: more helpers than this are ignored, never double counted)
    void Reset() { *this = SdhWant(); }
    // dataMode = [SealHitsData] mode (1 = use the data count). data > 0 = certain count; 0 not certain; < 0 unread.
    void Bind(int learnedHits, int data, int dataMode) {
        Reset(); learned = learnedHits; sealData = data; want = learnedHits;
        fromData = dataMode == 1 && data > 0;
        if (fromData) want = data > learned ? data : learned;
    }
    bool Seen(uint64_t actor) const { for (int i = 0; i < nSeen; ++i) if (seen[i] == actor) return true; return false; }
    // true when the helper should be read now (bound, data mode active, not read before). Marks it read.
    bool Take(uint64_t actor) {
        if (!fromData || !actor || Seen(actor) || nSeen >= 16) return false;
        seen[nSeen++] = actor; return true;
    }
    // Fold one helper's data count h in (call after Take returned true).
    void Join(int h) {
        if (!fromData) return;
        if (h > 0) { helperData += h; const int d = sealData + helperData; want = d > learned ? d : learned; }
        else { want = learned; fromData = false; }
    }
};

// TASK #135613 (human report, live 80D5F on d5bb22d5: data 0 (not certain), learned 1 -> the ghost exit fired at hit burst 1, 1.3 s after the
// press, while the yokai attacked on for ~2 s more and then despawned by itself). [Spirit] SealExitEndPct (default 90, 0 = off = the old rule).
// A hit count that is not a CERTAIN game-data count (data <= 0 / unread / dropped by a helper, or SealHitsData off) is low-confidence: the
// hit-N exit may not fire on the hit alone, only at max(hit-N exit time, bind + EndPct % of the attack's duration). The action data has no
// clip length (the action rows only time their hit windows; the motion player's end frame reads 0 on every seal, #61061), so the duration is
// the seal's own live end, bind -> idle edge (act 0x1 / end frame) or bind -> its own despawn, seen on an earlier FULL form of the same core
// this session (memory only, nothing written to the ini: human #61089, no stored timings). None seen yet -> no hit exit at all: the form
// ends on that live end signal (idle edge / despawn / FormMaxSec), which then gives the duration for the next use. Certain counts: unchanged.
// Press-relative ms (all exits are timed from the press). Returns the earliest exit time; -1 = hold for the live end signal.
static inline int SdhExitAtMs(bool certain, int pct, int hitExitMs, int boundMs, int durMs) {
    if (certain || pct <= 0) return hitExitMs;
    if (durMs <= 0) return -1;
    if (pct > 100) pct = 100;
    const int endMs = boundMs + (int)((long long)durMs * pct / 100);
    return hitExitMs > endMs ? hitExitMs : endMs;
}
// Per-core attack duration (bind -> live end) of full forms, normalised to x1 seal speed (ms * SealSpeed) so a SealSpeed change keeps it right.
// The longest one is kept (an exit is never moved earlier by a shorter, odd form). 32 cores; more replace the oldest slot.
struct SdhDurTable {
    uint32_t sid[32] = {}; int ms1x[32] = {}; int n = 0;
    void Reset() { *this = SdhDurTable(); }
    int Get(uint32_t id) const { for (int i = 0; i < n; ++i) if (sid[i] == id) return ms1x[i]; return 0; }
    // returns the stored value after the note
    int Note(uint32_t id, int ms, float mul) {
        if (!id || ms <= 0) return Get(id);
        const int v = (int)(ms * (mul > 0.f ? mul : 1.f) + 0.5f);
        for (int i = 0; i < n; ++i) if (sid[i] == id) { if (v > ms1x[i]) ms1x[i] = v; return ms1x[i]; }
        const int k = n < 32 ? n++ : (int)(id % 32);
        sid[k] = id; ms1x[k] = v; return v;
    }
    int At(uint32_t id, float mul) const { const int v = Get(id); return v > 0 ? (int)(v / (mul > 0.f ? mul : 1.f) + 0.5f) : 0; }
};

// TASK #135803 (human #135779/#135783, live 80D5F on d37fc753: hit burst 1 closed 2.04 s after the press, the SealExitEndPct hold kept
// the form up to 3.08 s, a ~1 s idle pause before the player turned back). [Spirit] SealExitSettleMs (default 200, -1 = off).
// The hold of a low-confidence count lets go once the game data says every hit the attack can make is in: the live burst count has reached
// both the wanted count and the seal's own timed bursts from data, no burst is open, and none opened for settleMs since the last close. Read from the seal's own action file at bind; no per-core ids.
// Live 16:54 (92e4a695, E0E94: own 2 bursts + 1 spawn event, the spawn never made a burst of its own, the form waited 1.35 s for the
// despawn): a spawn event does not always hit, so it is not counted. The wanted count is the learned count of FULL forms (every burst,
// the seal's and its spawns'), so the data adds only the floor of the seal's own timed bursts (untimed-only rows: at least 1).
static inline int SdhMinBursts(const SdhResult& r) { return r.bursts > 0 ? r.bursts : r.untimed ? 1 : 0; }

// TASK #136328 (human #136111 item 2, early escape; regression #136265). SealExitAfterShotMs turned back SealExitAfterShotMs after the
// close of hit 'want' even when that count was not certain. A learned count is the lowest of full forms and the gaps between bursts
// (0.7 s Ibaraki, 1.2 s A2ACB) are as long as 700 ms, so the form ended between two bursts with the yokai attack still going.
// Certain data count: unchanged. Not certain: the live count must also reach the data minimum, and this form's last close must be at or
// past the latest last-hit close (bind -> close) of a full form of this core this session (lastHitMs, SdhDurTable at x1). No full form yet
// = no early turn back (the EndPct / settle / idle hold decides, the rule before #136113). Same rule for every core id.
// A chain with no damaging window, no untimed row and no spawn (live 3B1AB: data 0/0/0) says nothing about when the
// hits end. The learned count is then a truncated form, and EndPct / after-shot must not turn the player back.
static inline bool SdhNoHitSource(const SdhResult& r) {
    return r.bursts <= 0 && !r.untimed && !r.spawns;
}
// Low-confidence EndPct time. Empty chain: always -1 (hold for the yokai's idle edge / despawn), even after a
// duration was learned. Otherwise SdhExitAtMs. Unread data (shapeOk false) keeps the old rule.
// TASK #138952 (human #138946 "they only play up to 80%"; live C383D: settle released at 1.549 s of a 3.146 s attack, EndPct at 80 %):
// a count that is not certain from game data (a spawn or untimed row can still hit, or the data was not read) cannot say the attack is
// over. Every low-confidence form now plays to the yokai's own end (idle edge / despawn / FormMaxSec). Same rule for every core.
static inline int SdhLowConfExitMs(bool shapeOk, const SdhResult& r, int pct, int hitExitMs, int boundMs, int durMs) {
    (void)shapeOk; (void)r; (void)pct; (void)hitExitMs; (void)boundMs; (void)durMs;
    return -1;
}
static inline bool SdhAfterShotOk(bool certain, int bursts, int want, int minBursts, int closeFromBindMs, int lastHitMs, int tolMs, bool noHitSource = false) {
    (void)noHitSource; (void)minBursts; (void)closeFromBindMs; (void)lastHitMs; (void)tolMs;
    if (want <= 0 || bursts < want) return false;
    return certain;  // TASK #138952: a count that is not certain never turns the player back early
}
static inline bool SdhHitsSettled(bool shapeOk, const SdhResult& r, int bursts, int want, bool open, int lastCloseMs, int nowMs, int settleMs) {
    if (!shapeOk || settleMs < 0 || open || lastCloseMs <= 0 || bursts <= 0 || want <= 0) return false;
    if (bursts < want || bursts < SdhMinBursts(r)) return false;
    // TASK #138494 (human #138491, Ninja 3B1AB on 1.8.44): a chain with no damaging window, no untimed row and no spawn says nothing
    // about the hits (they come from actors outside it), so it can never say 'every hit is in'. 3B1AB: data 0/0/0, learned 1, the form
    // ended after hit 1 of 3. Same rule for every core: the EndPct hold / the yokai's own end decides.
    if (r.bursts <= 0 && !r.untimed && !r.spawns) return false;
    // TASK #138952: settle only on a certain data count (a spawn / untimed row can still hit after a quiet gap: C383D own 0, spawns 4).
    if (!r.certain()) return false;
    return nowMs - lastCloseMs >= settleMs;
}

// TASK #140119 (live 11-26 23:39-23:42: Yamanba 52B7A data 15 exited at live burst "15" with a 16th burst 0.17 s later; One-eyed Oni 72FA
// data 4 counted 4 on one use and 3 on the next, so the form waited 1.6 s for the despawn). The live burst count flips when two windows close
// and reopen inside one tick. When the game data maps every hit the form can make, the exit comes from the seal's own action frame instead:
// the form ends when the seal, in the action that holds the chain's last burst, reaches the start frame of that action's last damaging
// row (the last hitbox the data lets out). Usable only when the count is a certain data count of the seal alone: data certain (no untimed
// row, no spawn event), the chain is fully mapped (no loop back into a hitting action, not cut), no helper data joined, nothing learned
// above the data. Anything else: -1 (the live count path decides, as before). Same rule for every core id.
static inline int SdhEndFrameOf(bool shapeOk, const SdhResult& r, const SdhWant& w) {
    if (!shapeOk || !r.certain() || r.lastIdx < 0 || r.lastIdx >= r.chain || r.loopHits || r.cut) return -1;
    if (!w.fromData || w.helperData != 0 || w.sealData != r.bursts || w.learned > w.sealData || w.want != w.sealData) return -1;
    return r.lastStart;
}
// The seal's live action / action frame (ctrl+78, same frames as the hitbox rows: 3B1AB C56 data f15..f25, live collider f15.1..f25.3).
static inline bool SdhEndFrameReached(const SdhResult& r, int endFrame, uint32_t act, float f) {
    return endFrame >= 0 && r.lastIdx >= 0 && act == r.ids[r.lastIdx] && f == f && f >= (float)endFrame;
}

// TASK #141441 (human #141298/#141299: "after the last hitbox and the last projectile just de-transform, no idle time"; 0 ms for every
// core, from game state, no per-core rows or timers). The seal's OWN data is done when its chain is fully mapped (no loop back into a
// hitting action, not cut) and the seal is in the chain's last source action at or past that action's last source frame (srcEnd), or has
// left the chain after being seen in it. That alone does not end the form: the glue also needs every hit collider of the press closed
// (seal + every source actor) and every thrown actor / hitting body part gone from the actor table (its projectile is gone).
// A count that is not certain cannot end early this way: before the last source frame the seal can still hit or throw.
// Live 07:34 Yoki 19C1F (data C53 > 1, learned 2): the seal went C53 -> C54, an action the finish link does not name, and hit again
// 0.87 s after a turn-back at hit 1. So the live count must reach the wanted count (learned count of full forms / data), and an action
// outside the mapped chain is no proof (the chain map is wrong for this form).
static inline bool SdhSealSourcesDone(bool shapeOk, const SdhResult& r, uint32_t act, float f, bool seenSrcAct, int bursts = 1, int want = 0) {
    if (!shapeOk || r.srcIdx < 0 || r.srcIdx >= r.chain || r.loopHits || r.cut) return false;
    if (want > 0 && bursts < want) return false;
    if (act == 0xFFFFFFFF) return false;  // unreadable action: no proof
    if (act == r.ids[r.srcIdx]) return !r.srcUntimed && f == f && f >= (float)r.srcEnd;  // untimed row: only after leaving (#141595)
    if (!seenSrcAct) return false;
    for (int i = r.srcIdx + 1; i < r.chain; ++i) if (act == r.ids[i]) return true;  // a later, source-free action of the mapped chain
    return false;  // back in an earlier source action, or in an action the chain does not name
}

// TASK #141883 (live 11-27 09:30-09:54, BR 9b5f673e, #141865: idle-pose exits median 721 / max 1144 ms after the last hitbox closed).
// The chain map follows the finish link (+0xE0) from the bind action, but the seal does not always play that chain: Mujina-like CA2E9 is
// bound in C56 (finish link outside the file = cut), then plays C57 (its hit) -> idle; 16127 maps C76 > C77 > C78 > C80 > 1 but plays
// C80 -> C81 -> C82 -> despawn. A cut or wrong map can never prove the data done, so every such form waited for the yokai's idle edge /
// despawn (the recovery animation after the last hit). Fix: when the seal is live in a readable action that the current map does not
// name, the map is rebuilt from that live action (same SdhCount walk, the action the seal is in IS the chain start from then on).
// No map, an unreadable action, the idle action (0x1: the attack is over there) and an action already mapped need no rebuild.
static inline bool SdhNeedsRemap(bool shapeOk, const SdhResult& r, uint32_t act) {
    if (act == 0xFFFFFFFF || act == 0xFFFF || act == SDH_IDLE_ACT) return false;
    if (!shapeOk) return true;
    for (int i = 0; i < r.chain && i < SDH_MAXCHAIN; ++i) if (act == r.ids[i]) return false;
    return true;
}
// Done check on a map rebuilt from the live action. A rebuilt map with a source action: SdhSealSourcesDone. A rebuilt map with NO source
// action at all (the seal left its hitting actions into a mapped, hit-free tail) is done only if the seal was seen in a source action of an
// earlier map this form (passedSrc) - a chain that never named a source says nothing about the hits (3B1AB data 0/0/0, #138494).
// TASK #141995 (regression risk on 94320abf): a rebuilt map exists only because the seal already left the finish-link chain once, so its
// finish links are no proof the seal stays in them (16127 C80 -> C81 is such a leave). A later hit reached by an action change the links do
// not name would be cut. So a rebuilt map proves the end only with a known hit count (want > 0) that the live count has reached; with
// want == 0 (no data count, nothing learned yet) it never fires and the form keeps the yokai's own end, as before 94320abf.
// TASK #142146 (live A/B 11-27 11:23, BR 995feb67, #142107): BEF02 plays 50E4 > 50E2 > 50F4 > 5014 > idle and every file link says '> 1', so
// each rebuilt map ends at idle. It lands 2 or 3 bursts (D: logs: 11 despawns at 2, 11 at 3): with the learned 2 the map from 50F4 proved
// the end at f83.2 and burst 3 came in 5014 at +2.969. One learned count cannot prove the end of a core whose complete forms differ.
// countAgreed = every complete count seen (idle edge, own despawn, tail up to the despawn) is the same (SdhCountAgreed). Without it a
// rebuilt map never proves the end inside the source action: the seal must change into a later mapped action (idle / the mapped next).
// Constant cores (78F80: C55 f68 -> despawn 0.7 s later, no hit) keep the 0 ms end; nothing per core.
static inline bool SdhRemapDone(bool shapeOk, const SdhResult& r, uint32_t act, float f, bool seenSrcAct, bool passedSrc, int bursts, int want,
                                bool countAgreed) {
    if (!shapeOk || r.chain <= 0 || r.loopHits || r.cut) return false;
    if (want <= 0 || bursts < want) return false;
    if (r.srcIdx >= 0) {
        if (!countAgreed && act == r.ids[r.srcIdx]) return false;  // variable count: past the source frame is no proof, the action must change
        if (!countAgreed && act == SDH_IDLE_ACT && seenSrcAct && bursts >= want) return true;  // changed into idle (map link may be a despawn)
        return SdhSealSourcesDone(shapeOk, r, act, f, seenSrcAct, bursts, want);
    }
    if (!passedSrc || act == 0xFFFFFFFF) return false;
    if (act == SDH_IDLE_ACT) return true;  // the seal changed into idle after its sources: the attack is over
    for (int i = countAgreed ? 0 : 1; i < r.chain; ++i) if (act == r.ids[i]) return true;  // variable: not the action the map was rebuilt from
    return false;
}

// TASK #142009 (sweep 141816 / live 141908, BR 9b5f673e: 1DCD1 learned 4, live 3; 16127 learned 10, live 9; every run learns the lower count
// at the idle edge / own despawn). [SealHits] is the LOWEST count of complete forms (idle edge / own despawn), but e21a9efb (TASK #139948)
// also RAISES it from the tail watch of a ghost-exited form (bursts up to the seal's despawn, counted after the exit while the seal runs on
// invisible at tail speed: the post-exit count b7e8d7e1 had ruled out as count poisoning). 16127 was 9 on 11-26 16:01 (before e21a9efb,
// 21:58) and 10 after it. So the two writers fight: a complete form lowers the count, the next early exit's tail raises it again, and the
// raised count is above what the attack lands: the 0 ms proof (live count >= wanted count) never holds and that form waits for the idle edge.
// Fix: complete forms also keep their own minimum ([SealHitsFull*], fullMin). A tail raise may not go above it; with no complete form seen
// yet (98AB: every use exits early, #139948) the raise stays as it was. Returns the value to write, 0 = no write.
static inline int SdhTailRaise(int had, int tail, int fullMin) {
    if (tail <= 0 || tail <= had) return 0;
    if (fullMin > 0 && tail > fullMin) tail = fullMin;
    return tail > had ? tail : 0;
}
// The complete-form minimum after one more complete form of 'bursts' (0 = no write).
static inline int SdhFullMinNote(int fullMin, int bursts) {
    if (bursts <= 0) return 0;
    return !fullMin || bursts < fullMin ? bursts : 0;
}

// TASK #142146: highest burst count of complete forms (idle edge, own despawn, tail watch up to the despawn); 0 = no write.
static inline int SdhFullMaxNote(int fullMax, int bursts) {
    if (bursts <= 0 || bursts > 32) return 0;
    return bursts > fullMax ? bursts : 0;
}
// Complete forms agree on one count: the lowest (low) and the highest (max) complete count are both known and equal, and the wanted count
// is that count. TASK #142162: a min with no max (an ini from before #142146: BEF02 min 2, no [SealHitsFullMax*]) is NOT agreed. max < low
// is two different counts: not agreed either.
// TASK #142184 (live A/B 11-27 1:00 pm, BR 267484b1): 'low' was [SealHitsFull*], written only by forms that end by themselves (idle edge /
// own despawn). With the exit on nearly every use is a ghost exit and only the tail watch (up to the seal's despawn) sees the complete count,
// and it wrote just the max: 78F80 / CA2E9 / 3E117 logged 'complete forms land 0..2' on every use and never got the 0 ms end back. So 'low'
// is now its own key ([SealHitsFullLow*]) fed by all three complete sources, like the max; [SealHitsFull*] keeps capping the tail raise.
// want == low: an agreed count above the wanted count (BEF02 landing 3 and 3 with [SealHits] 2) would still prove the end one burst early.
static inline bool SdhCountAgreed(int fullLow, int fullMax, int want) { return fullLow > 0 && fullMax == fullLow && want == fullLow; }

// ---------------------------------------------------------------------------------------------------------------------------------
// TASK #146322 (human #146279 "isn't it from game state, no learning needed"; RE notes/next-act-146322.md, offline on the v2.02 dump).
// The yokai of a soul core form (the seal) is AI-driven: what it plays next is NOT only the action row's finish link (+0xE0). The game
// keeps the next move on the action state ctrl = [[chr+0x3B0]+8]: a reserved transition at [ctrl+0x758] (ctrl+0xA8 bit 15 held, bit 30
// fire this tick), the current action's transition list (action+0x50 pointer array, first u16 +0x58, count u16 +0x5A; 0x80-byte records:
// u16[6] targets +0x00, s16 window start +0x0C, s16 window end +0x0E (0x7FFF = end of move only), u8 kind +0x19 (0 take now, 1 replace /
// end of move, 2 reserve, 3 overlay-dependent, 0xFF off), flags +0x48 (0x2000040 disabled), u8[6] weights +0x54), the common transition
// lists, an overlay action ([ctrl+0x2E8]) and a one-tick cache ([ctrl+0x348]). At the end of a move the order is: reservation, then the
// end-of-move search (kind 0 at the last frame, kind 1 with +0x0E 0x7FFF), then the finish link, then action 0.
// So the attack is over (live state, no hit count, nothing learned) when the seal is past the last hit source frame of the action it plays,
// nothing is reserved / cached / overlaid, and no transition that can still fire (a mid-move window not yet behind the action frame, an
// end-of-move pick, the finish link) leads to an action of the seal's file that can hit. Same rule for every core id.
enum { SDH_LT_MAX = 64, SDH_TR_MAX = 64, SDH_TR_TGT = 6, SDH_TR_END_OF_MOVE = 0x7FFF };
// per action of the seal's file: can it hit (damaging row, untimed row, hitting spawn), its last source frame, untimed rows, finish link
struct SdhLiveTab {
    int n = 0;
    uint16_t id[SDH_LT_MAX] = {}, srcEnd[SDH_LT_MAX] = {}, next[SDH_LT_MAX] = {};
    uint8_t hit[SDH_LT_MAX] = {}, untimed[SDH_LT_MAX] = {};
    // TASK #148301: end frame of the action's last timed hitbox row whatever its power / element (0 none). Live end only: a power-0,
    // element-0 row still opens an attack collider that registers hits (493B C54 rows f90 / f115 / f130 hit 1 / 8 / 11 times on 674e4bc5).
    uint16_t rowEnd[SDH_LT_MAX] = {};
};
static inline int SdhLtFind(const SdhLiveTab& t, uint32_t id) {
    for (int i = 0; i < t.n && i < SDH_LT_MAX; ++i) if (t.id[i] == id) return i;
    return -1;
}
static inline bool SdhLtIdle(uint32_t id) { return id == 0 || id == SDH_IDLE_ACT || id == 0x2; }  // 0 = the fallback action, 1/2 idle
// Can playing 'id' still let out a hit: the action hits, or its finish-link chain reaches one that does (8 steps). An id the file does
// not hold cannot be played by this character (the finish link of a cut chain names one; Yasha 5B402 C53 then played C54 from its list).
static inline bool SdhLtMayHit(const SdhLiveTab& t, uint32_t id) {
    for (int d = 0; d < SDH_MAXCHAIN; ++d) {
        if (id == 0xFFFF || id == 0xFFFFFFFF || SdhLtIdle(id)) return false;
        const int k = SdhLtFind(t, id);
        if (k < 0) return false;
        if (t.hit[k]) return true;
        if (t.next[k] == id) return false;
        id = t.next[k];
    }
    return true;  // a chain longer than the walk: not proven hit-free
}
// One transition record, decoded (glue reads them; bounds already resolved, -1 = invalid bounds: the game never window-checks it).
struct SdhTrans {
    uint16_t tgt[SDH_TR_TGT] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
    uint8_t w[SDH_TR_TGT] = {};
    int start = -1, end = -1;  // action frames; end SDH_TR_END_OF_MOVE = end-of-move only
    uint8_t kind = 0xFF;
    bool enabled = false, remap = false;  // remap: +0x2B != 0, the target is remapped through chr+0xB100 (not read: not proven)
};
struct SdhQueue {
    bool ok = false;
    uint32_t act = 0xFFFFFFFF;
    float frame = 0;  // ctrl+0x60, the action-local frame the windows are tested against
    bool held = false, fireNow = false;
    uint64_t resv = 0, overlay = 0, cache = 0;
    SdhTrans resvT;  // the reserved record when resv != 0
    int nt = 0; SdhTrans t[SDH_TR_MAX];
    bool listCut = false;  // more records than SDH_TR_MAX or an unreadable one: not proven
    uint16_t link = 0xFFFF;  // finish link of the live action's row
};
// A transition leads to a hit if any target with a weight (or the only target) may hit, or its target is remapped (unknown).
static inline bool SdhTransMayHit(const SdhLiveTab& t, const SdhTrans& r, uint32_t* hitTgt) {
    bool any = false;
    for (int i = 0; i < SDH_TR_TGT; ++i) any |= r.tgt[i] != 0xFFFF && r.w[i] > 0;
    for (int i = 0; i < SDH_TR_TGT; ++i) {
        if (r.tgt[i] == 0xFFFF || (any && !r.w[i])) continue;
        if (r.remap || SdhLtMayHit(t, r.tgt[i])) { if (hitTgt) *hitTgt = r.tgt[i]; return true; }
    }
    return false;
}
// 0 = the attack is over (from live state); otherwise the reason it is not (log text in why).
enum { SDH_LD_DONE = 0, SDH_LD_UNREAD, SDH_LD_NOTFILE, SDH_LD_UNTIMED, SDH_LD_BEFORE_SRC, SDH_LD_RESERVED, SDH_LD_BUSY, SDH_LD_WINDOW,
       SDH_LD_ENDPICK, SDH_LD_LINK, SDH_LD_LISTCUT };
static inline int SdhLiveDone(const SdhLiveTab& t, uint32_t act, float f, const SdhQueue& q, char* why, size_t cap) {
    if (why && cap) why[0] = 0;
    if (!q.ok || act == 0xFFFFFFFF || act == 0xFFFF) { if (why) snprintf(why, cap, "action state unreadable"); return SDH_LD_UNREAD; }
    // regression #146415: idle is done only with nothing in flight or reserved (a yokai can pass idle with its next attack queued)
    const bool idle = SdhLtIdle(act);
    const int k = idle ? -1 : SdhLtFind(t, act);
    if (!idle && k < 0) { if (why) snprintf(why, cap, "act %X not in the seal's file", act); return SDH_LD_NOTFILE; }
    if (!idle && t.hit[k]) {
        if (t.untimed[k]) { if (why) snprintf(why, cap, "act %X has an untimed hit row (only leaving it is proof)", act); return SDH_LD_UNTIMED; }
        if (!(f == f) || f < (float)t.srcEnd[k]) { if (why) snprintf(why, cap, "act %X f%.1f before its last source f%u", act, f, t.srcEnd[k]); return SDH_LD_BEFORE_SRC; }
    }
    if (!idle && t.rowEnd[k] && (!(f == f) || f < (float)t.rowEnd[k])) {  // TASK #148301: its own zero-power rows still open hitting colliders
        if (why) snprintf(why, cap, "act %X f%.1f before its last hitbox row f%u", act, f, t.rowEnd[k]); return SDH_LD_BEFORE_SRC;
    }
    if (q.overlay || q.cache || q.fireNow) {
        if (why) snprintf(why, cap, "transition in flight (overlay %d, cache %d, fire %d)", q.overlay != 0, q.cache != 0, q.fireNow); return SDH_LD_BUSY;
    }
    uint32_t tg = 0;
    if (q.held || q.resv) {
        if (!q.resv || SdhTransMayHit(t, q.resvT, &tg)) { if (why) snprintf(why, cap, "next move reserved (%X)", q.resv ? tg : 0xFFFF); return SDH_LD_RESERVED; }
    }
    if (idle) { if (why) snprintf(why, cap, "seal in idle act %X, nothing in flight or reserved", act); return SDH_LD_DONE; }
    if (q.listCut) { if (why) snprintf(why, cap, "transition list not fully read"); return SDH_LD_LISTCUT; }
    for (int i = 0; i < q.nt && i < SDH_TR_MAX; ++i) {
        const SdhTrans& r = q.t[i];
        if (!r.enabled || r.kind == 0xFF) continue;
        const bool endPick = r.end == SDH_TR_END_OF_MOVE;
        if (endPick) {
            if ((r.kind == 0 || r.kind == 1) && SdhTransMayHit(t, r, &tg)) { if (why) snprintf(why, cap, "end-of-move transition can pick %X", tg); return SDH_LD_ENDPICK; }
            continue;
        }
        if (r.start < 0 || r.end < 0) continue;  // invalid bounds: the game never window-checks it
        if (r.kind == 1) continue;  // mid-move kind 1 only replaces a reservation (none held here)
        if ((float)r.end + 1.f > q.frame && SdhTransMayHit(t, r, &tg)) {
            if (why) snprintf(why, cap, "kind %u window f%d..f%d not behind f%.1f, can play %X", r.kind, r.start, r.end, q.frame, tg); return SDH_LD_WINDOW;
        }
    }
    if (SdhLtMayHit(t, q.link != 0xFFFF ? q.link : t.next[k])) { if (why) snprintf(why, cap, "finish link %X can hit", q.link != 0xFFFF ? q.link : t.next[k]); return SDH_LD_LINK; }
    if (why) snprintf(why, cap, "act %X f%.1f past its sources, nothing queued", act, f);
    return SDH_LD_DONE;
}
// TASK #147060 (pc2 sweep #147060: 16 of 22 slow cores never got the live end, 'seal hit objects still open' until idle / despawn).
// The live census counts every pool object of the seal / a body part that is not an appearance or body collider, and the BR log never
// said WHAT those objects are (9B2ED: 4 objects, one per burst, stay in the pool 1.07 s until idle; B0A08 3; BEF02 up to 19). Diagnostic
// only, no rule reads it: one line per open hit object while the live end is blocked on it, with the fields the game's own contact
// handler 117A6D0 tests (notes/iframes.md 'Reject exits'): shape category mask [[obj]+0x10] (attack 0x440003F, damage 0x3FFFC0),
// obj+0xD4 / +0xD8, hit record H = [obj+0xB0] (attack id obj+0x1E8), row = [H] (the action file's 192-byte hitbox row: u16 +0x08
// start, +0x0A end, +0x0C length, +0x10 power, +0x12 element, +0x14 type, int8 +0x21 hit cap, u32 +0x48 flags), H+0xE4 hits done
// vs that cap, H+0x13C hit bits. The 'hint' only names which proven reject rule would apply; it is not a verdict.
struct SdhHitObjDiag {
    uint64_t obj = 0, raw8 = 0, own = 0, shape = 0, h = 0, row = 0;
    int slot = -1; bool chain = false, shapeOk = false, hOk = false, rowOk = false;
    uint32_t mask = 0, d4 = 0, d8 = 0, aid = 0xFFFFFFFFu, hits = 0, hbits = 0, r48 = 0;
    uint16_t start = 0xFFFF, end = 0xFFFF, len = 0, power = 0, elem = 0, type = 0xFFFF;
    int8_t cap = 0; float age = 0;
};
static inline const char* SdhHitObjHint(const SdhHitObjDiag& d) {
    if (d.shapeOk && !(d.mask & 0x440003Fu)) return "not an attack shape";
    if (!d.h) return "no hit record";
    if (!d.rowOk) return "row unreadable";
    if (!d.power && !d.elem) return "row deals no damage";
    if (d.cap > 0 && d.hOk && (int)d.hits >= (int)d.cap) return "hit cap reached";
    return "can still hit";
}
// TASK #147337 (pc2 #147336: body-only live end cut 493B 9 -> 2 bursts, BEF02 6 -> 1, 2B9A8 16 -> 4): the projectile / effect objects a
// seal fires ARE the rest of its attack (493B: act C54 has no hit row of its own, its hits 3-9 come from the 7-8 fired objects of C53,
// row power 12). A fired object blocks the live end while the game's own contact rules can still apply its row: attack shape, a hit
// record, a row that deals damage or element, hit cap not reached (the same reject rules SdhHitObjHint names; an unreadable row blocks). Only a fired object with
// no hit left lives on after the form like a thrown helper.
static inline bool SdhHitObjCanHit(const SdhHitObjDiag& d) {
    if (d.shapeOk && !(d.mask & 0x440003Fu)) return false;
    if (!d.h) return false;
    if (!d.rowOk) return true;  // unread is not proof of 'no hit left'
    if (!d.power && !d.elem) return false;
    if (d.cap > 0 && d.hOk && (int)d.hits >= (int)d.cap) return false;
    return true;
}
static inline int SdhHitObjLine(const SdhHitObjDiag& d, char* out, size_t cap) {
    if (!out || !cap) return 0;
    char sh[48], ro[160], hc[48];
    if (d.shapeOk) snprintf(sh, sizeof sh, "mask %X", d.mask); else snprintf(sh, sizeof sh, "mask ?");
    if (d.rowOk) snprintf(ro, sizeof ro, "row %llX f%u..f%u len %u power %u elem %u type %X cap %d flags %X", (unsigned long long)d.row, d.start, d.end,
                          d.len, d.power, d.elem, d.type, (int)d.cap, d.r48);
    else snprintf(ro, sizeof ro, "row %llX unreadable", (unsigned long long)d.row);
    if (d.hOk) snprintf(hc, sizeof hc, "hits %u bits %X", d.hits, d.hbits); else snprintf(hc, sizeof hc, "hits ?");
    return snprintf(out, cap, "obj %llX slot %d owner %llX%s -> %llX, age %.3f s, %s d4 %X d8 %X, H %llX aid %X %s, %s [%s]",
                    (unsigned long long)d.obj, d.slot, (unsigned long long)d.raw8, d.chain ? " (projectile/effect chain)" : "",
                    (unsigned long long)d.own, (double)d.age, sh, d.d4, d.d8, (unsigned long long)d.h, d.aid, hc, ro, SdhHitObjHint(d));
}
