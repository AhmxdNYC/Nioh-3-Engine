// second_press.h - the second press of a transformation core ([SecondPress], default OFF). Pure rules, no game access.
// Glue: forms_second_press.inc. Tests: tests/second_press_test.cpp; every core of the game: tests/second_press_report.cpp.
// Before the last hit of the yokai's own attack the same soul core button may be pressed once more:
//   Samurai: the wind-up of that hit is held a moment longer (a smooth slow-down), then it lands much harder (health and Ki).
//   Ninja:   the player is out at once, the yokai lands the hit alone and leaves.
// No press: nothing changes. Nothing is per core: the hits are the ones the turn back after the last hit already uses
// (seal_data_hits.h: hitbox rows and spawned objects that may hit).
#pragma once
#include <math.h>
#include "seal_data_hits.h"

namespace sp {
enum { MAXTGT = 48, MAXWIN = 24, MAXCHAIN = 8, MAXHIT = 96 };

struct Act {  // one action of the yokai's file
    uint16_t id = 0xFFFF, next = 0xFFFF, motion = 0xFFFF;
    int ec = -1;                            // row +0xEC: the move's own end frame, -1 = the clip's end
    uint16_t tgt[MAXTGT] = {}; int nt = 0;  // targets of its enabled transitions, in the file's order (itself left out)
    uint16_t ws[MAXWIN] = {}, we[MAXWIN] = {}; int nw = 0;  // its hits: merged damaging windows, and spawns that may hit (one frame)
    bool thrown = false, untimed = false;   // the last source is a spawned object; it has rows only another object fires
};
static inline bool IdleId(uint32_t id) { return id == 0 || id == 1 || id == 2 || id == 0xC52 || id >= 0xFFFF; }
static inline int Find(const Act* a, int n, uint32_t id) { for (int i = 0; i < n; ++i) if (a[i].id == id) return i; return -1; }
static inline void AddWin(Act& o, int s, int e) {  // sorted, overlapping or touching ones merge (SdhActionBursts)
    if (o.nw >= MAXWIN) { if (e > o.we[MAXWIN - 1]) o.we[MAXWIN - 1] = (uint16_t)e; return; }
    int i = o.nw++; while (i > 0 && o.ws[i - 1] > s) { o.ws[i] = o.ws[i - 1]; o.we[i] = o.we[i - 1]; --i; }
    o.ws[i] = (uint16_t)s; o.we[i] = (uint16_t)e;
    int w = 0;
    for (int k = 1; k < o.nw; ++k) {
        if (o.ws[k] <= o.we[w] + 1) { if (o.we[k] > o.we[w]) o.we[w] = o.we[k]; }
        else { ++w; o.ws[w] = o.ws[k]; o.we[w] = o.we[k]; }
    }
    o.nw = w + 1;
}
// row = the 336-byte action row, tr = its transition records (128 bytes each). evHits of a must be marked (SdhMarkSpawnHits).
static inline void Fill(Act& o, const uint8_t* row, const uint8_t* const* tr, int ntr, const SdhAction& a, const uint16_t* amb, int namb) {
    o = Act{}; o.id = a.id; o.next = a.next; o.motion = SdhU16(row, 0x20); o.ec = (int16_t)SdhU16(row, 0xEC);
    for (int i = 0; i < ntr; ++i) {
        const uint8_t* t = tr[i]; uint32_t fl; memcpy(&fl, t + 0x48, 4);
        if (t[0x19] == 0xFF || (fl & 0x2000040u)) continue;
        for (int k = 0; k < SDH_TR_TGT; ++k) {
            const uint16_t g = SdhU16(t, 2 * k);
            if (g == 0xFFFF || g == a.id || o.nt >= MAXTGT) continue;
            bool had = false; for (int q = 0; q < o.nt; ++q) had |= o.tgt[q] == g;
            if (!had) o.tgt[o.nt++] = g;
        }
    }
    if (a.id == SDH_IDLE_ACT) return;
    int lastRow = -1, lastEv = -1;
    for (int i = 0; i < a.nhb; ++i) {
        const uint8_t* r = SdhRow(a, i); const uint16_t s = SdhRowStart(r);
        if (!SdhRowDamages(r)) continue;
        if (s >= 0x7FFF) { o.untimed = true; continue; }  // no frame of its own, or one no clip reaches
        const uint16_t e = SdhRowEnd(r, s); AddWin(o, s, e >= 0x7FFF ? s : e); if (s > lastRow) lastRow = s;
    }
    for (int k = 0; k < SDH_EVENTS; ++k) {
        const uint16_t e = a.ev[k];
        if (e < 20000 || e == 0xFFFF || a.evFrame[k] >= 0x7FFF || !a.evHits[k]) continue;
        bool am = false; for (int q = 0; q < namb; ++q) am |= amb[q] == e;
        if (am) continue;
        AddWin(o, a.evFrame[k], a.evFrame[k]); if ((int)a.evFrame[k] > lastEv) lastEv = a.evFrame[k];
    }
    o.thrown = lastEv > lastRow;
}

// The string an attack plays: its first enabled transition that goes on, else its finish link; ends at idle, at a repeat or outside the file.
struct Chain { int n = 0, idx[MAXCHAIN] = {}; int hits = 0; };
static inline void AddPiece(Chain& c, const Act* a, int idx) { if (c.n < MAXCHAIN) { c.idx[c.n++] = idx; c.hits += a[idx].nw; } }
static inline Chain Walk(const Act* a, int n, uint32_t id) {
    Chain c; int cur = Find(a, n, id);
    while (cur >= 0 && c.n < MAXCHAIN) {
        AddPiece(c, a, cur);
        const Act& x = a[cur];
        auto ok = [&](uint32_t g) { if (IdleId(g)) return -1; const int k = Find(a, n, g); for (int q = 0; q < c.n; ++q) if (c.idx[q] == k) return -1; return k; };
        int go = -1;
        for (int t = 0; t < x.nt && go < 0; ++t) go = ok(x.tgt[t]);
        if (go < 0) go = ok(x.next);
        cur = go;
    }
    return c;
}
// The yokai plays an action the walk did not expect (a string can branch): keep the pieces up to the last one seen, then walk on from here.
static inline Chain Rejoin(const Act* a, int n, const Chain& old, int lastAt, uint32_t id) {
    const Chain tail = Walk(a, n, id);
    if (!tail.n) return old;
    Chain c;
    for (int i = 0; i <= lastAt && i < old.n && c.n < MAXCHAIN - 1; ++i) if (a[old.idx[i]].id != id) AddPiece(c, a, old.idx[i]);
    for (int i = 0; i < tail.n; ++i) AddPiece(c, a, tail.idx[i]);
    return c;
}
static inline int At(const Act* a, const Chain& c, uint32_t id) { for (int i = 0; i < c.n; ++i) if (a[c.idx[i]].id == id) return i; return -1; }
// least length of a piece in frames (the clips' own lengths are not in the file)
static inline float PieceFrames(const Act& x) { const int f = x.nw ? x.we[x.nw - 1] : 0; return (float)(x.ec > f ? x.ec : f); }

struct Cfg {
    bool on = false, glow = true;
    int minOpenMs = 250;     // not earlier than this after the attack began
    int closeMs = 150;       // closes this long before the last hit
    int roomMs = 500;        // less than this between the hit before and the last one = it opens one hit earlier
    int wantMs = 350;        // the window is at least this long, the wind-up is slowed for it ...
    int minPct = 40;         // ... but never below this % of the speed
    int holdMs = 350;        // Samurai: the last hit comes this much later
    int damagePct = 200;     // Samurai: the last hit, health and Ki
    int streamMs = 500, streamGapMs = 250;  // hits closer than the gap over at least this long = one stream
    int nearMs = 700;        // Samurai: the holding back begins this long before the hit, however early the press was
    int aloneMs = 8000;      // Ninja: longest time the yokai goes on alone
};
enum Case { SEVERAL = 0, ONE, SHORT, STREAM, UNKNOWN };
static inline const char* CaseName(int c) {
    static const char* const k[] = {"several hits", "one hit", "too short, slowed", "stream", "not proven"};
    return c >= 0 && c <= UNKNOWN ? k[c] : "?";
}
// Where the window lies. Frames count from the start of the string (open, aim) and inside the piece of the last hit (aimF).
struct Plan {
    int kase = UNKNOWN, hits = 0, piece = -1;
    float open = 0, aim = 0, aimF = 0, off[MAXCHAIN] = {};
    float slow = 1;          // speed between opening and hit without a press (1 = untouched)
    int windowMs = 0;        // what the player gets
    bool exact[MAXCHAIN] = {};  // the length of that piece is known, not only its last hit
    // Frames from here to the last hit; < 0 = past it, 1e9 = not known yet (an earlier piece of unknown length).
    float Left(int at, float f) const {
        if (piece < 0 || at < 0) return 1e9f;
        if (at == piece) return aimF - f;
        if (at > piece) return -1.f;
        return at == piece - 1 && exact[at] ? off[piece] - off[at] - f + aimF : 1e9f;
    }
};
// fps = clip frames per second of the attack at its own speed; clip = per piece the last frame of its clip, read while it plays (0 or no
// list = unknown: the piece then counts up to its last hit).
static inline Plan MakePlan(const Act* a, const Chain& c, const Cfg& g, float fps, const float* clip = nullptr) {
    Plan p; if (!c.n || fps < 1.f) return p;
    float s[MAXHIT], e[MAXHIT], off = 0; int pc[MAXHIT], n = 0;
    for (int i = 0; i < c.n; ++i) {
        const Act& x = a[c.idx[i]]; p.off[i] = off;
        for (int k = 0; k < x.nw && n < MAXHIT; ++k) { s[n] = off + x.ws[k]; e[n] = off + x.we[k]; pc[n++] = i; }
        float len = PieceFrames(x); p.exact[i] = x.ec > 0;
        if (x.ec <= 0 && clip && clip[i] > 0) { p.exact[i] = true; if (clip[i] > len) len = clip[i]; }
        off += len;
    }
    p.hits = n;
    const auto ms = [&](float f) { return f * 1000.f / fps; };
    const float early = (float)g.minOpenMs * fps / 1000.f;
    if (!n) {  // no hit in the data: before the last third of the clip, once its length is known
        const float clipEnd = clip && clip[c.n - 1] > 0 ? clip[c.n - 1] : a[c.idx[c.n - 1]].ec > 0 ? (float)a[c.idx[c.n - 1]].ec : 0.f;
        if (clipEnd <= 0) return p;
        p.piece = c.n - 1; p.aimF = clipEnd * 2.f / 3.f; p.aim = p.off[p.piece] + p.aimF; p.open = p.aim - (float)(g.wantMs + g.closeMs) * fps / 1000.f;
    } else {
        int i0 = n - 1; while (i0 > 0 && ms(s[i0] - e[i0 - 1]) < (float)g.streamGapMs) --i0;
        float last = s[n - 1]; for (int i = 0; i < n; ++i) if (e[i] > last) last = e[i];
        const bool stream = ms(last - s[i0]) >= (float)g.streamMs && (n - i0 >= 3 || ms(e[n - 1] - s[n - 1]) >= (float)g.streamMs);
        if (stream) {
            p.kase = STREAM; p.aim = s[i0] + (last - s[i0]) * 2.f / 3.f; p.piece = pc[n - 1];
            for (int i = 0; i < c.n; ++i) if (p.off[i] <= p.aim) p.piece = i;
            while (p.piece > 0 && !a[c.idx[p.piece]].nw) --p.piece;
            p.open = p.aim - (float)(g.roomMs + g.closeMs) * fps / 1000.f;
        } else {
            p.kase = n > 1 ? SEVERAL : ONE; p.aim = s[n - 1]; p.piece = pc[n - 1];
            p.open = n > 1 ? e[n - 2] : 0.f;
            if (n > 1 && ms(p.aim - p.open) < (float)g.roomMs) p.open = n > 2 ? e[n - 3] : 0.f;
        }
        p.aimF = p.aim - p.off[p.piece];
    }
    const float need = (float)(g.wantMs + g.closeMs);
    if (p.open < early) p.open = early;
    if (ms(p.aim - p.open) < need) { p.open = p.aim - need * fps / 1000.f; if (p.open < 0) p.open = 0; }
    // still not enough (the hit comes early in the attack): the way to the hit is slowed
    const float have = ms(p.aim - p.open);
    if (have < need - 1.f) { p.slow = have / need; if (p.slow < (float)g.minPct / 100.f) p.slow = (float)g.minPct / 100.f; if (p.kase != UNKNOWN) p.kase = SHORT; }
    p.windowMs = (int)(have / p.slow) - g.closeMs; if (p.windowMs < 0) p.windowMs = 0;
    return p;
}

struct Window {
    bool open = false, closed = false;
    // Every tick. at = piece of the string it plays, f = its frame, rate = speed now (1 = its own). 1 = opens now, -1 = closes now, else 0.
    int Tick(const Plan& p, int at, float f, float fps, float rate, const Cfg& g) {
        if (closed || p.piece < 0 || at < 0) return 0;
        const float l = p.Left(at, f), left = l >= 1e8f ? 1e9f : l * 1000.f / (fps * (rate > 0.1f ? rate : 0.1f));
        if (left <= (float)g.closeMs) { closed = true; const bool was = open; open = false; return was ? -1 : 0; }
        if (open || p.off[at] + f < p.open) return 0;
        open = true; return 1;
    }
};
// The held wind-up: the speed (1 = its own) that makes the hit come holdMs later, eased in, never a stop.
struct Hold {
    float rate = 1, spent = 0;
    float Tick(float dt, float leftSec, float holdSec) {  // leftSec = time to the hit at its own speed
        if (leftSec <= 0) return rate = 1;
        const float more = holdSec - spent; float want = more > 0 ? leftSec / (leftSec + more) : 1.f;
        if (want < 0.3f) want = 0.3f;
        rate += (want - rate) * (dt >= 0.06f ? 1.f : dt / 0.06f); spent += dt * (1 - rate);
        return rate;
    }
};
enum Press { NONE = 0, SAMURAI, NINJA };
// style: 0 Samurai, 1 Ninja, else unknown (= Samurai, the one that keeps the player where he is). One press per use.
static inline int OnPress(int had, bool open, int style) { return had != NONE || !open ? NONE : style == 1 ? NINJA : SAMURAI; }
// The light around the yokai: how strong (1 = the open window, 0 = none). openT, pressT, hitT = seconds since then, < 0 = has not happened;
// leftSec = time to the last hit. It comes up fast with the window, gets stronger up to the last hit after a Samurai press, bursts, is gone.
enum { BURST_MS = 300 };
static inline float Glow(bool open, int press, float openT, float pressT, float hitT, float leftSec) {
    if (press == NINJA) return 0;
    if (hitT >= 0) { const float k = 1.f - hitT * 1000.f / BURST_MS; return press == SAMURAI && k > 0 ? 5.f * k : 0.f; }
    if (press == SAMURAI) { if (pressT < 0) pressT = 0; if (leftSec < 0) leftSec = 0; const float all = pressT + leftSec; return 1.f + 2.f * (all > 0.01f ? pressT / all : 1.f); }
    if (!open || openT < 0) return 0;
    return openT < 0.08f ? 0.2f + 0.8f * openT / 0.08f : 1.f;
}
// "FF8A1E" -> 0..1 each; anything else = def
static inline void Rgb(const char* s, unsigned def, float* v) {
    unsigned c = 0; int n = 0;
    for (; s && s[n] && n < 7; ++n) { const char h = s[n]; const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1; if (d < 0) { n = 99; break; } c = c << 4 | (unsigned)d; }
    if (n != 6) c = def;
    for (int i = 0; i < 3; ++i) v[i] = (float)(c >> (16 - 8 * i) & 255) / 255.f;
}

// ---- where the player comes out ----
struct P3 { float x, y, z; };
// Spots around the yokai, best first: the farthest from the nearest enemy. k = 0..7, r = distance from the yokai.
static inline P3 Spot(const P3& body, const P3* enemy, int k, float r) {
    const float base = enemy ? atan2f(body.z - enemy->z, body.x - enemy->x) : 0.f;
    static const int turn[8] = {0, 1, -1, 2, -2, 3, -3, 4};
    const float an = base + (float)turn[k & 7] * 0.7853982f;
    return P3{body.x + cosf(an) * r, body.y, body.z + sinf(an) * r};
}
static inline float Flat(const P3& a, const P3& b) { const float x = a.x - b.x, z = a.z - b.z; return sqrtf(x * x + z * z); }
}  // namespace sp
