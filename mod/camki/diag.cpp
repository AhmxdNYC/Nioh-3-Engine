#include "diag.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "../common/input_link.h"
#include "../shared/camki_ini.h"
#include "../shared/gamerva.h"
#include "hook.h"
#include "logic.h"
#include "rt.h"

static const uintptr_t kCamVt = 0x38ef208;   // CameraModeTps vtable
static const uintptr_t kCamTag = 0x44c9ac0;  // ... and the type tag at +0x58
static const uintptr_t kGameVt = 0x38ef168;
static const uintptr_t kGameTag = 0x44c9a80;
static const uintptr_t kCamOtherVt = 0x38ef258;
static const uintptr_t kCamSibVt = 0x38ef2a8;
static const uintptr_t kCamCtor = 0x3b4288;   // CameraModeTps constructor (diagnostic hook)
static const uintptr_t kViewFn = 0x9fd530;    // view helper (diagnostic hook)

enum { kCap = 1600, kBlob = 160, kBlobBytes = 0x180, kRing = 900, kTop = 70 };

static uint8_t g_chunk[1 << 16];

// diagnostic hook stubs: the ctor stub keeps the last constructed camera at +kCtorSlot; the view stub keeps its this/fields
// and call counters at +160..+208 (LogView, ViewObjShot)
enum { kCtorSlot = 40, kCtorStubSize = 64, kViewStubSize = 256 };
static uint8_t* g_ctorStub;
static int g_ctorTries;
static uint8_t* g_viewStub;
static int g_viewTries;
static const uint8_t kCtorHead[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18};
static const uint8_t kViewHead[15] = {0xF3, 0x0F, 0x10, 0x41, 0x10, 0xF3, 0x0F, 0x10, 0x49, 0x18, 0xF3, 0x0F, 0x5C, 0x41, 0x20};

struct Slot {
    uint64_t addr;
    float v[3][16];
    int nfloat;
    int kind;
    int walk;
    int good[3];
    float dist;
};
struct Blob {
    uint64_t addr;
    int len;
    int good[3];
    uint8_t b[3][kBlobBytes];
};
struct KiSample {
    uint32_t ms;
    uint32_t act;
    uint16_t fileAct, motion;
    float ki, kiMax, rate;
    float pos[3];
    float kt[6];
    uint8_t k83, k85;
    uint32_t bits[4];
    uint32_t actW[16];
    uint32_t motW[8];
    uint64_t actObj;
};
struct Top {
    float mag;
    char line[220];
};

static Slot g_slot[kCap];
static int g_n;
static int g_kindN[6];
static uint64_t g_cam;
static float g_camSnap[3][16];
static int g_camHave[3];
static int g_hash[4096];
static uint64_t g_haddr[4096];
static Blob g_blob[kBlob];
static int g_bn;
static KiSample g_ring[kRing];
static int g_ri, g_rn;
static Top g_top[kTop];
static int g_topN;
static int g_phase;
static char g_snapName[3] = {'A', 'B', 'C'};

static const char* KindName(int k) {
    if (k == 1) return "pos";
    if (k == 2) return "height";
    if (k == 3) return "pair";
    if (k == 4) return "matrix";
    if (k == 5) return "near";
    return "?";
}

static void ClearCands(void) {
    g_n = 0;
    g_bn = 0;
    memset(g_kindN, 0, sizeof g_kindN);
    memset(g_hash, 0, sizeof g_hash);
    memset(g_haddr, 0, sizeof g_haddr);
}

static int HashFind(uint64_t addr, int* empty) {
    uint64_t h = (addr >> 2) * 11400714819323198485ull;
    int n;
    *empty = -1;
    for (n = 0; n < 48; n++) {
        int i = (int)((h + (uint64_t)n) & 4095u);
        if (g_hash[i] == 0) {
            if (*empty < 0) *empty = i;
            return -1;
        }
        if (g_haddr[i] == addr) return g_hash[i] - 1;
    }
    return -1;
}

static int KindCap(int kind) {
    if (kind == 1) return 80;
    if (kind == 2) return 300;
    if (kind == 3) return 800;
    if (kind == 4) return 400;
    if (kind == 5) return 200;
    return 0;
}

static void Store(uint64_t addr, const float* src, int nfloat, int kind, int walk, float dist, int phase) {
    int empty = -1, idx;
    if (kind < 1 || kind > 5 || phase != 0) return;
    idx = HashFind(addr, &empty);
    if (idx >= 0) {
        if (walk) g_slot[idx].walk = 1;
        return;
    }
    if (g_kindN[kind] >= KindCap(kind) || g_n >= kCap || empty < 0) return;
    idx = g_n++;
    g_kindN[kind]++;
    g_hash[empty] = idx + 1;
    g_haddr[empty] = addr;
    memset(&g_slot[idx], 0, sizeof(Slot));
    g_slot[idx].addr = addr;
    g_slot[idx].nfloat = nfloat;
    g_slot[idx].kind = kind;
    g_slot[idx].walk = walk;
    g_slot[idx].dist = dist;
    g_slot[idx].good[0] = 1;
    memcpy(g_slot[idx].v[0], src, (size_t)nfloat * sizeof(float));
}

static void Consider(const uint8_t* buf, size_t n, uint64_t base, int walk, const float* player, uint64_t skipPos) {
    size_t i;
    for (i = 0; i + 12 <= n; i += 4) {
        float v[3], d = 0.f;
        int kind;
        uint64_t addr = base + (uint64_t)i;
        memcpy(v, buf + i, 12);
        if (addr == skipPos) continue;
        kind = KindOf(v, player, &d);
        if (kind == 1 || kind == 2) Store(addr, v, 3, kind, walk, d, 0);
        else if (kind == 3) {
            int paired = 0;
            if (i + 24 <= n) {
                float u[3];
                memcpy(u, buf + i + 12, 12);
                if (IsUnit(u)) {
                    Store(addr, v, 3, 3, walk, d, 0);
                    paired = 1;
                }
            }
            if (!paired) Store(addr, v, 3, 5, walk, d, 0);
        }
        if ((i % 16) == 0 && i + 64 <= n) {
            float m[16], tr[3], md = 0.f;
            memcpy(m, buf + i, 64);
            if (MatTrans(m, tr, player, &md)) Store(addr, m, 16, 4, walk, md, 0);
        }
    }
}

static int PtrOk(uint64_t p) {
    if (p < 0x10000ull) return 0;
    if (p > 0x00007fffffffffffull) return 0;
    if (p & 7ull) return 0;
    return 1;
}

static int LooksSpatial(uint64_t p, const float* player) {
    uint8_t b[0x80];
    int i;
    if (!Rd((uintptr_t)p, b, sizeof b)) return 0;
    for (i = 0; i + 12 <= (int)sizeof b; i += 4) {
        float v[3], d = 0.f;
        memcpy(v, b + i, 12);
        if (KindOf(v, player, &d)) return 1;
        if (IsUnit(v)) return 1;
    }
    return 0;
}

static int Seen(uint64_t* s, int* sn, int cap, uint64_t p) {
    int i;
    for (i = 0; i < *sn; i++) if (s[i] == p) return 1;
    if (*sn >= cap) return 1;
    s[(*sn)++] = p;
    return 0;
}

static __forceinline void WalkKeepBlob(const uint64_t (&q)[kBlob], int qi, const uint8_t (&buf)[kBlobBytes]) {
    if (g_bn < kBlob) {
        Blob* bl = &g_blob[g_bn++];
        memset(bl, 0, sizeof *bl);
        bl->addr = q[qi];
        bl->len = kBlobBytes;
        bl->good[0] = 1;
        memcpy(bl->b[0], buf, kBlobBytes);
    }
}

static __forceinline void WalkQueue(const uint8_t (&buf)[kBlobBytes], int& off, uint64_t (&q)[kBlob], int (&depth)[kBlob], int& qn, uint64_t (&seen)[kBlob], int& sn, int qi, const float* player) {
    for (off = 0; off + 8 <= kBlobBytes && qn < kBlob; off += 8) {
        uint64_t p;
        memcpy(&p, buf + off, 8);
        if (!PtrOk(p) || Seen(seen, &sn, kBlob, p)) continue;
        if (depth[qi] >= 1 && !LooksSpatial(p, player)) continue;
        q[qn] = p;
        depth[qn] = depth[qi] + 1;
        qn++;
    }
}

static void Walk(uint64_t actor, const float* player) {
    uint64_t q[kBlob], seen[kBlob];
    int depth[kBlob];
    int qn = 0, sn = 0, qi;
    q[qn] = actor;
    depth[qn] = 0;
    qn++;
    seen[sn++] = actor;
    for (qi = 0; qi < qn; qi++) {
        uint8_t buf[kBlobBytes];
        int off;
        if (!Rd((uintptr_t)q[qi], buf, kBlobBytes)) continue;
        WalkKeepBlob(q, qi, buf);
        Consider(buf, kBlobBytes, q[qi], 1, player, actor + 0x110);
        WalkQueue(buf, off, q, depth, qn, seen, sn, qi, player);
    }
}

static int PageOk(DWORD prot) {
    if (prot & (PAGE_GUARD | PAGE_NOACCESS)) return 0;
    prot &= 0xFF;
    return prot == PAGE_READONLY || prot == PAGE_READWRITE || prot == PAGE_WRITECOPY
        || prot == PAGE_EXECUTE_READ || prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
}

static void ScanRange(uintptr_t base, size_t size, const float* player, uint64_t skipPos, size_t* scanned) {
    size_t off = 0;
    while (off < size) {
        size_t n = size - off;
        if (n > sizeof g_chunk) n = sizeof g_chunk;
        if (Rd(base + off, g_chunk, n)) {
            Consider(g_chunk, n, base + off, 0, player, skipPos);
            *scanned += n;
        }
        off += n;
    }
}

static size_t ScanHeap(const float* player, uint64_t skipPos, DWORD wantType) {
    uintptr_t addr = 0;
    size_t scanned = 0;
    const size_t budget = (size_t)256 << 20;
    while (scanned < budget) {
        MEMORY_BASIC_INFORMATION m;
        uintptr_t base, next;
        size_t take;
        if (!VirtualQuery((void*)addr, &m, sizeof m)) break;
        base = (uintptr_t)m.BaseAddress;
        next = base + m.RegionSize;
        if (next <= addr) break;
        if (m.State == MEM_COMMIT && m.Type == wantType && PageOk(m.Protect) && m.RegionSize >= 0x1000) {
            take = m.RegionSize;
            if (take > 16u << 20) take = 16u << 20;
            if (take > budget - scanned) take = budget - scanned;
            ScanRange(base, take, player, skipPos, &scanned);
            if (m.RegionSize > (16u << 20) && scanned + (4u << 20) < budget) {
                size_t mid = m.RegionSize / 2;
                if (mid > 4u << 20) ScanRange(base + mid, 4u << 20, player, skipPos, &scanned);
            }
        }
        addr = next;
    }
    return scanned;
}

static void ReadAction(uint64_t actor, KiSample* s) {
    uint64_t ai = 0, ctrl = 0, obj = 0, row = 0, mot = 0, kiObj = 0;
    memset(s->actW, 0, sizeof s->actW);
    memset(s->motW, 0, sizeof s->motW);
    s->act = 0;
    s->fileAct = 0;
    s->motion = 0;
    s->ki = 0;
    s->kiMax = 0;
    s->rate = 0;
    s->actObj = 0;
    if (!actor) return;
    if (Rd64(actor + 0x3B0, &ai) && ai && Rd64(ai + 8, &ctrl) && ctrl && Rd64(ctrl + 0xE8, &obj) && obj) {
        uint32_t id = 0;
        s->actObj = obj;
        if (Rd(obj, &id, 4)) s->act = id;
        if (Rd(obj, s->actW, sizeof s->actW)) { /* first 64 bytes */ }
        if (Rd64(obj + 0x20, &row) && row) {
            Rd(row + 0x0C, &s->fileAct, 2);
            Rd(row + 0x20, &s->motion, 2);
        }
    }
    if (Rd64(actor + 0x40, &mot) && mot) {
        if (!Rd(mot + 0x300, s->motW, sizeof s->motW)) memset(s->motW, 0, sizeof s->motW);
        Rd(mot + 0x324, &s->rate, 4);
    }
    if (Rd64(actor + 0x3A0, &kiObj) && kiObj) {
        static const int kOff[6] = {0x54, 0x58, 0x5C, 0x60, 0x74, 0x7C};
        int i;
        Rd(kiObj + 0xAC, &s->ki, 4);
        Rd(kiObj + 0xB0, &s->kiMax, 4);
        Rd(kiObj + 0x48, &s->bits[2], 4);
        for (i = 0; i < 6; i++) Rd((kiObj + 0x98) + kOff[i], &s->kt[i], 4);
        Rd(kiObj + 0x98 + 0x83, &s->k83, 1);
        Rd(kiObj + 0x98 + 0x85, &s->k85, 1);
        Rd(kiObj + 0x98 + 0x80, &s->bits[3], 4);
    }
    if (Rd64(actor + 0x3B0, &ai) && ai && Rd64(ai + 8, &ctrl) && ctrl) {
        Rd(ctrl + 0xA8, &s->bits[0], 4);
        Rd(ctrl + 0x1060, &s->bits[1], 4);
    }
}

static int CamOk(uint64_t base) {
    uint64_t vt = 0, tag = 0;
    if (!g_cam || !base || !Grva(kCamVt) || !Grva(kCamTag)) return 0;  // #anybuild: 0 = not found on this build
    if (!Rd(g_cam, &vt, 8) || !Rd(g_cam + 0x58, &tag, 8)) { g_cam = 0; return 0; }
    if (vt != base + Grva(kCamVt) || tag != base + Grva(kCamTag)) { g_cam = 0; return 0; }
    return 1;
}

static int g_vtHits, g_tagHits, g_otherHits, g_gameHits, g_gameTagHits;
static uint64_t g_sib[8];
static int g_sibN;
static uint64_t g_game[8];
static int g_gameN;

static int GameLive(uint64_t addr) {
    float f[4];
    memset(f, 0, sizeof f);
    if (!Rd((uintptr_t)(addr + 0x10), f, 16)) return 0;
    if (!Fin(f[0]) || !Fin(f[1]) || !Fin(f[2])) return 0;
    return fabsf(f[0]) > 1.f || fabsf(f[1]) > 1.f || fabsf(f[2]) > 1.f;
}

static void NoteGame(uint64_t addr) {
    int k, dup = 0, slot = -1;
    for (k = 0; k < g_gameN; k++) if (g_game[k] == addr) dup = 1;
    if (dup) return;
    if (g_gameN < 8) {
        g_game[g_gameN++] = addr;
        return;
    }
    if (!GameLive(addr)) return;
    for (k = 0; k < g_gameN; k++) if (!GameLive(g_game[k])) { slot = k; break; }
    if (slot >= 0) g_game[slot] = addr;
}

// NoteCamQword split (#162594): a qword equal to the camera vtable; the object is the camera if its tag matches.
// other is the caller's local whose address Rd takes, passed by reference so the code stays the base's.
static __forceinline void NoteCamVtHit(uint64_t addr, uint64_t base, uint64_t& other) {
    g_vtHits++;
    Rd(addr + 0x58, &other, 8);
    if (other == base + Grva(kCamTag)) g_cam = addr;
    else if (g_vtHits <= 3)
        Log("CAM vtable-only addr=%llx tag=%llx", (unsigned long long)addr, (unsigned long long)other);
}

// a qword equal to the other / sibling camera vtable: count it and keep up to 8 sibling cameras (#162594)
static __forceinline void NoteCamOtherHit(uint64_t addr, uint64_t q, uint64_t base) {
    g_otherHits++;
    if (q == base + Grva(kCamSibVt) && g_sibN < 8) {
        int k, dup = 0;
        for (k = 0; k < g_sibN; k++) if (g_sib[k] == addr) dup = 1;
        if (!dup) g_sib[g_sibN++] = addr;
    }
    if (g_otherHits <= 3)
        Log("CAM other-vtable addr=%llx rva=%llx", (unsigned long long)addr,
            (unsigned long long)(q - base));
}

// a qword equal to the camera tag: the object starts 0x58 earlier and is the camera if its vtable matches (#162594)
static __forceinline void NoteCamTagHit(uint64_t addr, uint64_t base, uint64_t& other) {
    uint64_t obj = addr - 0x58;
    g_tagHits++;
    Rd(obj, &other, 8);
    if (other == base + Grva(kCamVt)) g_cam = obj;
    else if (g_tagHits <= 3)
        Log("CAM tag-only obj=%llx vt=%llx", (unsigned long long)obj, (unsigned long long)other);
}

static void NoteCamQword(uint64_t addr, uint64_t q, uint64_t base) {
    uint64_t other = 0;
    if (q == base + Grva(kGameVt)) {
        g_gameHits++;
        Rd(addr + 0x58, &other, 8);
        if (other == base + Grva(kGameTag)) g_gameTagHits++;
        NoteGame(addr);
        if (g_gameHits <= 3)
            Log("GAME vtable addr=%llx tag-rva=%llx", (unsigned long long)addr,
                (unsigned long long)(base && other >= base ? other - base : 0));
    } else if (q == base + Grva(kCamVt)) {
        NoteCamVtHit(addr, base, other);
    } else if (q == base + Grva(kCamOtherVt) || q == base + Grva(kCamSibVt)) {
        NoteCamOtherHit(addr, q, base);
    } else if (q == base + Grva(kCamTag) && addr > 0x80) {
        NoteCamTagHit(addr, base, other);
    }
}

static void ScanWindow(uintptr_t start, size_t size, uint64_t base, size_t* scanned, size_t budget) {
    size_t off = 0;
    while (off < size && *scanned < budget && !g_cam) {
        size_t n = size - off;
        size_t i;
        if (n > sizeof g_chunk) n = sizeof g_chunk;
        if (*scanned + n > budget) n = budget - *scanned;
        if (!n) break;
        if (Rd(start + off, g_chunk, n)) {
            for (i = 0; i + 8 <= n; i += 8) {
                uint64_t q = 0;
                memcpy(&q, g_chunk + i, 8);
                NoteCamQword(start + off + i, q, base);
                if (g_cam) break;
            }
            *scanned += n;
        }
        off += n;
    }
}

static uintptr_t g_scanAt;
static size_t g_scanned, g_mapScanned;
static int g_scanStarted, g_scanDone, g_scanMark, g_scanPhase;
/* GitHub #98: the camera search walks all private memory (128 MB per 12 ms tick, ~0.4-1 core for minutes after
   each launch on a CPU-bound PC). Its result (g_cam) only feeds the diagnostic shot; the camera hooks never
   read it. So the search starts on the first shot, not when the player appears. */
static int g_scanWanted;

static void LogSearchDone(void) {
    Log("CAM %s done scanned-MB=%u vtable-hits=%d tag-hits=%d other-hits=%d obj=%llx", g_scanPhase == 0 ? "private" : "mapped",
        (unsigned)((g_scanPhase == 0 ? g_scanned : g_mapScanned) >> 20), g_vtHits, g_tagHits, g_otherHits, (unsigned long long)g_cam);
}

static void ScanCamSlice(uint64_t base, size_t step) {
    size_t got = 0;
    if (!base || g_scanDone || CamOk(base)) return;
    if (!Grva(kCamVt) || !Grva(kCamTag) || !Grva(kGameVt) || !Grva(kGameTag) || !Grva(kCamOtherVt) || !Grva(kCamSibVt)) {
        g_scanDone = 1;  // #anybuild: a vtable / tag the search compares against is not found on this build - no search
        Log("CAM search off: a camera vtable / tag address is not found on this build");
        return;
    }
    if (!g_scanStarted) {
        uint64_t slot0 = 0;
        g_vtHits = 0;
        g_tagHits = 0;
        g_otherHits = 0;
        g_sibN = 0;
        g_gameHits = 0;
        g_gameTagHits = 0;
        g_gameN = 0;
        Rd(base + Grva(kCamVt), &slot0, 8);
        Log("CAM module slot0=%llx", (unsigned long long)slot0);
        g_scanStarted = 1;
        g_scanAt = 0;
        g_scanPhase = 0;
    }
    while (got < step && !g_cam && !g_scanDone) {
        MEMORY_BASIC_INFORMATION m;
        uintptr_t region, next, from;
        size_t left, take, local;
        DWORD want;
        const int queried = VirtualQuery((void*)g_scanAt, &m, sizeof m) != 0;
        region = queried ? (uintptr_t)m.BaseAddress : 0;
        next = queried ? region + m.RegionSize : 0;
        if (!queried || next <= g_scanAt) {  // end of the address space: private pages first, then mapped ones
            if (g_scanPhase == 0) {
                LogSearchDone();
                g_scanPhase = 1;
                g_scanAt = 0;
                g_scanMark = 0;
                continue;
            }
            g_scanDone = 1;
            break;
        }
        want = g_scanPhase == 0 ? MEM_PRIVATE : MEM_MAPPED;
        if (m.State == MEM_COMMIT && m.Type == want && PageOk(m.Protect) && m.RegionSize >= 0x1000) {
            from = g_scanAt > region ? g_scanAt : region;
            left = next - from;
            take = left;
            if (take > step - got) take = step - got;
            local = 0;
            ScanWindow(from, take, base, &local, take);
            g_scanAt = from + take;
            if (g_scanPhase == 0) g_scanned += take;
            else g_mapScanned += take;
            got += take;
        } else {
            g_scanAt = next;
        }
    }
    if (g_cam || g_scanDone) {
        if (g_scanMark >= 0) {
            LogSearchDone();
            g_scanMark = -1;
        }
    } else if (g_scanPhase == 0 && (int)(g_scanned >> 30) > g_scanMark) {
        g_scanMark = (int)(g_scanned >> 30);
        Log("CAM search so-far GB=%d", g_scanMark);
    } else if (g_scanPhase == 1 && (int)(g_mapScanned >> 30) > g_scanMark) {
        g_scanMark = (int)(g_mapScanned >> 30);
        Log("CAM mapped so-far GB=%d", g_scanMark);
    }
}

// LogCam's reads of the TPS camera object's vectors and floats (split #162529)
static __forceinline void LogCamRead(float* v10, float* v20, float* v80, float* va0, float& f160, float& f164, float& f168,
                                     float& f174) {
    Rd(g_cam + 0x10, v10, 16);
    Rd(g_cam + 0x20, v20, 16);
    Rd(g_cam + 0x80, v80, 16);
    Rd(g_cam + 0xA0, va0, 16);
    Rd(g_cam + 0x160, &f160, 4);
    Rd(g_cam + 0x164, &f164, 4);
    Rd(g_cam + 0x168, &f168, 4);
    Rd(g_cam + 0x174, &f174, 4);
}

// LogCam's "is a direction" lines: a unit vector also gets its yaw (split #162529)
static __forceinline void LogCamDirs(const char* why, const float* v10, const float* v20, const float* v80, const float* va0) {
    if (IsUnit(v10)) Log("CAM %s v10 is a direction, yaw %.1f deg", why, atan2f(v10[0], v10[2]) * 57.29578f);
    if (IsUnit(v20)) Log("CAM %s v20 is a direction, yaw %.1f deg", why, atan2f(v20[0], v20[2]) * 57.29578f);
    if (IsUnit(v80)) Log("CAM %s v80 is a direction, yaw %.1f deg", why, atan2f(v80[0], v80[2]) * 57.29578f);
    if (IsUnit(va0)) Log("CAM %s va0 is a direction, yaw %.1f deg", why, atan2f(va0[0], va0[2]) * 57.29578f);
}

static void LogCam(uint64_t base, const char* why, const float* player, int phase) {
    float v10[4], v20[4], v80[4], va0[4];
    float f160 = 0, f164 = 0, f168 = 0, f174 = 0;
    float pack[16];
    float d10 = -1.f, d20 = -1.f;
    memset(v10, 0, sizeof v10);
    memset(v20, 0, sizeof v20);
    memset(v80, 0, sizeof v80);
    memset(va0, 0, sizeof va0);
    if (!CamOk(base)) {
        if (phase >= 0 && phase < 3) g_camHave[phase] = 0;
        Log("CAM %s: CameraModeTps not found (vtable rva 38ef208)", why);
        return;
    }
    LogCamRead(v10, v20, v80, va0, f160, f164, f168, f174);
    if (player && Fin3(v10)) d10 = Dist3(v10, player);
    if (player && Fin3(v20)) d20 = Dist3(v20, player);
    Log("CAM %s obj=%llx v10 %.3f %.3f %.3f %.3f dist %.2f v20 %.3f %.3f %.3f %.3f dist %.2f v80 %.3f %.3f %.3f va0 %.3f %.3f %.3f f160 %.3f f164 %.3f f168 %.3f f174 %.3f",
        why, (unsigned long long)g_cam,
        v10[0], v10[1], v10[2], v10[3], d10, v20[0], v20[1], v20[2], v20[3], d20,
        v80[0], v80[1], v80[2], va0[0], va0[1], va0[2], f160, f164, f168, f174);
    pack[0] = v10[0]; pack[1] = v10[1]; pack[2] = v10[2];
    pack[3] = v20[0]; pack[4] = v20[1]; pack[5] = v20[2];
    pack[6] = v80[0]; pack[7] = v80[1]; pack[8] = v80[2];
    pack[9] = va0[0]; pack[10] = va0[1]; pack[11] = va0[2];
    pack[12] = f160; pack[13] = f164; pack[14] = f168; pack[15] = f174;
    if (phase >= 0 && phase < 3) {
        memcpy(g_camSnap[phase], pack, sizeof pack);
        g_camHave[phase] = 1;
    }
    LogCamDirs(why, v10, v20, v80, va0);
}

static void Reread(int phase, const float* player) {
    int i;
    (void)player;
    for (i = 0; i < g_n; i++) {
        float tmp[16];
        memset(tmp, 0, sizeof tmp);
        g_slot[i].good[phase] = Rd(g_slot[i].addr, tmp, (size_t)g_slot[i].nfloat * sizeof(float));
        if (g_slot[i].good[phase]) memcpy(g_slot[i].v[phase], tmp, (size_t)g_slot[i].nfloat * sizeof(float));
    }
    for (i = 0; i < g_bn; i++) {
        g_blob[i].good[phase] = Rd((uintptr_t)g_blob[i].addr, g_blob[i].b[phase], (size_t)g_blob[i].len);
    }
}

static void TopAdd(float mag, const char* line) {
    int i, worst = 0;
    if (g_topN < kTop) {
        g_top[g_topN].mag = mag;
        strncpy(g_top[g_topN].line, line, sizeof g_top[0].line - 1);
        g_top[g_topN].line[sizeof g_top[0].line - 1] = 0;
        g_topN++;
        return;
    }
    for (i = 1; i < kTop; i++) if (g_top[i].mag < g_top[worst].mag) worst = i;
    if (mag <= g_top[worst].mag) return;
    g_top[worst].mag = mag;
    strncpy(g_top[worst].line, line, sizeof g_top[0].line - 1);
    g_top[worst].line[sizeof g_top[0].line - 1] = 0;
}

static void TopFlush(void) {
    int i, j;
    for (i = 0; i < g_topN; i++) {
        int best = i;
        for (j = i + 1; j < g_topN; j++) if (g_top[j].mag > g_top[best].mag) best = j;
        if (best != i) {
            Top t = g_top[i];
            g_top[i] = g_top[best];
            g_top[best] = t;
        }
        Log("%s", g_top[i].line);
    }
}

static float DeltaN(const float* a, const float* b, int n) {
    float s = 0.f;
    int i;
    for (i = 0; i < n; i++) s += fabsf(a[i] - b[i]);
    return s;
}

// Stick left, then right, then still often swings a value one way and back. Rank that above one-way drift.
static float Swing(const float* a, const float* b, const float* c, int n) {
    float mag = 0.f;
    int i, rev = 0;
    for (i = 0; i < n; i++) {
        float ab = b[i] - a[i], bc = c[i] - b[i], m = fabsf(ab) > fabsf(bc) ? fabsf(ab) : fabsf(bc);
        if (m > mag) mag = m;
        if (ab * bc < 0.f && fabsf(ab) > 0.02f && fabsf(bc) > 0.02f) rev = 1;
    }
    if (rev) mag *= 4.f;
    return mag;
}

static void Report(const float pos[3][4], int have[3]) {
    int i, changed = 0, stableH = 0;
    char line[220];
    g_topN = 0;
    static const char* camName[16] = {
        "v10x", "v10y", "v10z", "v20x", "v20y", "v20z", "v80x", "v80y", "v80z",
        "va0x", "va0y", "va0z", "f160", "f164", "f168", "f174"
    };
    Log("DIFF stand still except the camera stick. A=left B=right C=still.");
    if (g_camHave[0] && g_camHave[1] && g_camHave[2]) {
        int moved = 0;
        for (i = 0; i < 16; i++) {
            float fv[3], mag;
            fv[0] = g_camSnap[0][i];
            fv[1] = g_camSnap[1][i];
            fv[2] = g_camSnap[2][i];
            if (!Fin(fv[0]) || !Fin(fv[1]) || !Fin(fv[2])) continue;
            mag = Swing(fv, fv + 1, fv + 2, 1);
            if (mag < 0.01f) continue;
            moved++;
            Log("CAMCHG %s A=%.4f B=%.4f C=%.4f", camName[i], fv[0], fv[1], fv[2]);
        }
        if (!moved) Log("CAM fields did not move across the three shots.");
    } else {
        Log("CAM diff skipped: a shot had no CameraModeTps object.");
    }
    for (i = 0; i < 3; i++) {
        if (!have[i]) Log("shot %c: no player", g_snapName[i]);
        else Log("shot %c player pos %.3f %.3f %.3f", g_snapName[i], pos[i][0], pos[i][1], pos[i][2]);
    }
    for (i = 0; i < g_n; i++) {
        float dAB, dBC, mag;
        int nf = g_slot[i].kind == 4 ? 16 : 3;
        if (!g_slot[i].good[0] || !g_slot[i].good[1] || !g_slot[i].good[2]) continue;
        if (!Fin(g_slot[i].v[0][0]) || !Fin(g_slot[i].v[1][0]) || !Fin(g_slot[i].v[2][0])) continue;
        if (nf > 1 && (!Fin(g_slot[i].v[0][1]) || !Fin(g_slot[i].v[1][1]) || !Fin(g_slot[i].v[2][1]))) continue;
        if (nf > 2 && (!Fin(g_slot[i].v[0][2]) || !Fin(g_slot[i].v[1][2]) || !Fin(g_slot[i].v[2][2]))) continue;
        dAB = DeltaN(g_slot[i].v[0], g_slot[i].v[1], nf);
        dBC = DeltaN(g_slot[i].v[1], g_slot[i].v[2], nf);
        mag = Swing(g_slot[i].v[0], g_slot[i].v[1], g_slot[i].v[2], nf);
        if (mag < 0.02f) {
            if (g_slot[i].kind == 2 && stableH < 25) {
                stableH++;
                Log("HEIGHT stable addr=%llx d=%.2f y=%.3f (player y shot A %.3f) walk=%d",
                    (unsigned long long)g_slot[i].addr, g_slot[i].dist, g_slot[i].v[0][1], pos[0][1], g_slot[i].walk);
            }
            continue;
        }
        changed++;
        if (g_slot[i].kind == 4) {
            sprintf_s(line, sizeof line,
                "CHG matrix addr=%llx walk=%d dAB=%.3f dBC=%.3f A=(%.3f %.3f %.3f) B=(%.3f %.3f %.3f) C=(%.3f %.3f %.3f)",
                (unsigned long long)g_slot[i].addr, g_slot[i].walk, dAB, dBC,
                g_slot[i].v[0][12], g_slot[i].v[0][13], g_slot[i].v[0][14],
                g_slot[i].v[1][12], g_slot[i].v[1][13], g_slot[i].v[1][14],
                g_slot[i].v[2][12], g_slot[i].v[2][13], g_slot[i].v[2][14]);
        } else {
            sprintf_s(line, sizeof line,
                "CHG %s addr=%llx walk=%d d=%.2f dAB=%.3f dBC=%.3f A=(%.3f %.3f %.3f) B=(%.3f %.3f %.3f) C=(%.3f %.3f %.3f)",
                KindName(g_slot[i].kind), (unsigned long long)g_slot[i].addr, g_slot[i].walk, g_slot[i].dist, dAB, dBC,
                g_slot[i].v[0][0], g_slot[i].v[0][1], g_slot[i].v[0][2],
                g_slot[i].v[1][0], g_slot[i].v[1][1], g_slot[i].v[1][2],
                g_slot[i].v[2][0], g_slot[i].v[2][1], g_slot[i].v[2][2]);
        }
        TopAdd(mag, line);
    }
    Log("heap/walk slots=%d changed=%d (top %d below) stable-height-shown=%d", g_n, changed, g_topN, stableH);
    TopFlush();
    g_topN = 0;
    changed = 0;
    for (i = 0; i < g_bn; i++) {
        int off;
        if (!g_blob[i].good[0] || !g_blob[i].good[1] || !g_blob[i].good[2]) continue;
        for (off = 0; off + 4 <= g_blob[i].len; off += 4) {
            float a, b, c, dAB, dBC, mag, fv[3];
            memcpy(&a, g_blob[i].b[0] + off, 4);
            memcpy(&b, g_blob[i].b[1] + off, 4);
            memcpy(&c, g_blob[i].b[2] + off, 4);
            if (!Fin(a) || !Fin(b) || !Fin(c)) continue;
            if (fabsf(a) > 1.0e5f && fabsf(b) > 1.0e5f && fabsf(a - b) < 2.f && fabsf(b - c) < 2.f) continue;
            dAB = fabsf(a - b);
            dBC = fabsf(b - c);
            fv[0] = a; fv[1] = b; fv[2] = c;
            mag = Swing(fv, fv + 1, fv + 2, 1);
            if (mag < 0.02f) continue;
            changed++;
            sprintf_s(line, sizeof line, "BLOB %llx+%03X A=%.4f B=%.4f C=%.4f dAB=%.4f dBC=%.4f",
                (unsigned long long)g_blob[i].addr, off, a, b, c, dAB, dBC);
            TopAdd(mag, line);
        }
    }
    Log("nearby objects=%d float-changes=%d (top %d below)", g_bn, changed, g_topN);
    TopFlush();
    Log("The next shot starts again. Hold the camera stick LEFT, stand still, then press the shot key.");
}

static void NoteCtor(uint64_t base);
static void LogView(void);
static void ViewObjShot(int phase);
static void MgrShot(uint64_t base, int phase, const float* player);

static void LogSibPtr(int i, const char* name, uint64_t q, uint64_t base) {
    uint64_t v = 0;
    if (q < 0x10000) return;
    if (base && q >= base && q - base < 0x8000000) {
        Log("SIB %d %s rva=%llx", i, name, (unsigned long long)(q - base));
        return;
    }
    if (Rd((uintptr_t)q, &v, 8) && base && v >= base && v - base < 0x8000000)
        Log("SIB %d %s -> vt rva=%llx", i, name, (unsigned long long)(v - base));
}

static void LogSib(uint64_t base) {
    int i;
    Log("SIB saved=%d other-hits=%d scan-done=%d", g_sibN, g_otherHits, g_scanDone);
    for (i = 0; i < g_sibN; i++) {
        uint64_t a = g_sib[i];
        uint64_t vt = 0, q8 = 0, q10 = 0, q18 = 0;
        float f20[4], f30 = 0, f38 = 0, f40 = 0, f48 = 0;
        unsigned char b34 = 0;
        memset(f20, 0, sizeof f20);
        Rd((uintptr_t)a, &vt, 8);
        Rd((uintptr_t)(a + 8), &q8, 8);
        Rd((uintptr_t)(a + 0x10), &q10, 8);
        Rd((uintptr_t)(a + 0x18), &q18, 8);
        Rd((uintptr_t)(a + 0x20), f20, 16);
        Rd((uintptr_t)(a + 0x30), &f30, 4);
        Rd((uintptr_t)(a + 0x34), &b34, 1);
        Rd((uintptr_t)(a + 0x38), &f38, 4);
        Rd((uintptr_t)(a + 0x40), &f40, 4);
        Rd((uintptr_t)(a + 0x48), &f48, 4);
        Log("SIB %d addr=%llx vt-rva=%llx q8=%llx q10=%llx q18=%llx b34=%02x",
            i, (unsigned long long)a,
            (unsigned long long)(base && vt >= base ? vt - base : 0),
            (unsigned long long)q8, (unsigned long long)q10, (unsigned long long)q18, b34);
        Log("SIB %d f20=%.4f f24=%.4f f28=%.4f f2c=%.4f f30=%.4f f38=%.4f f40=%.4f f48=%.4f",
            i, f20[0], f20[1], f20[2], f20[3], f30, f38, f40, f48);
        LogSibPtr(i, "q8", q8, base);
        LogSibPtr(i, "q10", q10, base);
        LogSibPtr(i, "q18", q18, base);
    }
}

static void LogGame(uint64_t base) {
    int i;
    Log("GAME hits=%d game-tag=%d saved=%d", g_gameHits, g_gameTagHits, g_gameN);
    for (i = 0; i < g_gameN; i++) {
        float f10[4], f20[4], f30[4], f40[4];
        uint64_t tag = 0;
        memset(f10, 0, sizeof f10);
        memset(f20, 0, sizeof f20);
        memset(f30, 0, sizeof f30);
        memset(f40, 0, sizeof f40);
        Rd((uintptr_t)(g_game[i] + 0x10), f10, 16);
        Rd((uintptr_t)(g_game[i] + 0x20), f20, 16);
        Rd((uintptr_t)(g_game[i] + 0x30), f30, 16);
        Rd((uintptr_t)(g_game[i] + 0x40), f40, 16);
        Rd((uintptr_t)(g_game[i] + 0x58), &tag, 8);
        Log("GAME %d addr=%llx tag-rva=%llx", i, (unsigned long long)g_game[i],
            (unsigned long long)(base && tag >= base ? tag - base : 0));
        Log("GAME %d f10=%.4f %.4f %.4f %.4f", i, f10[0], f10[1], f10[2], f10[3]);
        Log("GAME %d f20=%.4f %.4f %.4f %.4f", i, f20[0], f20[1], f20[2], f20[3]);
        Log("GAME %d f30=%.4f %.4f %.4f %.4f", i, f30[0], f30[1], f30[2], f30[3]);
        Log("GAME %d f40=%.4f %.4f %.4f %.4f", i, f40[0], f40[1], f40[2], f40[3]);
    }
}

static void Shot(uint64_t base) {
    uint64_t actor = 0;
    float pos[4] = {0, 0, 0, 0};
    int have;
    static float saved[3][4];
    static int haveS[3];
    const char* hint = g_phase == 0 ? "LEFT" : g_phase == 1 ? "RIGHT" : "STILL";
    have = Player(base, &actor, pos);
    Log("DIAG shot %c (%s) player=%d actor=%llx pos=%.3f %.3f %.3f",
        g_snapName[g_phase], hint, have, (unsigned long long)actor, pos[0], pos[1], pos[2]);
    memcpy(saved[g_phase], pos, sizeof pos);
    haveS[g_phase] = have;
    if (!have) {
        Log("No player yet. Load into a mission and stand still, then try again.");
        return;
    }
    if (pos[0] == 0.f && pos[1] == 0.f && pos[2] == 0.f)
        Log("Player pos is 0,0,0. The scan still runs, but a real mission position is better.");
    NoteCtor(base);
    if (!g_scanWanted) {
        g_scanWanted = 1;
        if (!CamOk(base)) Log("CAM search started; press the shot key again once it logs done");
    } else if (!CamOk(base) && !g_scanDone)
        Log("CAM search still running, scanned-MB=%u", (unsigned)(g_scanned >> 20));
    LogSib(base);
    LogGame(base);
    LogView();
    ViewObjShot(g_phase);
    MgrShot(base, g_phase, pos);
    LogCam(base, hint, pos, g_phase);
    if (g_phase == 0) {
        size_t priv, mapped;
        ClearCands();
        Walk(actor, pos);
        priv = ScanHeap(pos, actor + 0x110, MEM_PRIVATE);
        mapped = 0;
        if (priv < (64u << 20)) mapped = ScanHeap(pos, actor + 0x110, MEM_MAPPED);
        Log("shot A stored slots=%d (pos=%d height=%d pair=%d matrix=%d near=%d) nearby-objects=%d scanned-private-MB=%u mapped-MB=%u",
            g_n, g_kindN[1], g_kindN[2], g_kindN[3], g_kindN[4], g_kindN[5], g_bn,
            (unsigned)(priv >> 20), (unsigned)(mapped >> 20));
        Log("Now hold the stick RIGHT and press the shot key.");
        g_phase = 1;
        return;
    }
    Reread(g_phase, pos);
    if (g_phase == 1) {
        Log("shot B reread. Now let the stick go STILL and press the shot key.");
        g_phase = 2;
        return;
    }
    Report(saved, haveS);
    g_phase = 0;
}

static int RingOldest(void) { return (g_rn < kRing) ? 0 : g_ri; }

static void Sample(uint64_t base) {
    KiSample* s = &g_ring[g_ri];
    uint64_t actor = 0;
    float pos[4] = {0, 0, 0, 0};
    memset(s, 0, sizeof *s);
    s->ms = GetTickCount();
    if (Player(base, &actor, pos)) {
        s->pos[0] = pos[0];
        s->pos[1] = pos[1];
        s->pos[2] = pos[2];
        ReadAction(actor, s);
    }
    g_ri = (g_ri + 1) % kRing;
    if (g_rn < kRing) g_rn++;
}

static void DumpKi(void) {
    int n = g_rn, i, actC = 0, fileC = 0, motC = 0, kiC = 0, lines = 0;
    int wC[16], mC[8], ktC[6], bitC[4], c83 = 0, c85 = 0;
    memset(wC, 0, sizeof wC);
    memset(mC, 0, sizeof mC);
    memset(ktC, 0, sizeof ktC);
    memset(bitC, 0, sizeof bitC);
    Log("DIAG Ki ring samples=%d (about the last %d s). Press R1 pulse about 10 times, then the Ki log key.",
        n, n > 0 ? (int)((g_ring[(g_ri + kRing - 1) % kRing].ms - g_ring[RingOldest()].ms) / 1000) : 0);
    if (n < 2) {
        Log("Not enough samples yet. Wait a few seconds in a mission.");
        return;
    }
    for (i = 1; i < n; i++) {
        const KiSample* a = &g_ring[(RingOldest() + i - 1) % kRing];
        const KiSample* b = &g_ring[(RingOldest() + i) % kRing];
        int k;
        if (a->act != b->act) actC++;
        if (a->fileAct != b->fileAct) fileC++;
        if (a->motion != b->motion) motC++;
        if (fabsf(a->ki - b->ki) > 1.0f) kiC++;
        for (k = 0; k < 16; k++) if (a->actW[k] != b->actW[k]) wC[k]++;
        for (k = 0; k < 8; k++) if (a->motW[k] != b->motW[k]) mC[k]++;
        for (k = 0; k < 6; k++) if (fabsf(a->kt[k] - b->kt[k]) > 0.05f) ktC[k]++;
        for (k = 0; k < 4; k++) if (a->bits[k] != b->bits[k]) bitC[k]++;
        if (a->k83 != b->k83) c83++;
        if (a->k85 != b->k85) c85++;
    }
    Log("change counts: act=%d file=%d motion=%d ki=%d", actC, fileC, motC, kiC);
    Log("action-object dword changes [0..15]= %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
        wC[0], wC[1], wC[2], wC[3], wC[4], wC[5], wC[6], wC[7],
        wC[8], wC[9], wC[10], wC[11], wC[12], wC[13], wC[14], wC[15]);
    Log("motion+0x300 dword changes [0..7]= %d %d %d %d %d %d %d %d",
        mC[0], mC[1], mC[2], mC[3], mC[4], mC[5], mC[6], mC[7]);
    Log("KiTick +54 +58 +5c +60 +74 +7c changes= %d %d %d %d %d %d  b83=%d b85=%d",
        ktC[0], ktC[1], ktC[2], ktC[3], ktC[4], ktC[5], c83, c85);
    Log("bits ctrl+A8 ctrl+1060 status+48 tick+80 changes= %d %d %d %d", bitC[0], bitC[1], bitC[2], bitC[3]);
    for (i = 1; i < n && lines < 160; i++) {
        const KiSample* a = &g_ring[(RingOldest() + i - 1) % kRing];
        const KiSample* b = &g_ring[(RingOldest() + i) % kRing];
        int interesting = a->act != b->act || a->fileAct != b->fileAct || a->motion != b->motion
            || fabsf(a->ki - b->ki) > 1.0f || a->k83 != b->k83 || a->k85 != b->k85;
        int k;
        if (!interesting) {
            for (k = 0; k < 16; k++) if (wC[k] >= 4 && wC[k] <= 40 && a->actW[k] != b->actW[k]) interesting = 1;
            for (k = 0; k < 8; k++) if (mC[k] >= 4 && mC[k] <= 40 && a->motW[k] != b->motW[k]) interesting = 1;
            for (k = 0; k < 6; k++) if (ktC[k] >= 2 && ktC[k] <= 80 && fabsf(a->kt[k] - b->kt[k]) > 0.05f) interesting = 1;
            for (k = 0; k < 4; k++) if (bitC[k] >= 2 && bitC[k] <= 80 && a->bits[k] != b->bits[k]) interesting = 1;
        }
        if (!interesting) continue;
        lines++;
        Log("t+%ums act %08X->%08X mot %u->%u ki %.1f->%.1f kt54 %.2f->%.2f kt58 %.2f->%.2f kt5c %.2f->%.2f kt60 %.2f->%.2f kt74 %.2f->%.2f kt7c %.2f->%.2f b83 %u->%u b85 %u->%u bits %08X %08X %08X %08X",
            b->ms - g_ring[RingOldest()].ms, a->act, b->act, a->motion, b->motion, a->ki, b->ki,
            a->kt[0], b->kt[0], a->kt[1], b->kt[1], a->kt[2], b->kt[2], a->kt[3], b->kt[3], a->kt[4], b->kt[4], a->kt[5], b->kt[5],
            a->k83, b->k83, a->k85, b->k85, b->bits[0], b->bits[1], b->bits[2], b->bits[3]);
    }
    Log("Ki lines written=%d. A field that changes about 20 times across 10 pulses is the one to keep.", lines);
}

static uint8_t g_mgrSnap[3][0x800];
static int g_mgrLen[3];
static uint64_t g_mgrPtr[3];
static float g_mgrPlayer[3][3];

static void EyeLine(int phase) {
    float e[3], dx, dy, dz, horiz, dist;
    const float* p = g_mgrPlayer[phase];
    char name = g_snapName[phase];
    if (g_mgrLen[phase] < 0x4C) {
        Log("EYE %c missing", name);
        return;
    }
    memcpy(e, g_mgrSnap[phase] + 0x40, 12);
    if (!Fin3(e) || !Fin3(p)) {
        Log("EYE %c not finite", name);
        return;
    }
    dx = e[0] - p[0];
    dy = e[1] - p[1];
    dz = e[2] - p[2];
    horiz = sqrtf(dx * dx + dz * dz);
    dist = sqrtf(dx * dx + dy * dy + dz * dz);
    Log("EYE %c xyz=%.4f %.4f %.4f height=%.2f horiz=%.2f dist=%.2f",
        name, e[0], e[1], e[2], dy, horiz, dist);
}

static void BasisLine(const char* tag, int off, int lim) {
    float a[4], b[4], c[4];
    if (off + 16 > lim) {
        Log("BASIS %s missing", tag);
        return;
    }
    memcpy(a, g_mgrSnap[0] + off, 16);
    memcpy(b, g_mgrSnap[1] + off, 16);
    memcpy(c, g_mgrSnap[2] + off, 16);
    Log("BASIS %s +%03X A=%.4f %.4f %.4f %.4f B=%.4f %.4f %.4f %.4f C=%.4f %.4f %.4f %.4f",
        tag, off, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], c[0], c[1], c[2], c[3]);
}

static int SameFloat(int earlier, int off) {
    return memcmp(g_mgrSnap[0] + earlier, g_mgrSnap[0] + off, 4) == 0
        && memcmp(g_mgrSnap[1] + earlier, g_mgrSnap[1] + off, 4) == 0
        && memcmp(g_mgrSnap[2] + earlier, g_mgrSnap[2] + off, 4) == 0;
}

static int FovBand(float x) {
    if (x >= 20.f && x <= 110.f) return 1;
    if (x >= 0.40f && x <= 1.50f) {
        if (fabsf(x - 0.5f) < 0.02f || fabsf(x - 1.0f) < 0.02f) return 0;
        return 2;
    }
    return 0;
}

static void MgrFov(int lim) {
    int off, n = 0;
    for (off = 0; off + 4 <= lim && n < 16; off += 4) {
        float a, b, c;
        int ba, bb, bc;
        memcpy(&a, g_mgrSnap[0] + off, 4);
        memcpy(&b, g_mgrSnap[1] + off, 4);
        memcpy(&c, g_mgrSnap[2] + off, 4);
        if (!Fin(a) || !Fin(b) || !Fin(c)) continue;
        if (fabsf(a - b) > 0.05f || fabsf(b - c) > 0.05f) continue;
        ba = FovBand(a);
        bb = FovBand(b);
        bc = FovBand(c);
        if (!ba || ba != bb || ba != bc) continue;
        Log("FOV +%03X A=%.4f B=%.4f C=%.4f band=%s", off, a, b, c, ba == 1 ? "deg" : "rad");
        n++;
    }
    Log("FOV stable=%d", n);
}

static void MgrDiff(void) {
    int off, n = 0, skipped = 0;
    int lim = g_mgrLen[0];
    Log("MGR diff ptr A=%llx B=%llx C=%llx",
        (unsigned long long)g_mgrPtr[0], (unsigned long long)g_mgrPtr[1], (unsigned long long)g_mgrPtr[2]);
    if (g_mgrLen[1] < lim) lim = g_mgrLen[1];
    if (g_mgrLen[2] < lim) lim = g_mgrLen[2];
    EyeLine(0);
    EyeLine(1);
    EyeLine(2);
    if (lim < 16) {
        Log("MGR diff skipped, a shot had no manager");
        return;
    }
    BasisLine("axis70", 0x70, lim);
    BasisLine("axis90", 0x90, lim);
    MgrFov(lim);
    for (off = 0; off + 4 <= lim; off += 4) {
        float a, b, c, dAB, dBC;
        int e, copy = 0;
        if (off == 0x40 || off == 0x44 || off == 0x48) continue;
        if (off >= 0x70 && off < 0xA0) continue;
        memcpy(&a, g_mgrSnap[0] + off, 4);
        memcpy(&b, g_mgrSnap[1] + off, 4);
        memcpy(&c, g_mgrSnap[2] + off, 4);
        if (!Fin(a) || !Fin(b) || !Fin(c)) continue;
        dAB = fabsf(a - b);
        dBC = fabsf(b - c);
        if (dAB < 0.05f && dBC < 0.05f) continue;
        if (dAB > 100000.f || dBC > 100000.f) continue;
        for (e = 0; e + 4 <= off; e += 4) {
            if (SameFloat(e, off)) { copy = 1; break; }
        }
        if (copy) { skipped++; continue; }
        Log("MGR +%03X A=%.4f B=%.4f C=%.4f dAB=%.4f dBC=%.4f", off, a, b, c, dAB, dBC);
        if (++n >= 48) {
            Log("MGR diff truncated");
            Log("MGR movers=%d copies-skipped=%d", n, skipped);
            return;
        }
    }
    Log("MGR movers=%d copies-skipped=%d", n, skipped);
}

static void LogOrbit(uint64_t base) {
    uint64_t mgr = 0, begin = 0, end = 0, cam = 0, tag = 0;
    float yaw = 0.f, pitch = 0.f, dist = 0.f, eye[3] = {0.f, 0.f, 0.f};
    if (!Grva(kCamMgr) || !Rd(base + Grva(kCamMgr), &mgr, 8) || mgr < 0x10000) {
        Log("ORBIT mgr null");
        return;
    }
    if (!Rd((uintptr_t)(mgr + 8), &begin, 8) || !Rd((uintptr_t)(mgr + 0x10), &end, 8)
        || end < begin + 8 || (end - begin) > 0x2000
        || !Rd((uintptr_t)(end - 8), &cam, 8) || cam < 0x10000) {
        Log("ORBIT no camera list mgr=%llx", (unsigned long long)mgr);
        return;
    }
    Rd((uintptr_t)(cam + 0x58), &tag, 8);
    Rd((uintptr_t)(cam + 0x290), &yaw, 4);
    Rd((uintptr_t)(cam + 0x294), &pitch, 4);
    Rd((uintptr_t)(cam + 0x2f8), &dist, 4);
    Rd((uintptr_t)(cam + 0x310), eye, 12);
    Log("ORBIT cam=%llx tag-rva=%llx yaw=%.4f pitch=%.4f dist=%.2f eye=%.1f %.1f %.1f",
        (unsigned long long)cam, (unsigned long long)(tag >= base ? tag - base : 0),
        yaw, pitch, dist, eye[0], eye[1], eye[2]);
}

static __forceinline void MgrShotReset(int phase, const float* player) {
    g_mgrLen[phase] = 0;
    g_mgrPtr[phase] = 0;
    memset(g_mgrSnap[phase], 0, 0x800);
    memset(g_mgrPlayer[phase], 0, sizeof g_mgrPlayer[phase]);
    if (player) memcpy(g_mgrPlayer[phase], player, 12);
}

static __forceinline void MgrShotCopy(const uint64_t& mgr, int phase) {
    for (g_mgrLen[phase] = 0; g_mgrLen[phase] + 0x40 <= 0x800; g_mgrLen[phase] += 0x40) {
        if (!Rd((uintptr_t)(mgr + g_mgrLen[phase]), g_mgrSnap[phase] + g_mgrLen[phase], 0x40)) break;
    }
}

static __forceinline void MgrShotLens(int phase) {
    if (g_mgrLen[phase] >= 0x180) {
        float fov = 0.f, aspect = 0.f;
        memcpy(&fov, g_mgrSnap[phase] + 0x178, 4);
        memcpy(&aspect, g_mgrSnap[phase] + 0x17c, 4);
        Log("LENS %c fov=%.4f rad aspect=%.4f", g_snapName[phase], fov, aspect);
    }
}

static void MgrShot(uint64_t base, int phase, const float* player) {
    uint64_t mgr = 0, vt = 0;
    if (phase < 0 || phase > 2) return;
    MgrShotReset(phase, player);
    if (!Grva(kCamMgr) || !Rd(base + Grva(kCamMgr), &mgr, 8) || mgr < 0x10000) {
        Log("MGR null");
        return;
    }
    g_mgrPtr[phase] = mgr;
    Rd((uintptr_t)mgr, &vt, 8);
    Log("MGR addr=%llx vt-rva=%llx", (unsigned long long)mgr,
        (unsigned long long)(vt >= base ? vt - base : 0));
    MgrShotCopy(mgr, phase);
    Log("MGR bytes=%d", g_mgrLen[phase]);
    EyeLine(phase);
    MgrShotLens(phase);
    LogOrbit(base);
    if (phase == 2) MgrDiff();
}

static void LogView(void) {
    uint64_t calls = 0, goodN = 0, th = 0;
    uint64_t q10 = 0, q18 = 0, q20 = 0, q28 = 0;
    float f10[2], f18[2], f20[2], f28[2];
    if (!g_viewStub) {
        Log("VIEW hook off");
        return;
    }
    memcpy(&calls, g_viewStub + 200, 8);
    memcpy(&goodN, g_viewStub + 208, 8);
    memcpy(&th, g_viewStub + 160, 8);
    memcpy(&q10, g_viewStub + 168, 8);
    memcpy(&q18, g_viewStub + 176, 8);
    memcpy(&q20, g_viewStub + 184, 8);
    memcpy(&q28, g_viewStub + 192, 8);
    memcpy(f10, &q10, 8);
    memcpy(f18, &q18, 8);
    memcpy(f20, &q20, 8);
    memcpy(f28, &q28, 8);
    Log("VIEW calls=%llu nonzero=%llu this=%llx",
        (unsigned long long)calls, (unsigned long long)goodN, (unsigned long long)th);
    Log("VIEW f10=%.4f %.4f f18=%.4f %.4f f20=%.4f %.4f f28=%.4f %.4f",
        f10[0], f10[1], f18[0], f18[1], f20[0], f20[1], f28[0], f28[1]);
    memset(g_viewStub + 200, 0, 16);
}

static uint8_t g_viewObj[3][0x300];
static int g_viewObjLen[3];
static uint64_t g_viewObjPtr[3];

static __forceinline void ViewObjClampLim(int& lim) {
    if (g_viewObjLen[1] < lim) lim = g_viewObjLen[1];
    if (g_viewObjLen[2] < lim) lim = g_viewObjLen[2];
}

static __forceinline void ViewObjLogPtrs(void) {
    Log("VIEW obj ptr A=%llx B=%llx C=%llx",
        (unsigned long long)g_viewObjPtr[0], (unsigned long long)g_viewObjPtr[1],
        (unsigned long long)g_viewObjPtr[2]);
}

static __forceinline void ViewObjLoad(int off, float& a, float& b, float& c) {
    memcpy(&a, g_viewObj[0] + off, 4);
    memcpy(&b, g_viewObj[1] + off, 4);
    memcpy(&c, g_viewObj[2] + off, 4);
}

static __forceinline void ViewObjDeltas(const float& a, const float& b, const float& c, float& dAB, float& dBC) {
    dAB = fabsf(a - b);
    dBC = fabsf(b - c);
}

static void ViewObjDiff(void) {
    int off, n = 0;
    int lim = g_viewObjLen[0];
    ViewObjClampLim(lim);
    ViewObjLogPtrs();
    if (lim < 16) {
        Log("VIEW obj movers=0");
        return;
    }
    for (off = 0; off + 4 <= lim; off += 4) {
        float a, b, c, dAB, dBC;
        ViewObjLoad(off, a, b, c);
        if (!Fin(a) || !Fin(b) || !Fin(c)) continue;
        ViewObjDeltas(a, b, c, dAB, dBC);
        if (dAB < 0.05f && dBC < 0.05f) continue;
        if (dAB > 100000.f || dBC > 100000.f) continue;
        Log("VIEW obj +%03X A=%.4f B=%.4f C=%.4f dAB=%.4f dBC=%.4f", off, a, b, c, dAB, dBC);
        if (++n >= 16) {
            Log("VIEW obj truncated");
            Log("VIEW obj movers=%d", n);
            return;
        }
    }
    Log("VIEW obj movers=%d", n);
}

static void ViewObjShot(int phase) {
    uint64_t th = 0;
    int n;
    if (phase < 0 || phase > 2) return;
    g_viewObjLen[phase] = 0;
    g_viewObjPtr[phase] = 0;
    memset(g_viewObj[phase], 0, 0x300);
    if (!g_viewStub) {
        Log("VIEW obj hook off");
        return;
    }
    memcpy(&th, g_viewStub + 160, 8);
    g_viewObjPtr[phase] = th;
    if (th < 0x10000) {
        Log("VIEW obj this=0");
        return;
    }
    for (n = 0; n + 0x40 <= 0x300; n += 0x40) {
        if (!Rd((uintptr_t)(th + n), g_viewObj[phase] + n, 0x40)) break;
        g_viewObjLen[phase] = n + 0x40;
    }
    Log("VIEW obj this=%llx bytes=%d", (unsigned long long)th, g_viewObjLen[phase]);
    if (phase == 2) ViewObjDiff();
}

static uint64_t CtorSlot(void) {
    uint64_t v = 0;
    if (!g_ctorStub) return 0;
    memcpy(&v, g_ctorStub + kCtorSlot, 8);
    return v;
}

static void NoteCtor(uint64_t base) {
    static uint64_t last = 0;
    static int n = 0;
    uint64_t c = CtorSlot();
    uint64_t prev;
    if (!c || c == last) return;
    last = c;
    n++;
    Log("CAM ctor this=%llx n=%d", (unsigned long long)c, n);
    prev = g_cam;
    g_cam = c;
    if (!CamOk(base)) g_cam = prev;
}

static void EmitRipStore(uint8_t* stub, int* n, uint8_t modrm, int slot) {
    int at = *n;
    int32_t disp;
    stub[at] = 0x48;
    stub[at + 1] = 0x89;
    stub[at + 2] = modrm;
    disp = slot - (at + 7);
    memcpy(stub + at + 3, &disp, 4);
    *n = at + 7;
}

// mov [rip -> stub+kCtorSlot], rcx; then the constructor's own first bytes
static int HookCtor(uint64_t base) {
    if (!base || g_ctorStub || g_ctorTries) return 0;
    g_ctorTries = 1;
    if (!Grva(kCamCtor)) { Log("CAM ctor: game address not found on this build - not hooked"); return 0; }  // #anybuild
    uint8_t* site = (uint8_t*)(base + Grva(kCamCtor));
    if (!HeadMatches("CAM ctor", "", site, kCtorHead, sizeof kCtorHead)) return 0;
    uint8_t* stub = AllocStub("CAM ctor", kCtorStubSize);
    if (!stub) return 0;
    int n = 0;
    EmitRipStore(stub, &n, 0x0D, kCtorSlot);
    EmitTail(stub, n, kCtorHead, sizeof kCtorHead, (uint64_t)site + sizeof kCtorHead);
    if (!PatchJmp("CAM ctor", site, sizeof kCtorHead, stub, kCtorStubSize)) return 0;
    g_ctorStub = stub;
    Log("CAM ctor hook on. rva 3b4288");
    return 1;
}

// VIEW stub, first part: store the view object's +0x10; when non-null also store the object itself and count it (split #162529)
static __forceinline void ViewEmitFirst(uint8_t* stub, int& n, int32_t& rel) {
    stub[n++] = 0x48; stub[n++] = 0x8B; stub[n++] = 0x41; stub[n++] = 0x10;
    EmitRipStore(stub, &n, 0x05, 168);
    stub[n++] = 0x48; stub[n++] = 0x85; stub[n++] = 0xC0;
    stub[n++] = 0x74;
    stub[n++] = 14;
    EmitRipStore(stub, &n, 0x0D, 160);
    stub[n++] = 0xF0; stub[n++] = 0x48; stub[n++] = 0xFF; stub[n++] = 0x05;
    rel = 208 - (n + 4);
    memcpy(stub + n, &rel, 4);
    n += 4;
}

// VIEW stub, second part: store +0x18, +0x20, +0x28 and count the call (split #162529)
static __forceinline void ViewEmitRest(uint8_t* stub, int& n, int32_t& rel) {
    stub[n++] = 0x48; stub[n++] = 0x8B; stub[n++] = 0x41; stub[n++] = 0x18;
    EmitRipStore(stub, &n, 0x05, 176);
    stub[n++] = 0x48; stub[n++] = 0x8B; stub[n++] = 0x41; stub[n++] = 0x20;
    EmitRipStore(stub, &n, 0x05, 184);
    stub[n++] = 0x48; stub[n++] = 0x8B; stub[n++] = 0x41; stub[n++] = 0x28;
    EmitRipStore(stub, &n, 0x05, 192);
    stub[n++] = 0xF0; stub[n++] = 0x48; stub[n++] = 0xFF; stub[n++] = 0x05;
    rel = 200 - (n + 4);
    memcpy(stub + n, &rel, 4);
    n += 4;
}

static int HookView(uint64_t base) {
    uint8_t* site;
    uint8_t* stub;
    int n = 0;
    int32_t rel;
    if (!base || g_viewStub || g_viewTries) return 0;
    g_viewTries = 1;
    if (!Grva(kViewFn)) { Log("VIEW: game address not found on this build - not hooked"); return 0; }  // #anybuild
    site = (uint8_t*)(base + Grva(kViewFn));
    if (!HeadMatches("VIEW", "", site, kViewHead, sizeof kViewHead)) return 0;
    stub = AllocStub("VIEW", kViewStubSize);
    if (!stub) return 0;
    memset(stub, 0, kViewStubSize);
    ViewEmitFirst(stub, n, rel);
    ViewEmitRest(stub, n, rel);
    n = EmitTail(stub, n, kViewHead, sizeof kViewHead, (uint64_t)site + sizeof kViewHead);
    if (!PatchJmp("VIEW", site, sizeof kViewHead, stub, kViewStubSize)) return 0;
    g_viewStub = stub;
    Log("VIEW hook on. rva 9fd530");
    return 1;
}

void InstallDiagHooks(uint64_t base) {
    HookCtor(base);
    HookView(base);
}

void DiagWatchCamera(uint64_t base) { NoteCtor(base); }

void DiagSearchStep(uint64_t base) {
    if (g_scanWanted) ScanCamSlice(base, (size_t)128 << 20);
}

void DiagKeys(uint64_t base) {
    // Both keys are off until the player sets one ([Hotkey] in manifest.ini, read by the Input tool: only while the game is in front).
    static int bound;
    static int32_t shotKey, kiKey;
    static uint32_t shots, dumps;
    const N3InputApi* in = N3InputGet();
    const char* why = N3InputWhy();
    if (why) Log("DIAG: %s", why);
    if (in && !bound) {
        bound = 1;
        shotKey = in->bind("CamKi", CAMKI_INI_SECTION, CAMKI_KEY_DIAG_SHOT);
        kiKey = in->bind("CamKi", CAMKI_INI_SECTION, CAMKI_KEY_DIAG_KI);
    }
    if (in) {
        const uint32_t s = in->pressed(shotKey), k = in->pressed(kiKey);
        if (s != shots) Shot(base);
        if (k != dumps) DumpKi();
        shots = s;
        dumps = k;
    }
    Sample(base);
}

void DiagHeartbeat(uint64_t base) {
    uint64_t actor = 0;
    float pos[4] = {0, 0, 0, 0};
    const int have = Player(base, &actor, pos);
    KiSample tmp;
    memset(&tmp, 0, sizeof tmp);
    if (have) ReadAction(actor, &tmp);
    Log("alive shot-next=%c samples=%d player=%d pos=%.2f %.2f %.2f act=%08X ki=%.1f cam=%llx",
        g_snapName[g_phase], g_rn, have, pos[0], pos[1], pos[2], tmp.act, tmp.ki, (unsigned long long)g_cam);
}
