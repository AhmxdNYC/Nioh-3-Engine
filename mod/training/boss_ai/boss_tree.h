// TASK #154225 (human #154204, boss logic part A): make a boss behaviour tree EDITABLE. [BossTree] in Nioh3Training.ini, default off.
// Static, Nioh3.dump.exe v2.02 (notes/boss-ai-ktbt.md section 9):
//   Every KTBT tree goes through ONE parser, 0x257F68(mgr, stream): the character '<name>_purpose' trees (Str_s_purpose 0x71F1B0 ->
//   0x71CF74 -> TB1G loader 0x71D0C0, entry 1 of the character AI container, memory stream) and the 228 linked sub-tree files (resource
//   loader 0x2531CD0 -> 0x71CF74 mode 1 -> parser). The parser uses only two slots of its stream: vt+0x20 read(self, buf, off, n) -> count
//   and vt+0x10 skip(self, n). First read = the 16-byte head 'KTBT', u32 version, u32 tree hash, u32 0; then u32 node count and the nodes
//   (flags, kind, [name], [name2], parent, cap, n, n values, [len + string], [m + m values]); the tree cache is keyed by the hash.
// The hook (parser detour) reads the 16-byte head itself to learn the hash, then:
//   - hash not in [BossTree] Edit: the native parser gets a prefix stream (our 16 bytes, then every read/skip passes to the game stream):
//     same bytes, same order, so the result is the stock tree. With Log = 1 it also counts the CRC32 of the payload for the log line.
//   - hash in Edit: the whole original payload is read (same field walk as the native parser, so the game stream ends where the native
//     parse would leave it, which the TB1G section loop of 0x71D0C0 needs), its CRC32 is compared with the base CRC of the edit. Match ->
//     the native parser reads the edited payload (Nioh3Training_tree_<HASH>.tb1g, checked at startup: KTBT walk complete, same hash).
//     Mismatch or short read -> the native parser reads exactly the bytes that came from the game (stock tree), one log line. Fail closed.
//   Log = 1 also hooks Str_s_purpose 0x71F1B0(mgr, agent, chr) to tag the purpose tree with its character: one live read gives chr -> tree.
// Pure part (CRC, streams, walk, ini parse, trampolines) is unit tested in tests/boss_tree_test.c; the game glue is BtInstall below.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../../shared/pattern_skip.h"  /* #163749: PSkip_Off on a pattern miss (also when a test includes this header alone) */

#define BT_MAX_EDITS 8
#define BT_MAX_PAYLOAD (16u << 20)
#define BT_MAX_NODES 0x100000u

static uint32_t BtCrc32(uint32_t crc, const uint8_t* p, size_t n) {  // zlib crc32 (python zlib.crc32)
    crc = ~crc;
    while (n--) { crc ^= *p++; for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u))); }
    return ~crc;
}
static uint32_t BtRd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

// ---- game stream ABI (only the two slots the parser uses) ----
typedef size_t (*BtReadFn)(void* self, void* buf, size_t off, size_t n);
typedef size_t (*BtSkipFn)(void* self, size_t n);
static size_t BtSRead(void* s, void* buf, size_t off, size_t n) { return ((BtReadFn)(*(void* const* const*)s)[4])(s, buf, off, n); }
static size_t BtSSkip(void* s, size_t n) { return ((BtSkipFn)(*(void* const* const*)s)[2])(s, n); }
static volatile long g_bt_badslot;  // a slot the parser was never seen to use: counted, returns 0
static size_t BtBadSlot(void* self) { (void)self; ++g_bt_badslot; return 0; }

// Memory stream: data[0..size), pos (same semantics as the game's memory stream 0x2588E4 / 0x258C2C).
typedef struct { void* const* vt; const uint8_t* data; size_t size, pos; } BtMem;
static size_t BtMemRead(void* self, void* buf, size_t off, size_t n) {
    BtMem* m = (BtMem*)self; size_t k = m->size - m->pos; if (n < k) k = n;
    if (k) memcpy((uint8_t*)buf + off, m->data + m->pos, k);
    m->pos += k; return k;
}
static size_t BtMemSkip(void* self, size_t n) { BtMem* m = (BtMem*)self; size_t k = m->size - m->pos; if (n < k) k = n; m->pos += k; return k; }
static void* const g_bt_mem_vt[12] = {(void*)BtBadSlot, (void*)BtBadSlot, (void*)BtMemSkip, (void*)BtBadSlot, (void*)BtMemRead, (void*)BtBadSlot,
                                      (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot};
static void BtMemInit(BtMem* m, const uint8_t* p, size_t n) { m->vt = g_bt_mem_vt; m->data = p; m->size = n; m->pos = 0; }

// Prefix stream: serves head[0..hn) first, then passes every read / skip to the inner game stream. Counts CRC32 + bytes of what it served
// and keeps bytes 16..19 (the node count) for the log.
typedef struct { void* const* vt; void* inner; uint8_t head[16]; size_t hn, hpos; uint32_t crc; uint64_t served, skipped; uint8_t cnt[4]; } BtPre;
static void BtPreNote(BtPre* p, const uint8_t* b, size_t k) {
    for (size_t i = 0; i < k; ++i) { const uint64_t at = p->served + i; if (at >= 16 && at < 20) p->cnt[at - 16] = b[i]; }
    p->crc = BtCrc32(p->crc, b, k); p->served += k;
}
static size_t BtPreRead(void* self, void* buf, size_t off, size_t n) {
    BtPre* p = (BtPre*)self; size_t got = 0;
    if (p->hpos < p->hn) {
        size_t k = p->hn - p->hpos; if (n < k) k = n;
        memcpy((uint8_t*)buf + off, p->head + p->hpos, k); p->hpos += k; got = k;
        BtPreNote(p, (const uint8_t*)buf + off, k);
        if (got == n || p->hn < 16) return got;  // a short head means the game stream already ended: same short read as native
    }
    const size_t k = BtSRead(p->inner, buf, off + got, n - got);
    BtPreNote(p, (const uint8_t*)buf + off + got, k);
    return got + k;
}
static size_t BtPreSkip(void* self, size_t n) {
    BtPre* p = (BtPre*)self; size_t got = 0;
    if (p->hpos < p->hn) { size_t k = p->hn - p->hpos; if (n < k) k = n; p->hpos += k; got = k; p->served += k; if (got == n) return got; }
    const size_t k = BtSSkip(p->inner, n - got); p->skipped += k; return got + k;
}
static void* const g_bt_pre_vt[12] = {(void*)BtBadSlot, (void*)BtBadSlot, (void*)BtPreSkip, (void*)BtBadSlot, (void*)BtPreRead, (void*)BtBadSlot,
                                      (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot, (void*)BtBadSlot};
static void BtPreInit(BtPre* p, void* inner, const uint8_t* head, size_t hn) {
    memset(p, 0, sizeof *p); p->vt = g_bt_pre_vt; p->inner = inner; if (hn > 16) hn = 16; memcpy(p->head, head, hn); p->hn = hn;
}

// Growable byte buffer + the KTBT walk (same reads as the parser 0x257F68, in the same order and sizes per field group).
typedef struct { uint8_t* p; size_t n, cap; int oom; } BtBuf;
static int BtBufReserve(BtBuf* b, size_t add) {
    if (b->n + add <= b->cap) return 1;
    if (b->n + add > BT_MAX_PAYLOAD) { b->oom = 1; return 0; }
    size_t c = b->cap ? b->cap : 4096; while (c < b->n + add) c *= 2;
    uint8_t* q = (uint8_t*)realloc(b->p, c); if (!q) { b->oom = 1; return 0; }
    b->p = q; b->cap = c; return 1;
}
static int BtBufPut(BtBuf* b, const void* src, size_t n) { if (!BtBufReserve(b, n)) return 0; memcpy(b->p + b->n, src, n); b->n += n; return 1; }
static int BtBufRead(void* s, BtBuf* b, size_t n) {  // 1 = got all n bytes
    if (!n) return 1;
    if (!BtBufReserve(b, n)) return 0;
    const size_t k = BtSRead(s, b->p, b->n, n); b->n += k; return k == n;
}
static uint32_t BtBufU32(const BtBuf* b, size_t at) { return BtRd32(b->p + at); }
// b holds the 16-byte head already. Reads the rest of the tree from s into b. Returns the node count when the tree is complete, -1 when
// the stream ended early or a field is outside what the native parser accepts (debug string > 255, extra array > 128: the native parse
// fails there too, after the same bytes).
static long BtWalkRest(void* s, BtBuf* b) {
    if (b->n < 16 || memcmp(b->p, "KTBT", 4)) return -1;
    if (!BtBufRead(s, b, 4)) return -1;
    const uint32_t cnt = BtBufU32(b, 16);
    if (cnt > BT_MAX_NODES) return -1;
    for (uint32_t i = 0; i < cnt; ++i) {
        if (!BtBufRead(s, b, 4) || !BtBufRead(s, b, 4)) return -1;  // flags, kind
        const uint32_t fl = BtBufU32(b, b->n - 8);
        if ((fl & 4) && !BtBufRead(s, b, 4)) return -1;
        if ((fl & 0x10) && !BtBufRead(s, b, 4)) return -1;
        if (!BtBufRead(s, b, 4) || !BtBufRead(s, b, 4) || !BtBufRead(s, b, 4)) return -1;  // parent, cap, n
        const uint32_t n = BtBufU32(b, b->n - 4);
        if (n > BT_MAX_NODES || !BtBufRead(s, b, (size_t)n * 4)) return -1;
        if (fl & 2) {
            if (!BtBufRead(s, b, 4)) return -1;
            const uint32_t L = BtBufU32(b, b->n - 4);
            if (L > 0xFF || !BtBufRead(s, b, L)) return -1;
        }
        if (fl & 8) {
            if (!BtBufRead(s, b, 4)) return -1;
            const uint32_t m = BtBufU32(b, b->n - 4);
            if (!BtBufRead(s, b, (size_t)(m > 0x80 ? 0x80 : m) * 4) || m > 0x80) return -1;
        }
    }
    return (long)cnt;
}
// A TB1G file (or a bare KTBT payload) -> the payload span. Returns the node count, -1 if the walk does not complete inside the file.
static long BtPayloadOf(const uint8_t* f, size_t n, size_t* at, size_t* len, uint32_t* hash) {
    size_t k = 0;
    while (k + 4 <= n && memcmp(f + k, "KTBT", 4)) ++k;
    if (k + 16 > n) return -1;
    BtMem m; BtMemInit(&m, f + k, n - k);
    BtBuf b = {0};
    long r = -1;
    if (BtBufRead(&m, &b, 16)) r = BtWalkRest(&m, &b);
    if (r >= 0) { *at = k; *len = b.n; *hash = BtRd32(f + k + 8); }
    free(b.p);
    return r;
}
// "HASH:BASECRC[, HASH:BASECRC ...]" (hex, optional 0x). Returns how many pairs were read; -1 on a malformed item (nothing applied).
static int BtParseEdits(const char* s, uint32_t* hash, uint32_t* crc, int cap) {
    int n = 0;
    if (!s) return 0;
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == ',' || *s == ';' || *s == '\r' || *s == '\n') ++s;
        if (!*s) break;
        char* e; const unsigned long h = strtoul(s, &e, 16);
        if (e == s || *e != ':') return -1;
        s = e + 1; const unsigned long c = strtoul(s, &e, 16);
        if (e == s || (*e && *e != ' ' && *e != '\t' && *e != ',' && *e != ';' && *e != '\r' && *e != '\n')) return -1;
        if (n >= cap) return -1;
        hash[n] = (uint32_t)h; crc[n] = (uint32_t)c; ++n; s = e;
    }
    return n;
}

// One loaded edit: tree hash, CRC32 of the stock payload it was made from, the edited payload.
typedef struct { uint32_t hash, base_crc, crc; uint8_t* payload; size_t len; long nodes; } BtEdit;
static const BtEdit* BtFindEdit(const BtEdit* t, int n, uint32_t hash) {
    for (int i = 0; i < n; ++i) if (t[i].hash == hash) return &t[i];
    return 0;
}

// What one parser call did (for the log and the tests).
enum { BT_STOCK = 0, BT_EDITED = 1, BT_BASE_MISMATCH = 2, BT_SHORT = 3 };
typedef void* (*BtParseFn)(void* mgr, void* stream);
// The detour body, independent of globals: orig = the native parser (trampoline), edits = the loaded table.
// *crc / *nodes / *outcome describe the tree for the log (crc over the bytes the parser saw from the game stream).
static void* BtParseWith(BtParseFn orig, void* mgr, void* stream, const BtEdit* edits, int nedits,
                         uint32_t* hash, uint32_t* crc, long* nodes, int* outcome) {
    *hash = 0; *crc = 0; *nodes = -1; *outcome = BT_STOCK;
    if (!stream) return orig(mgr, stream);
    uint8_t head[16]; memset(head, 0, sizeof head);
    const size_t hn = BtSRead(stream, head, 0, 16);  // the parser's own first read
    const int magic = hn == 16 && !memcmp(head, "KTBT", 4);
    if (magic) *hash = BtRd32(head + 8);
    const BtEdit* e = magic ? BtFindEdit(edits, nedits, *hash) : 0;
    if (!e) {
        BtPre p; BtPreInit(&p, stream, head, hn);
        void* r = orig(mgr, &p);
        *crc = p.crc; *nodes = p.served >= 20 ? (long)BtRd32(p.cnt) : -1;
        return r;
    }
    BtBuf b = {0};
    BtBufPut(&b, head, 16);
    const long cnt = b.oom ? -1 : BtWalkRest(stream, &b);
    *crc = b.p ? BtCrc32(0, b.p, b.n) : 0; *nodes = cnt;
    BtMem m;
    if (cnt >= 0 && *crc == e->base_crc) { BtMemInit(&m, e->payload, e->len); *outcome = BT_EDITED; }
    else { BtMemInit(&m, b.p ? b.p : head, b.p ? b.n : hn); *outcome = cnt < 0 ? BT_SHORT : BT_BASE_MISMATCH; }
    void* r = orig(mgr, &m);
    free(b.p);
    return r;
}

// ---- trampolines (v2.02 bytes; both copied verbatim, no relative operand except the 71F1B0 je, which is rebuilt) ----
// 257F68: mov [rsp+18],rbx (5); push rbp; push rsi; push rdi (3); push r12 (2); push r13 (2) = 12 bytes, then push r14 at +12.
static const uint8_t kBtParsePro[12] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55};
// 71F1B0: test rdx,rdx (3); je rel32 -> 71FAD6 (6); mov rax,rsp (3) = 12 bytes, then mov [rax+20],rbx at +12.
static const uint8_t kBtPurposePro[12] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x1D, 0x09, 0x00, 0x00, 0x48, 0x8B, 0xC4};
#define BT_PURPOSE_RET 0x926  // je target 71FAD6 - 71F1B0
#define BT_TR_SIZE 64
static int BtParseTramp(uint8_t* tr, uint64_t site) {
    uint8_t* p = tr;
    memcpy(p, kBtParsePro, 12); p += 12;
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + 12}, 8); p += 8;  // jmp [rip] -> site+12
    return (int)(p - tr);
}
static int BtPurposeTramp(uint8_t* tr, uint64_t site) {
    uint8_t* p = tr;
    *p++ = 0x48; *p++ = 0x85; *p++ = 0xD2;                                // test rdx, rdx
    *p++ = 0x0F; *p++ = 0x84; uint8_t* je = p; p += 4;                    // je rel32 -> stub
    *p++ = 0x48; *p++ = 0x8B; *p++ = 0xC4;                                // mov rax, rsp
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + 12}, 8); p += 8;  // jmp [rip] -> site+12
    const int32_t rel = (int32_t)(p - (je + 4)); memcpy(je, &rel, 4);
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + BT_PURPOSE_RET}, 8); p += 8;  // -> native early ret
    return (int)(p - tr);
}
// 12-byte entry patch: mov rax, imm64; jmp rax.
static void BtEntryPatch(uint8_t* out, uint64_t to) { out[0] = 0x48; out[1] = 0xB8; memcpy(out + 2, &to, 8); out[10] = 0xFF; out[11] = 0xE0; }

#ifndef BT_NO_GAME
typedef void (*BtPurposeFn)(void* mgr, void* agent, uint32_t chr);
static BtParseFn g_bt_orig;
static BtPurposeFn g_bt_porig;
static BtEdit g_bt_edits[BT_MAX_EDITS]; static int g_bt_nedits;
static int g_bt_log, g_bt_state, g_bt_pstate;
static DWORD g_bt_tls = TLS_OUT_OF_INDEXES;
typedef struct { uint32_t chr; void* agent; uint32_t hash; int parsed; } BtCtx;
static SRWLOCK g_bt_seen_lock = SRWLOCK_INIT;
static uint32_t g_bt_seen[1024]; static int g_bt_nseen;
static volatile LONG g_bt_calls, g_bt_logs;
// Log = 1: tree object -> hash for every parse that returned a tree, so the per-boss line can name the trees an agent holds.
static SRWLOCK g_bt_map_lock = SRWLOCK_INIT;
static struct { uint64_t obj; uint32_t hash; } g_bt_map[2048]; static int g_bt_nmap;
static void BtMapPut(void* obj, uint32_t h) {
    if (!obj) return;
    AcquireSRWLockExclusive(&g_bt_map_lock);
    int i = 0; for (; i < g_bt_nmap && g_bt_map[i].obj != (uint64_t)obj; ++i) {}
    if (i < (int)(sizeof g_bt_map / sizeof *g_bt_map)) { g_bt_map[i].obj = (uint64_t)obj; g_bt_map[i].hash = h; if (i == g_bt_nmap) ++g_bt_nmap; }
    ReleaseSRWLockExclusive(&g_bt_map_lock);
}
static int BtMapGet(uint64_t obj, uint32_t* h) {
    int r = 0;
    AcquireSRWLockShared(&g_bt_map_lock);
    for (int i = 0; obj && i < g_bt_nmap; ++i) if (g_bt_map[i].obj == obj) { *h = g_bt_map[i].hash; r = 1; break; }
    ReleaseSRWLockShared(&g_bt_map_lock);
    return r;
}
static int BtSeenOnce(uint32_t h) {  // 1 the first time a hash is seen (log once per tree)
    int first = 1;
    AcquireSRWLockExclusive(&g_bt_seen_lock);
    for (int i = 0; i < g_bt_nseen; ++i) if (g_bt_seen[i] == h) { first = 0; break; }
    if (first && g_bt_nseen < (int)(sizeof g_bt_seen / sizeof *g_bt_seen)) g_bt_seen[g_bt_nseen++] = h;
    ReleaseSRWLockExclusive(&g_bt_seen_lock);
    return first;
}
static const char* BtOutcomeName(int o) {
    return o == BT_EDITED ? "EDITED (file payload)" : o == BT_BASE_MISMATCH ? "stock: base CRC differs from the edit's, edit NOT applied"
         : o == BT_SHORT ? "stock: short read, edit NOT applied" : "stock";
}
static void* BtParse(void* mgr, void* stream) {
    InterlockedIncrement(&g_bt_calls);
    uint32_t hash, crc; long nodes; int outcome;
    void* r = BtParseWith(g_bt_orig, mgr, stream, g_bt_edits, g_bt_nedits, &hash, &crc, &nodes, &outcome);
    if (g_bt_log && r) BtMapPut(r, hash);
    BtCtx* c = g_bt_tls != TLS_OUT_OF_INDEXES ? (BtCtx*)TlsGetValue(g_bt_tls) : 0;
    if (c && !c->parsed) { c->parsed = 1; c->hash = hash; }
    if (outcome != BT_STOCK || (g_bt_log && BtSeenOnce(hash))) {
        char who[96] = "";
        if (c) {
            char nm[48] = ""; Nioh3Training_BossName(c->chr, nm, (int)sizeof nm);
            snprintf(who, sizeof who, " purpose tree of chr %u%s%s%s agent=%p", c->chr, nm[0] ? " (" : "", nm, nm[0] ? ")" : "", c->agent);
        }
        Log("BTREE: tree %08X nodes %ld payload crc %08X -> %s, result %p%s #%ld", hash, nodes, crc, BtOutcomeName(outcome), r, who,
            InterlockedIncrement(&g_bt_logs));
    }
    return r;
}
// TASK #160037: the chr the game itself hands Str_s_purpose for each agent. BtLogBoss names the boss by it, so any spawn path
// (Training slot, Boss Match, summon, open world) logs the same chr as the 'purpose tree of chr N' line, not the Training-side guess.
static SRWLOCK g_bt_achr_lock = SRWLOCK_INIT;
static struct { uint64_t agent; uint32_t chr; } g_bt_achr[256]; static int g_bt_nachr, g_bt_achr_next;
static void BtAgentChrPut(const void* agent, uint32_t chr) {
    if (!agent || !chr) return;
    AcquireSRWLockExclusive(&g_bt_achr_lock);
    int i = 0; for (; i < g_bt_nachr && g_bt_achr[i].agent != (uint64_t)agent; ++i) {}
    if (i == g_bt_nachr) {  // new agent: append, or overwrite the oldest once full (agents are freed and reused)
        if (g_bt_nachr < (int)(sizeof g_bt_achr / sizeof *g_bt_achr)) ++g_bt_nachr;
        else { i = g_bt_achr_next; g_bt_achr_next = (g_bt_achr_next + 1) % g_bt_nachr; }
    }
    g_bt_achr[i].agent = (uint64_t)agent; g_bt_achr[i].chr = chr;
    ReleaseSRWLockExclusive(&g_bt_achr_lock);
}
static uint32_t BtAgentChr(uint64_t agent) {
    uint32_t r = 0;
    AcquireSRWLockShared(&g_bt_achr_lock);
    for (int i = 0; agent && i < g_bt_nachr; ++i) if (g_bt_achr[i].agent == agent) { r = g_bt_achr[i].chr; break; }
    ReleaseSRWLockShared(&g_bt_achr_lock);
    return r;
}
// TASK #160333: the game's chr for a boss actor, for logs that used the Training / Boss Match guess (ACTLOG logged chr 0 in a native
// Boss Match). Order: the chr the game passed Str_s_purpose for the actor's brain agent (only while the purpose hook is on), then the chr on
// the actor's own spawn record (caller reads it), then the caller's fallback.
static uint32_t BtActorChr(uint64_t brain, uint32_t recChr, uint32_t fallback) { const uint32_t c = BtAgentChr(brain); return c ? c : recChr ? recChr : fallback; }
static void BtPurpose(void* mgr, void* agent, uint32_t chr) {
    BtAgentChrPut(agent, chr);
    BtCtx c = {chr, agent, 0, 0};
    void* prev = TlsGetValue(g_bt_tls); TlsSetValue(g_bt_tls, &c);
    g_bt_porig(mgr, agent, chr);
    TlsSetValue(g_bt_tls, prev);
    if (agent && !c.parsed && BtSeenOnce(0x80000000u ^ chr)) {
        char nm[48] = ""; Nioh3Training_BossName(chr, nm, (int)sizeof nm);
        Log("BTREE: chr %u%s%s%s agent=%p purpose tree came from the tree cache (loaded earlier, see its first BTREE line)", chr,
            nm[0] ? " (" : "", nm, nm[0] ? ")" : "", agent);
    }
}
// Log = 1, game thread, once per boss agent (= brain [[actor+0x3B0]+0x50], notes/boss-ai-eval.md): the agent ticks tree A = def +0x28
// (ctx +0x60) every AI step, then tree B = def +0x38 (ctx +0x68, the purpose tree 71F1B0 builds) when +0x1424 == 0, else tree C = def +0x48
// (ctx +0x70). Each slot is named by the hash of the parse that returned that object (the slot itself, or one of its first 4 qwords:
// the def may be a wrapper of the parsed tree).
static int BtSlotHash(uint64_t v, uint32_t* h) {
    if (BtMapGet(v, h)) return 1;
    if (v < 0x10000 || (v & 7)) return 0;
    for (int k = 0; k < 4; ++k) if (BtMapGet(*(volatile uint64_t*)(v + 8 * k), h)) return 2 + k;
    return 0;
}
static void BtSlotText(char* out, size_t cap, uint64_t ai, int off) {
    const uint64_t v = *(volatile uint64_t*)(ai + off); uint32_t h = 0; const int how = v ? BtSlotHash(v, &h) : 0;
    if (!v) snprintf(out, cap, "+0x%X empty", off);
    else if (how) snprintf(out, cap, "+0x%X %08X%s", off, h, how > 1 ? (how == 2 ? " (via [p])" : " (via [p+8k])") : "");
    else snprintf(out, cap, "+0x%X %p ?", off, (void*)v);
}
static uint64_t g_bt_boss_seen[64]; static int g_bt_nboss_seen;
#ifndef TR_HAVE_IS_DLC2
static inline int TrIsDlc2(void) { return 0; }
#endif
static __attribute__((noinline)) void BtLogBoss(uint64_t ai, uint32_t chr, const char* name) {
    if (!g_bt_log || g_bt_state != 1 || !ai) return;
    for (int i = 0; i < g_bt_nboss_seen; ++i) if (g_bt_boss_seen[i] == ai) return;
    char nm[48] = ""; const uint32_t gchr = BtAgentChr(ai);  // TASK #160037: the game's chr for this agent wins over the caller's guess
    if (gchr && gchr != chr) { chr = gchr; if (Nioh3Training_BossName(chr, nm, (int)sizeof nm) && nm[0]) name = nm; else name = 0; }
    __try {
        if (!*(volatile uint64_t*)(ai + 0x28)) return;  // trees not built yet: try again next tick
        char a[48], b[48], c[48], x[48], y[48], z[48];
        BtSlotText(a, sizeof a, ai, 0x28); BtSlotText(b, sizeof b, ai, 0x38); BtSlotText(c, sizeof c, ai, 0x48);
        BtSlotText(x, sizeof x, ai, 0x60); BtSlotText(y, sizeof y, ai, 0x68); BtSlotText(z, sizeof z, ai, 0x70);
        // Plan table (#156958): the character's plan entries [algo+0x1FE0], count u8 +0x1FF8, 0x44 bytes each (loader 0x49D660 copies them
        // from the +0x1A0 resource). CRC32 of count x 0x44 bytes = zlib.crc32 of the plan file's entry 2 after its 8-byte header, so
        // tools/bossai/brain_census.py binds the boss to its archive_02 plan file (move weights + cooldowns) from this line alone.
        const int dlc2 = TrIsDlc2();
        const int pn = *(volatile uint8_t*)(ai + (dlc2 ? 0x2080u : 0x1FF8u)); const uint8_t* pe = *(const uint8_t* volatile*)(ai + (dlc2 ? 0x2068u : 0x1FE0u));
        char pl[48] = "plans none";
        if (pn > 0 && pe && !((uintptr_t)pe & 3)) snprintf(pl, sizeof pl, "plans %d crc %08X", pn, BtCrc32(0, pe, (size_t)pn * 0x44));
        Log("BTREE boss %s (chr %u) ai=%p: tree A def %s ctx %s | B def %s ctx %s | C def %s ctx %s | +0x1424 = %d (0 = B ticks, 1 = C) | %s",
            name && name[0] ? name : "?", chr, (void*)ai, a, x, b, y, c, z, *(volatile int*)(ai + (dlc2 ? 0x1434u : 0x1424u)), pl);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BTREE boss %s (chr %u) ai=%p: read faulted", name ? name : "?", chr, (void*)ai); }
    if (g_bt_nboss_seen < 64) g_bt_boss_seen[g_bt_nboss_seen++] = ai;
}
// site = B + Grva(rva): Grva gives 0 when the pattern is not found on another build, so rva 0 / site == B is "not found".
static int BtHook(uintptr_t rva, uint8_t* site, const uint8_t* pro, int (*tramp)(uint8_t*, uint64_t), void* detour, void** orig, const char* tag) {
    if (!rva || memcmp(site, pro, 12)) { Log("BTREE: %s prologue mismatch, not hooked", tag); { char f[48]; snprintf(f, sizeof f, "BTREE %s", tag); PSkip_Off("Training", f, g_bt_nedits ? "Edit" : "Log"); }  /* #163749 */ return -1; }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, BT_TR_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { Log("BTREE: %s trampoline allocation failed", tag); return -1; }
    tramp(tr, (uint64_t)site); FlushInstructionCache(GetCurrentProcess(), tr, BT_TR_SIZE);
    DWORD old;
    if (!VirtualProtect(site, 12, PAGE_EXECUTE_READWRITE, &old)) { VirtualFree(tr, 0, MEM_RELEASE); Log("BTREE: %s protection failed", tag); return -1; }
    *orig = tr; MemoryBarrier();
    uint8_t patch[12]; BtEntryPatch(patch, (uint64_t)detour);
    memcpy(site, patch, 12); VirtualProtect(site, 12, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 12);
    return 1;
}
// Reads [BossTree] Log / Edit, loads and checks every edit file, hooks the parser when there is something to do. Fail closed: a bad
// Edit value or a file that does not walk / carries another hash drops that edit (logged); prologue mismatch = nothing hooked.
static int BtInstall(const char* ini) {
    if (g_bt_state) return g_bt_state == 1;
    g_bt_log = GetPrivateProfileIntA("BossTree", "Log", 0, ini) != 0;
    char s[512] = ""; GetPrivateProfileStringA("BossTree", "Edit", "", s, sizeof s, ini);
    uint32_t h[BT_MAX_EDITS], c[BT_MAX_EDITS];
    const int n = BtParseEdits(s, h, c, BT_MAX_EDITS);
    if (n < 0) Log("BTREE: Edit = '%s' is not HASH:BASECRC[, ...] (hex), no edit applied", s);
    for (int i = 0; i < n; ++i) {
        char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\Nioh3Training_tree_%08X.tb1g", g_dir, h[i]);
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f == INVALID_HANDLE_VALUE) { Log("BTREE: edit %08X: %s missing, not applied", h[i], path); continue; }
        DWORD sz = GetFileSize(f, 0), got = 0; uint8_t* buf = sz && sz < BT_MAX_PAYLOAD ? (uint8_t*)malloc(sz) : 0;
        const int ok = buf && ReadFile(f, buf, sz, &got, 0) && got == sz; CloseHandle(f);
        size_t at = 0, len = 0; uint32_t fh = 0;
        const long nodes = ok ? BtPayloadOf(buf, sz, &at, &len, &fh) : -1;
        if (nodes < 0 || fh != h[i]) {
            Log("BTREE: edit %08X: %s %s, not applied", h[i], path, nodes < 0 ? "is not a complete KTBT tree" : "carries another tree hash");
            free(buf); continue;
        }
        BtEdit* e = &g_bt_edits[g_bt_nedits++];
        e->hash = h[i]; e->base_crc = c[i]; e->nodes = nodes; e->len = len; e->payload = (uint8_t*)malloc(len);
        memcpy(e->payload, buf + at, len); e->crc = BtCrc32(0, e->payload, len); free(buf);
        Log("BTREE: edit %08X loaded (%ld nodes, %zu bytes, crc %08X), applies when the stock payload crc is %08X", e->hash, nodes, len, e->crc,
            e->base_crc);
    }
    if (!g_bt_log && !g_bt_nedits) { g_bt_state = -1; Log("BTREE: off (Log 0, no edit)"); return 0; }
    g_bt_state = BtHook(Grva(0x257F68), (uint8_t*)(B + Grva(0x257F68)), kBtParsePro, BtParseTramp, (void*)BtParse, (void**)&g_bt_orig, "257F68 KTBT parser");
    if (g_bt_state == 1 && g_bt_log) {
        g_bt_tls = TlsAlloc();
        if (g_bt_tls != TLS_OUT_OF_INDEXES)
            g_bt_pstate = BtHook(Grva(0x71F1B0), (uint8_t*)(B + Grva(0x71F1B0)), kBtPurposePro, BtPurposeTramp, (void*)BtPurpose, (void**)&g_bt_porig, "71F1B0 purpose");
    }
    Log("BTREE: %s (Log %d, %d edit(s), chr tags %s)", g_bt_state == 1 ? "parser hooked" : "NOT hooked", g_bt_log, g_bt_nedits,
        g_bt_pstate == 1 ? "on" : "off");
    return g_bt_state == 1;
}
#endif
