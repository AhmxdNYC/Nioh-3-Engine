// forms_face.inc - seal yaw watch and facing (bosslog.cpp 2085-3075).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// human #61219: the game rewrites the seal's facing rows (+0x120..) every frame with its spawn offset (-48/-28 deg), over our turn.
// [Spirit] YawWatch=N (default 3): for the first N forms, DR2 write watch on the seal's fwd.x dword (+0x140) on every thread for 0.4 s;
// each distinct writer (RIP + 6 unwound frames, + rows yaw after the write) is logged once -> the code that owns the yokai's yaw.
std::atomic<int> g_ywLeft{3};
std::atomic<int> g_fhFaceComp{1};  // [Spirit] FormFaceComp: turn the seal's movement-component yaw (the real facing source)
struct YwHit { uint64_t fr[7]; float yaw; LONG cnt; uint64_t rbx, rdi; };
YwHit g_ywHits[24];
volatile LONG g_ywN = 0, g_ywBusy = 0;
volatile uint64_t g_ywAddr = 0;
PVOID g_ywVeh = nullptr;
LONG CALLBACK YwVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    if (!(c->Dr6 & 4)) return EXCEPTION_CONTINUE_SEARCH;
    // human #122102 (fatal 0x80000004 at Nioh3+0x59624, 00:23:26 right after a YawWatch window): a thread the disarm pass missed kept Dr2 armed;
    // its next write trapped after g_ywAddr was cleared and nobody handled it. A stray Dr2 hit now disarms this thread and continues.
    if (!g_ywAddr) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr2 = 0; c->Dr7 &= ~((3ull << 4) | (0xFull << 24)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const uint64_t rip = c->Rip;
    LONG n = g_ywN;
    for (LONG i = 0; i < n && i < 24; ++i) if (g_ywHits[i].fr[0] == rip) { InterlockedIncrement(&g_ywHits[i].cnt); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const LONG i = InterlockedIncrement(&g_ywN) - 1;
    if (i < 24) {
        YwHit& h = g_ywHits[i];
        h.cnt = 1;
        h.rbx = c->Rbx; h.rdi = c->Rdi;  // param_1 of the game writers (+359624: RBX, +37BCFF: RDI); component = [param_1+0x30]
        float f[3] = {};
        h.yaw = Copy(f, g_ywAddr, 12) ? std::atan2(f[0], f[2]) * 57.29578f : 999.f;
        CONTEXT k = *c;
        for (int fi = 0; fi < 7; ++fi) h.fr[fi] = 0;
        for (int fi = 0; fi < 7; ++fi) {
            h.fr[fi] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
            else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
            if (!k.Rip) break;
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static int YwSetAll(bool on, uint64_t a) {
    const codepatch::FreezeGuard freeze;  // a patch writer in another DLL may be suspending threads too
    if (!freeze) return -1;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{}; te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~((3ull << 4) | (0xFull << 24));
                if (on) { c.Dr2 = a; c.Dr7 |= (1ull << 4) | (1ull << 24) | (3ull << 26); }  // L2; RW2=write; LEN2=4 bytes
                else c.Dr2 = 0;
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
// YwThread helpers (split #162736)
static __forceinline void YwFrameText(const YwHit& h, char (&fr)[256], int& o) {
    for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
        const uint64_t x = h.fr[k];
        if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
        else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x);
    }
}
DWORD WINAPI YwThread(LPVOID) {
    const uint64_t a = g_ywAddr;
    if (!g_ywVeh) g_ywVeh = AddVectoredExceptionHandler(1, &YwVeh);
    InterlockedExchange(&g_ywN, 0);
    const int n = YwSetAll(true, a);
    Sleep(400);
    YwSetAll(false, a);
    const LONG hits = g_ywN;
    Log("YawWatch: seal fwd.x %llX watched on %d threads for 0.4 s, %ld distinct writers", (unsigned long long)a, n, hits);
    for (LONG i = 0; i < hits && i < 24; ++i) {
        const YwHit& h = g_ywHits[i];
        char fr[256]; int o = 0; fr[0] = 0;
        YwFrameText(h, fr, o);
        Log("YawWatch writer #%ld x%ld yaw after first write %.1f rip+stack:%s", i, h.cnt, h.yaw, fr);
        if (!(h.fr[0] >= g_base && h.fr[0] < g_base + 0x8000000)) continue;
        const uint64_t seal = a - 0x140;
        for (int r = 0; r < 2; ++r) {
            const uint64_t pp = r ? h.rdi : h.rbx;
            uint64_t p0 = 0, comp = 0, vt = 0;
            if (!Rd(pp, p0) || p0 != seal || !Rd(pp + 0x30, comp) || !Rd(comp, vt)) continue;
            uint64_t v[8] = {};
            for (int k = 0; k < 8; ++k) { uint64_t fn = 0; Rd(vt + 0x280 + k * 8, fn); v[k] = fn >= g_base && fn < g_base + 0x8000000 ? fn - g_base : fn; }
            Log("YawComp: %s=param %llX -> comp [+30] %llX vt +%llX; vt+280..2B8: %llX %llX %llX %llX %llX %llX %llX %llX", r ? "rdi" : "rbx",
                (unsigned long long)pp, (unsigned long long)comp, (unsigned long long)(vt - g_base), (unsigned long long)v[0], (unsigned long long)v[1],
                (unsigned long long)v[2], (unsigned long long)v[3], (unsigned long long)v[4], (unsigned long long)v[5], (unsigned long long)v[6], (unsigned long long)v[7]);
            for (int so = 0; so < 0x1000; so += 8) { uint64_t q = 0; if (Rd(seal + so, q) && q == pp) Log("YawComp: seal+%X points at param", so); }
            for (int so = 0; so < 0x1000; so += 8) { uint64_t q = 0; if (Rd(seal + so, q) && q == comp) Log("YawComp: seal+%X points at comp", so); }
            float m[3] = {}; Copy(m, seal + 0x140, 12);
            const float rowyaw = std::atan2(m[0], m[2]) * 57.29578f;
            for (int o = 0; o + 16 <= 0x400; o += 4) {
                float q[4] = {}; if (!Copy(q, comp + o, 16)) break;
                const float n2 = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
                if (n2 < 0.98f || n2 > 1.02f) continue;
                if (std::fabs(q[0]) < 0.05f && std::fabs(q[2]) < 0.05f && std::fabs(q[1]) > 0.01f)
                    Log("YawComp: comp+%X yaw quat (%.3f %.3f %.3f %.3f) yaw %.1f (rows %.1f)", o, q[0], q[1], q[2], q[3], 2.f * std::atan2(q[1], q[3]) * 57.29578f, rowyaw);
            }
            for (int o = 0; o + 12 <= 0x400; o += 4) {
                float q[3] = {}; if (!Copy(q, comp + o, 12)) break;
                if (std::fabs(q[0] - m[0]) < 1e-3f && std::fabs(q[1] - m[1]) < 1e-3f && std::fabs(q[2] - m[2]) < 1e-3f) Log("YawComp: comp+%X = fwd row", o);
            }
            for (int o = 0; o < 0x400; o += 4) { float y = 0; if (Copy(&y, comp + o, 4) && std::fabs(y) > 0.01f && std::fabs(y) < 6.3f && std::fabs(y * 57.29578f - rowyaw) < 0.3f) Log("YawComp: comp+%X = yaw radians %.3f", o, y); }
            break;
        }
    }
    g_ywAddr = 0;
    InterlockedExchange(&g_ywBusy, 0);
    return 0;
}
void YwArm(uint64_t seal) {
    if (g_ywLeft.load() <= 0 || !seal || InterlockedCompareExchange(&g_ywBusy, 1, 0) != 0) return;
    g_ywLeft.fetch_sub(1);
    g_ywAddr = seal + 0x140;
    HANDLE t = CreateThread(nullptr, 0, &YwThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else { g_ywAddr = 0; InterlockedExchange(&g_ywBusy, 0); }
}
// pc #54959: [Spirit] SlotProbe=1 - for 3 s after the FormSlot0 apply, sample the player's first kind-0 slot (and the seal's kind-0 slot for
// contrast) every ~10 ms on a side thread: state [slot+18] (0 idle 1 requested 2/3/4 building 5 = no asset), +2F8 staged, +2F9 defer, +40 staged
// id, +20 cached id, +48 asset key (from 406668), +10 live resource, +328 visual handle; a line on every change. Plus 406668([G+58], id) with
// G = [+45B9E30] (the part/asset DB lookup 3FD610 uses at +3FE11F) for the seal id and the player's original kind-0 id: rax 0 => state 5, nothing loads.
std::atomic<int> g_spMode{0};
std::atomic<uint64_t> g_spSealSlot{0};
std::atomic<uint32_t> g_spOrigId{0};
volatile LONG g_spBusy = 0;
uint64_t SpLookup(uint32_t id, uint32_t* key0) {
    uint64_t g = 0, db = 0;
    *key0 = 0;
    const uintptr_t fn = GFn(Grva(0x406668), "spirit lookup 406668 (game address not found)");
    if (!fn || !Grva(kDataDbGlobal) || !Rd(GameAt(Grva(kDataDbGlobal)), g) || !g || !Rd(g + 0x58, db) || !db) return 0;
    uint64_t r = 0;
    __try {
        r = ((uint64_t(*)(uint64_t, uint32_t))fn)(db, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
    if (r) Rd(r + 0x3C, *key0);
    return r;
}
void SpLookupLog(const char* tag) {
    const uint32_t ids[2] = {g_fs0Id.load(), g_spOrigId.load()};
    for (int i = 0; i < 2; ++i) {
        if (!ids[i] || ids[i] == 0xFFFFFFFF) continue;
        uint32_t k = 0;
        const uint64_t r = SpLookup(ids[i], &k);
        Log("SlotProbe %s 406668(DB, %s id %X) = %llX%s key[+3C]=%X t=%.3f", tag, i ? "player orig" : "seal", ids[i], (unsigned long long)r,
            r == 0 ? " NULL -> state 5 (asset not in DB)" : r == 1 ? " (fault)" : "", k, Now());
    }
}
struct SpSnap { uint32_t st, v40, v20, v48; uint8_t f8, f9; uint64_t p10, p328; };
bool SpRead(uint64_t slot, SpSnap& s) {
    s = {};
    return slot && Rd(slot + 0x18, s.st) && Rd(slot + 0x40, s.v40) && Rd(slot + 0x20, s.v20) && Rd(slot + 0x48, s.v48) && Rd(slot + 0x2F8, s.f8) &&
           Rd(slot + 0x2F9, s.f9) && Rd(slot + 0x10, s.p10) && Rd(slot + 0x328, s.p328);
}
// SpThread helpers (split #163430)
static __forceinline void SpObjDump(const uint64_t (&slots)[2], const char* (&nm)[2]) {   // ally #55089: the player slot commits a new 40244A obj but the body stays human - dump both slot objects (player vs seal) to diff
    for (int i = 0; i < 2; ++i) {
        uint64_t o = 0;
        if (!slots[i] || !Rd(slots[i] + 0x10, o) || !o) { Log("SlotProbe OBJ %s [slot+10]=0", nm[i]); continue; }
        char h[0x40 * 3 + 4];
        for (uint64_t off = 0; off < 0x400; off += 0x40) {
            Hex(h, sizeof(h), o + off, 0x40);
            Log("SlotProbe OBJ %s %llX+%03llX %s", nm[i], (unsigned long long)o, (unsigned long long)off, h);
        }
    }
}
DWORD WINAPI SpThread(LPVOID) {
    const uint64_t slots[2] = {g_fs0FirstK0.load(), g_spSealSlot.load()};
    const char* nm[2] = {"PLAYER", "SEAL"};
    SpSnap last[2];
    bool have[2] = {false, false};
    int lines = 0;
    const double t0 = Now();
    Log("SlotProbe start player slot=%llX seal slot=%llX seal id=%X player orig id=%X t=%.3f", (unsigned long long)slots[0], (unsigned long long)slots[1],
        g_fs0Id.load(), g_spOrigId.load(), t0);
    SpLookupLog("start");
    int samples = 0, st5 = 0;
    while (Now() - t0 < 3.0) {
        for (int i = 0; i < 2; ++i) {
            SpSnap s;
            if (!SpRead(slots[i], s)) continue;
            if (i == 0) { ++samples; if (s.st == 5) ++st5; }
            if (!have[i] || memcmp(&s, &last[i], sizeof(s)) != 0) {
                if (++lines <= 250)
                    Log("SlotProbe %s slot=%llX state[+18]=%u +2F8=%u +2F9=%u +40=%X +20=%X +48=%X +10=%llX +328=%llX dt=%.3f", nm[i], (unsigned long long)slots[i],
                        s.st, s.f8, s.f9, s.v40, s.v20, s.v48, (unsigned long long)s.p10, (unsigned long long)s.p328, Now() - t0);
                last[i] = s;
                have[i] = true;
            }
        }
        Sleep(10);
    }
    SpLookupLog("end");
    {
        SpObjDump(slots, nm);
    }
    Log("SlotProbe done: %d player samples, %d in state 5, final player state=%u +40=%X +10=%llX lines=%d", samples, st5, last[0].st, last[0].v40,
        (unsigned long long)last[0].p10, lines);
    InterlockedExchange(&g_spBusy, 0);
    return 0;
}
void SpArm() {
    if (!g_spMode.load() || InterlockedCompareExchange(&g_spBusy, 1, 0) != 0) return;
    HANDLE t = CreateThread(nullptr, 0, &SpThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_spBusy, 0);
}
// HkPpF3D78 helpers (split #164821)
static __forceinline void HfCapture(const uint64_t slot, const uint32_t id, const uint64_t chr, const int m, const bool leftAgain) {  // human #61869: forms OFF = no capture
    if (leftAgain) {
        g_fs0CapLeftT = g_fkLeftT;
        g_fs0CapChr.store(chr);
    }
    g_fs0Id.store(id);
    g_spSealSlot.store(slot);
    g_fs0CapT = Now();
    g_fs0Active.store(1);
    Log("FormSlot0 CAPTURE seal chr=%llX kind-0 id=%X mode=%d (player slots known %ld, first kind-0 %llX) t=%.3f", (unsigned long long)chr, id, m,
        g_fs0N, (unsigned long long)g_fs0FirstK0.load(), g_fs0CapT);
}
static __forceinline void HfSwapLog(uint32_t& id, const uint32_t nid, const uint32_t to, const uint64_t slot, const uint32_t kind, const int m) {
    InterlockedIncrement(nid == to ? &g_fs0Swaps : &g_fs0Clears);
    if (InterlockedIncrement(&g_fs0Lines) <= 300)
        Log("FormSlot0 player slot=%llX kind=%X id %X -> %X (mode %d) t=%.3f", (unsigned long long)slot, kind, id, nid, m, Now());
    id = nid;
}
uint64_t HkPpF3D78(uint64_t slot, uint32_t id, uint64_t chr, uint64_t r9) {
    if (g_swMode.load() && id != 0xFFFFFFFF && chr) {
        static bool bootArmed = false;
        uint32_t kind = 0xFFFFFFFF, key = 0;
        Rd(slot, kind);
        Rd(chr, key);
        if (!bootArmed && kind == 0 && (key >> 4) == 0x64) { bootArmed = true; SwArm(slot, "boot"); }
    }
    if (g_ppOn.load()) PpLogF3(slot, id, chr, r9, (uint64_t)_ReturnAddress());
    if (const int m = g_fs0Mode.load(); m && chr) {
        uint32_t kind = 0xFFFFFFFF;
        Rd(slot, kind);
        // human #58838: a dead seal's chr address is reused by other actors (A9F39 2.6 s after a 30744 ghost exit) - only a capture
        // right after a seal spawn hit is a core use (every real capture lands <0.1 s after it); a stale one hid+locked the player 25 s
        const bool fresh = g_fkSealT >= 0 && Now() - g_fkSealT < g_fs0FreshSec.load();
        if (fresh && (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load())) {
            // ally #57758: a fresh LEFT spawn hit on a reused chr address is a new use - capture it again (once per spawn hit)
            const bool leftAgain = chr == g_fkLeftChr.load() && g_fkLeftT > g_fs0CapLeftT;
            if (ScOn() && kind == 0 && id != 0xFFFFFFFF && ((chr != g_fs0DoneChr.load() && g_fs0CapChr.exchange(chr) != chr) || leftAgain)) {
                HfCapture(slot, id, chr, m, leftAgain);
            }
        } else if (chr == FkPlayer()) {
            Fs0Note(slot, kind, chr);
            if (const uint32_t to = g_fs0Id.load(); to && g_fs0Active.load() && m != 9) {  // 9 = capture only (pc2 FormHide control: no player swap)
                uint32_t nid = id;
                if (kind == 0 && slot == g_fs0FirstK0.load()) {
                    nid = to;
                    if (id != to && id != 0xFFFFFFFF) g_spOrigId.store(id);
                }
                else if (m == 2 && (kind <= 3 || kind == 0xD || kind == 0xE)) nid = 0xFFFFFFFF;
                if (nid != id) {
                    HfSwapLog(id, nid, to, slot, kind, m);
                }
            }
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint64_t, uint64_t))g_ppF3Orig)(slot, id, chr, r9);
}
uint64_t HkPp2C4450(uint64_t chr, uint32_t kind, uint32_t st, uint64_t r9) {
    if (g_ppOn.load()) {
        const LONG n = InterlockedIncrement(&g_ppC4Hits);
        if (InterlockedIncrement(&g_ppLines) <= 4000) {
            const uint64_t pl = FkPlayer();
            uint32_t key = 0, c20 = 0, c1fc = 0;
            Rd(chr, key);
            Rd(chr + 0x20, c20);
            Rd(chr + 0x1FC, c1fc);
            void* bt[8] = {};
            const USHORT nb = RtlCaptureStackBackTrace(1, 8, bt, nullptr);
            char st2[160];
            int o = 0;
            st2[0] = 0;
            for (USHORT k = 0; k < nb && o < 140; ++k) {
                const uint64_t a = (uint64_t)bt[k];
                if (a >= g_base && a < g_base + 0x8000000) o += sprintf_s(st2 + o, sizeof(st2) - o, " +%llX", (unsigned long long)(a - g_base));
            }
            Log("PartProbe 2C4450 #%ld stack:%s", n, st2);
            Log("PartProbe 2C4450 #%ld site=+%llX who=%s chr=%llX chrId=%X kind(edx)=%X r8d=%X [chr+20]=%X [chr+1FC]=%X%s t=%.3f", n,
                (unsigned long long)((uint64_t)_ReturnAddress() - g_base - 5), PpWho(chr, pl), (unsigned long long)chr, key >> 4, kind, st, c20, c1fc,
                c1fc == kind ? " (skip: same)" : "", Now());
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint32_t, uint64_t))g_ppC4Orig)(chr, kind, st, r9);
}
// #anybuild: no fixed call-site list. Both callees by pattern (Grva F3D78 / 2C4450); every direct `call <callee>` in the executable
// sections is a probe site (each one byte-checked: E8 + rel32 landing exactly on the callee). On v2.02 this finds exactly the former
// lists (F3D78: 10 sites, +F38AE among them = the FormKey part-47 hook, skipped here; 2C4450: 8), on 3.00.01 / 3.00.02 11 and 8.
static int PpCallSites(uint64_t target, uint8_t** out, int cap) {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    __try {
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < 5) continue;
            const uint8_t* lo = (const uint8_t*)(g_img.base + sec->VirtualAddress);
            const uint8_t* hi = lo + sec->Misc.VirtualSize;
            for (const uint8_t* p = lo; p + 5 <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(p, 0xE8, (size_t)(hi - p) - 4);
                if (!f) break;
                int32_t rel = 0;
                memcpy(&rel, f + 1, 4);
                DWORD64 ib = 0;
                if ((uint64_t)(f + 5) + (int64_t)rel == target && RtlLookupFunctionEntry((DWORD64)f, &ib, nullptr)) {  // inside a .pdata function
                    if (n >= cap) return -1;  // more callers than any known build: not the function we know
                    out[n++] = const_cast<uint8_t*>(f);
                }
                p = f + 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
void PartProbeInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    const uint64_t f3 = GameAt(Grva(0xF3D78)), c4 = GameAt(Grva(0x2C4450)), part47 = GameAt(Grva(0xF38AE));
    if (!f3 || !c4) {
        Log("PartProbe: F3D78 / 2C4450 not found on this build - off");
        PSkip_Off("SoulCores", "PartProbe (F3D78 / 2C4450 not found)", "PartProbe");
        return;
    }
    uint8_t* sF3[24] = {};
    uint8_t* sC4[24] = {};
    const int kF3 = PpCallSites(f3, sF3, 24), kC4 = PpCallSites(c4, sC4, 24);
    if (kF3 <= 0 || kC4 <= 0) {
        Log("PartProbe: call sites of F3D78 / 2C4450 not found (%d / %d) - off", kF3, kC4);
        PSkip_Off("SoulCores", "PartProbe (call sites)", "PartProbe");
        return;
    }
    int nf = 0, nc = 0, tf = 0;
    auto one = [&](uint8_t* p, void* fn, void** orig, const char* name) {
        const char* w = nullptr;
        void* o = nullptr;
        if (!InstallCallRetargetAt(p, name, fn, &o, &w)) { Log("PartProbe: +%llX failed: %s", (unsigned long long)((uint64_t)p - g_base), w ? w : "?"); return false; }
        *orig = o;
        return true;
    };
    for (int i = 0; i < kF3; ++i)
        if ((uint64_t)sF3[i] != part47) { ++tf; nf += one(sF3[i], (void*)&HkPpF3D78, &g_ppF3Orig, "call:PartProbeF3D78"); }  // +F38AE = HkPart47 (FormKey)
    for (int i = 0; i < kC4; ++i) nc += one(sC4[i], (void*)&HkPp2C4450, &g_ppC4Orig, "call:PartProbe2C4450");
    Log("PartProbe: F3D78 hooked on %d/%d sites (+F38AE via FormKey part-47 hook), 2C4450 on %d/%d callers", nf, tf, nc, kC4);
}
uint64_t HkPart47(uint64_t part, uint32_t id, uint64_t chr, uint64_t r9) {
    if (g_ppOn.load()) PpLogF3(part, id, chr, r9, (uint64_t)_ReturnAddress());
    const uint32_t in = id;
    if (g_fkOn.load()) {
        const uint64_t pl = FkPlayer();
        const LONG n = InterlockedIncrement(&g_fkPartHits);
        const uint64_t schr = g_fkMSchr.load();
        const bool armed = g_fkMVal != 0;
        const uint32_t sb = FkSealBody(schr);
        if (armed && g_fkPartMode.load() && chr && chr == pl && sb && sb != 0xFFFFFFFF && id != 0xFFFFFFFF && id != sb) {
            id = sb;
            InterlockedIncrement(&g_fkPartSwaps);
        }
        static uint32_t lastIn = 0xFFFFFFFE;
        if (n <= 40 || in != lastIn || id != in) {
            uint32_t cached = 0;
            Rd(part + 0x20, cached);
            Log("FormKey PART47 #%ld part=%llX chr=%llX player=%d id=%X%s%X cached[part+20]=%X armed=%d FormPart=%d F26C4(player)=%X F26C4(seal)=%X sealBody[[schr+E8]+248]=%X schr=%llX t=%.3f",
                n, (unsigned long long)part, (unsigned long long)chr, chr && chr == pl, in, id != in ? " -> REPLACED " : " kept ", id, cached, armed,
                g_fkPartMode.load(), FkBodyId(pl), FkBodyId(schr), sb, (unsigned long long)schr, Now());
            lastIn = in;
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint64_t, uint64_t))g_fkPartOrig)(part, id, chr, r9);
}
bool FkRebuildParts(uint64_t chr) {
    const uintptr_t fn = GFn(Grva(0xF3478), "form part rebuild F3478 (game address not found)");
    if (!fn) return false;
    __try {
        ((void (*)(uint64_t, uint64_t))fn)(chr + ActorHiOff(0x9F0), 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void Fs0Reload(uint64_t pchr, const char* why) {  // the game's reload trigger on every player slot, then one parts rebuild
    const LONG n = g_fs0N < 64 ? g_fs0N : 64;
    const uint32_t m1 = 0xFFFFFFFF;
    int w = 0;
    for (LONG i = 0; i < n; ++i)
        if (WrBytes(g_fs0Slot[i] + 0x20, &m1, 4)) ++w;
    const LONG s0 = g_fs0Swaps, c0 = g_fs0Clears;
    const bool ok = FkRebuildParts(pchr);
    Log("FormSlot0 %s: cached[slot+20]=-1 on %d/%ld slots, rebuild F3478(chr+9F0,0) ok=%d swaps %ld -> %ld clears %ld -> %ld t=%.3f", why, w, n, ok, s0,
        g_fs0Swaps, c0, g_fs0Clears, Now());
    FkAppearLog(why, pchr);
}
// pc #54948: [Spirit] FormApply - after the FormSlot0 swap + rebuild, run the chr-level part apply 2C4450(obj, 0, -1) the way 902C00 applies
// the seal yokai's own part object (902E40: rcx = [slot+10] = part object made by 902C00 from the slot, edx = 2C68B4 kind (0 for 40244A),
// r8d = -1). 2C4450 skips when [obj+1FC] == kind (except chr ids 83DB1 / 909C3), so [obj+1FC] is set to -1 first. FormApply=1: target = the
// player's first kind-0 slot object [slot+10] (player chr if that is null); 2: target = the player chr. Two tries: 0.1 s and 1.0 s after the
// rebuild. Logs the slot state, target id ([obj]>>4), +1FC before/after and [slot+10] after.
std::atomic<int> g_faMode{0};
std::atomic<int> g_foxMode{0};  // ally #55149 FormObjFix
std::atomic<int> g_fzsMode{0};  // pc #55150 FormZeroSlot
bool FaCall(uint64_t obj) {
    const uintptr_t fn = GFn(Grva(0x2C4450), "form apply call 2C4450 (game address not found)");
    if (!fn) return false;
    __try {
        ((void (*)(uint64_t, uint32_t, uint32_t))fn)(obj, 0, 0xFFFFFFFFu);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FaApply(uint64_t pchr, int round) {
    const uint64_t slot = g_fs0FirstK0.load();
    uint64_t obj = 0;
    uint32_t st = 0, v40 = 0, v20 = 0;
    if (slot) { Rd(slot + 0x10, obj); Rd(slot + 0x18, st); Rd(slot + 0x40, v40); Rd(slot + 0x20, v20); }
    const int m = g_faMode.load();
    const uint64_t tgt = m == 2 || !obj ? pchr : obj;
    uint32_t key = 0, k1fc = 0, a1fc = 0;
    Rd(tgt, key);
    Rd(tgt + 0x1FC, k1fc);
    const bool w = WrU32(tgt + 0x1FC, 0xFFFFFFFFu);
    const bool ok = FaCall(tgt);
    Rd(tgt + 0x1FC, a1fc);
    uint64_t obj2 = 0;
    if (slot) Rd(slot + 0x10, obj2);
    Log("FormApply #%d mode=%d slot=%llX state[+18]=%u +40=%X +20=%X obj[+10]=%llX -> target=%llX (%s) id[t]>>4=%X +1FC %X -> -1 (w%d) -> call 2C4450(t,0,-1) ok=%d +1FC after=%X obj after=%llX t=%.3f",
        round, m, (unsigned long long)slot, st, v40, v20, (unsigned long long)obj, (unsigned long long)tgt, tgt == pchr ? "player chr" : "slot obj", key >> 4,
        k1fc, w, ok, a1fc, (unsigned long long)obj2, Now());
}
// pc #55034: [Spirit] FormCommit=1 - the seal yokai's kind-0 slot is committed by the per-frame appearance tick 3FD37C(chr, dl force, r8b)
// -> 3FD3E8(chr+9F0) -> 3FD610(slot) state machine (yokai stack +3FD482 <- +3FD3E2 <- +F2D07). The player's staged slot never gets there
// (pc2 #55031: 0 writes to +2F8 in 4 s). F2D02 is gated by chr+106 / [chr+AB84]==-1 / chr+886 / chr+A02 / chr+B313. FormCommit: (a) all 20
// 3FD37C call sites are retargeted to log the chr walk (first 80 distinct chrs + every player call, site, dl, r8b); (b) for ~1 s after the
// FormSlot0 kick, call 3FD37C(player, 1, 0) once per game frame and log the first kind-0 slot [+18]/+2F8/+2F9/+40/+20/+10/+328 before/after.
std::atomic<int> g_fcMode{0};
void* g_fcOrig = nullptr;
volatile LONG g_fcLines = 0, g_fcPlayerCalls = 0, g_fcCalls = 0, g_fcDistinct = 0;
uint64_t g_fcSeen[80] = {};
std::atomic<int> g_fcWindow{0};
void FcGate(const char* tag, uint64_t c) {
    uint8_t b106 = 0, b886 = 0, bA02 = 0, bB313 = 0, b9D4 = 0, b109 = 0, bA03 = 0;
    uint32_t ab84 = 0, key = 0;
    float f8e4 = 0;
    Rd(c, key); Rd(c + 0x106, b106); Rd(c + ActorHiOff(0xAB84), ab84); Rd(c + ActorHiOff(0x886), b886); Rd(c + ActorHiOff(0xA02), bA02); Rd(c + ActorHiOff(0xB313), bB313);
    Rd(c + Actor9D4Off(), b9D4); Rd(c + 0x109, b109); Rd(c + ActorHiOff(0xA03), bA03); Rd(c + Actor8E4Off(), f8e4);
    Log("FormCommit gate %s chr=%llX id=%X F2D02 gate: +106=%u +AB84=%X +886=%u +A02=%u +B313=%u (all 0/-1 -> F2D02 skipped) +9D4(dl)=%u 3FD37C: +109=%u +8E4=%.3f +A03=%u",
        tag, (unsigned long long)c, key >> 4, b106, ab84, b886, bA02, bB313, b9D4, b109, f8e4, bA03);
}
uint64_t HkFc3FD37C(uint64_t chr, uint64_t dl, uint64_t r8, uint64_t r9) {
    const uint64_t site = (uint64_t)_ReturnAddress() - g_base - 5;
    InterlockedIncrement(&g_fcCalls);
    const uint64_t pl = FkPlayer();
    const bool isPl = chr && chr == pl;
    bool fresh = false;
    if (!isPl && g_fcDistinct < 80) {
        bool seen = false;
        const LONG n = g_fcDistinct;
        for (LONG i = 0; i < n; ++i) if (g_fcSeen[i] == chr) { seen = true; break; }
        if (!seen) { const LONG k = InterlockedIncrement(&g_fcDistinct) - 1; if (k < 80) { g_fcSeen[k] = chr; fresh = true; } }
    }
    if (isPl) InterlockedIncrement(&g_fcPlayerCalls);
    const bool sealish = chr && (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load() || chr == g_fs0CapChr.load());
    if ((fresh || (isPl && (g_fcPlayerCalls <= 20 || g_fcWindow.load())) || sealish) && InterlockedIncrement(&g_fcLines) <= 600) {
        uint32_t key = 0;
        Rd(chr, key);
        Log("FormCommit walk site=+%llX chr=%llX id=%X %s dl=%u r8b=%u calls=%ld playerCalls=%ld t=%.3f", (unsigned long long)site, (unsigned long long)chr,
            key >> 4, isPl ? "PLAYER" : sealish ? "SEAL" : "other", (unsigned)(dl & 0xFF), (unsigned)(r8 & 0xFF), g_fcCalls, g_fcPlayerCalls, Now());
    }
    return ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t))g_fcOrig)(chr, dl, r8, r9);
}
void FormCommitInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    static const uint32_t kS[] = {0xF2D02, 0x2BD04B, 0x3FC663, 0x485A70, 0x60370B, 0x603782, 0x66AB6A, 0x10C46A5, 0x10C4712, 0x1C0A659,
                                  0x1C0F6D2, 0x1F5D682, 0x200388B, 0x2052E9F, 0x208B0E1, 0x238C945, 0x239441B, 0x23947B1, 0x23C419E, 0x23C41FC};
    int n = 0;
    char skipped[256];
    int o = 0;
    skipped[0] = 0;
    for (uint32_t rva : kS) {
        uint8_t* p = (uint8_t*)(GameAt(Grva(rva)));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(kAppearanceTickFn))) { if (o < 230) o += sprintf_s(skipped + o, sizeof(skipped) - o, " +%X(%02X)", rva, b[0]); continue; }
        const char* w = nullptr;
        void* orig = nullptr;
        if (!InstallCallRetargetAt(p, "call:FormCommit3FD37C", (void*)&HkFc3FD37C, &orig, &w)) { Log("FormCommit: +%X failed: %s", rva, w ? w : "?"); continue; }
        g_fcOrig = orig;
        ++n;
    }
    Log("FormCommit: 3FD37C hooked on %d/20 call sites; not a direct call:%s", n, o ? skipped : " none");
    if (o) PSkip_Off("SoulCores", "FormCommit (3FD37C call guard, some sites)", "FormCommit");  // #163749
}
struct FcSnap { uint32_t st, v40, v20; uint8_t f8, f9; uint64_t p10, p328; };
void FcRead(uint64_t s, FcSnap& x) {
    x = {};
    if (!s) return;
    Rd(s + 0x18, x.st); Rd(s + 0x40, x.v40); Rd(s + 0x20, x.v20); Rd(s + 0x2F8, x.f8); Rd(s + 0x2F9, x.f9); Rd(s + 0x10, x.p10); Rd(s + 0x328, x.p328);
}
bool FcCall(uint64_t chr) {
    const uintptr_t fn = GFn(Grva(kAppearanceTickFn), "form create call 3FD37C (game address not found)");
    if (!fn) return false;
    __try {
        ((uint64_t(*)(uint64_t, uint64_t, uint64_t))fn)(chr, 1, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FcTick(uint64_t pchr, double dt) {  // game thread, inside the kick window
    static int frames = 0, faults = 0;
    static uint64_t lastCap = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (cap != lastCap) {
        lastCap = cap; frames = 0; faults = 0;
        FcGate("player", pchr);
        if (cap) FcGate("seal", cap);
    }
    if (dt < 0.35 || dt > 1.35 || frames >= 120) {
        if (g_fcWindow.load() && dt > 1.35) {
            g_fcWindow.store(0);
            FcSnap a;
            FcRead(g_fs0FirstK0.load(), a);
            Log("FormCommit done: %d forced 3FD37C(player,1,0) calls, %d faults, player calls through the 20 sites so far %ld; final slot state[+18]=%u +2F8=%u +2F9=%u +40=%X +20=%X +10=%llX +328=%llX t=%.3f",
                frames, faults, g_fcPlayerCalls, a.st, a.f8, a.f9, a.v40, a.v20, (unsigned long long)a.p10, (unsigned long long)a.p328, Now());
        }
        return;
    }
    g_fcWindow.store(1);
    const uint64_t s = g_fs0FirstK0.load();
    FcSnap b, a;
    FcRead(s, b);
    const bool ok = FcCall(pchr);
    if (!ok) ++faults;
    FcRead(s, a);
    ++frames;
    if (frames <= 8 || memcmp(&a, &b, sizeof(a)) != 0 || !ok)
        Log("FormCommit #%d 3FD37C(player,1,0) ok=%d slot=%llX state %u->%u +2F8 %u->%u +2F9 %u->%u +40 %X->%X +20 %X->%X +10 %llX->%llX +328 %llX->%llX dt=%.3f", frames, ok,
            (unsigned long long)s, b.st, a.st, b.f8, a.f8, b.f9, a.f9, b.v40, a.v40, b.v20, a.v20, (unsigned long long)b.p10, (unsigned long long)a.p10,
            (unsigned long long)b.p328, (unsigned long long)a.p328, dt);
}
// pc #55111: [Spirit] FormAttach=1 - FormCommit showed the forced 3FD37C(player,1,0) commits the staged slot through the state-0 fast path only
// (+20=40244A, new [slot+10], state stays 0), so 903088 (state 1: mesh create/attach, +3FE010) and 2C5FBC (state 2, +3FDE7C) never run for the
// player. FormAttach: for dt 0.35..2.5 s after capture call 3FD37C(player,1,0) once per frame; once the slot holds the seal id (+20) with no
// stage pending, copy the seal slot's load request [+60..+7F] ({id,+68,+70,+78}, what state 1 hands 3FE9D0 / 903088) into the player slot and set
// state [+18]=1, so the next ticks take the slow path 1 -> 2 -> 3 -> 4. Logs every player slot change and the 903088 / 2C5FBC calls in the window.
std::atomic<int> g_fatMode{0};
std::atomic<int> g_fatWin{0};
void* g_fat903Orig = nullptr;
void* g_fat2C5Orig = nullptr;
volatile LONG g_fatLines = 0;
uint64_t HkFat903088(uint64_t slot, uint64_t rdx, uint64_t r8, uint64_t r9, uint64_t a5) {
    const bool pl = slot && slot == g_fs0FirstK0.load();
    if ((pl || g_fatWin.load()) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint32_t rid = 0;
        Rd(r9, rid);
        Log("FormAttach 903088 slot=%llX%s rdx=%llX chr(r8)=%llX req.id=%X t=%.3f", (unsigned long long)slot, pl ? " PLAYER" : "", (unsigned long long)rdx,
            (unsigned long long)r8, rid, Now());
    }
    // pc #55177 FormAttach=2/3/4 (on b75c4d66): probe the 903088 inputs for player vs seal (406668 entry kind e[+4], chr+560 appearance blk),
    // =2 zero player [slot+10] before 903088 so it must create, =4 hand 903088 the seal chr (seal chr+560 blk) for the player slot,
    // =3 after 903088 point player [slot+10] at the seal slot's obj (borrow seal obj).
    const int fm = g_fatMode.load();
    const uint64_t sc = g_fs0CapChr.load();
    if ((pl || (sc && r8 == sc)) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint32_t rid = 0, ek = 0, ekind = 0;
        Rd(r9, rid);
        const uint64_t e = SpLookup(rid, &ek);
        if (e > 1) Rd(e + 4, ekind);
        uint64_t b560 = 0, p10 = 0;
        Rd(r8 + 0x560, b560);
        Rd(slot + 0x10, p10);
        Log("FormAttach probe %s slot=%llX chr=%llX [chr+560]=%llX 406668(%X)=%llX e[+4]=%X key[+3C]=%X +10=%llX mode=%d t=%.3f", pl ? "PLAYER" : "SEAL",
            (unsigned long long)slot, (unsigned long long)r8, (unsigned long long)b560, rid, (unsigned long long)e, ekind, ek, (unsigned long long)p10, fm, Now());
    }
    if (pl && fm == 2) {
        const bool ok = [&] { const uint64_t z = 0; return WrBytes(slot + 0x10, &z, 8); }();
        Log("FormAttach=2 player [slot+10] zeroed before 903088 ok=%d", ok);
    }
    if (pl && fm == 4 && sc) {
        Log("FormAttach=4 903088 player slot gets seal chr %llX instead of %llX", (unsigned long long)sc, (unsigned long long)r8);
        r8 = sc;
    }
    const uint64_t r = ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_fat903Orig)(slot, rdx, r8, r9, a5);
    if (pl && fm == 3) {
        uint64_t so = 0;
        const uint64_t ss = g_spSealSlot.load();
        if (ss) Rd(ss + 0x10, so);
        const bool ok = so && WrBytes(slot + 0x10, &so, 8);
        Log("FormAttach=3 player [slot+10] -> seal obj %llX ok=%d", (unsigned long long)so, ok);
    }
    if ((pl || (sc && r8 == sc)) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint64_t p10 = 0;
        uint32_t st = 0;
        Rd(slot + 0x10, p10);
        Rd(slot + 0x18, st);
        Log("FormAttach 903088 %s returned %llX -> +10=%llX state=%u t=%.3f", pl ? "PLAYER" : "SEAL", (unsigned long long)r, (unsigned long long)p10, st, Now());
    }
    return r;
}
uint64_t HkFat2C5FBC(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    if (g_fatWin.load() && InterlockedIncrement(&g_fatLines) <= 200)
        Log("FormAttach 2C5FBC (state 2) rcx=%llX rdx=%llX r8=%llX r9=%llX t=%.3f", (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
            (unsigned long long)d, Now());
    return ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_fat2C5Orig)(a, b, c, d, e, f);
}
void FormAttachInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    auto one = [&](uint32_t rva, uint32_t tgt, void* fn, void** orig, const char* name) {
        const uint32_t r = Grva(rva), t = Grva(tgt);
        if (!r || !t) {
            Log("FormAttach: +%X/%X unresolved - skipped", rva, tgt);
            char f[64]; snprintf(f, sizeof f, "FormAttach (unresolved +%X)", rva); PSkip_Off("SoulCores", f, "FormAttach");  // #163749
            return false;
        }
        uint8_t* p = (uint8_t*)(g_base + r);
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != g_base + t) {
            Log("FormAttach: +%X is not 'call %X' - skipped", r, t);
            char f[64]; snprintf(f, sizeof f, "FormAttach (call guard +%X)", rva); PSkip_Off("SoulCores", f, "FormAttach");  // #163749
            return false;
        }
        const char* w = nullptr;
        if (!InstallCallRetargetAt(p, name, fn, orig, &w)) { Log("FormAttach: +%X failed: %s", r, w ? w : "?"); return false; }
        return true;
    };
    const bool a = one(0x3FE010, 0x903088, (void*)&HkFat903088, &g_fat903Orig, "call:FormAttach903088");
    const bool b = one(0x3FDE7C, 0x2C5FBC, (void*)&HkFat2C5FBC, &g_fat2C5Orig, "call:FormAttach2C5FBC");
    Log("FormAttach: hooks 903088@+3FE010=%d 2C5FBC@+3FDE7C=%d", a, b);
}
// FatTick helpers (split #163592)
static __forceinline void FatTickStateLog(const FcSnap& a, const int& frames, const double dt, FcSnap& last, bool& have) {
    if (!have || memcmp(&a, &last, sizeof(a)) != 0) {
        if (InterlockedIncrement(&g_fatLines) <= 200)
            Log("FormAttach tick #%d player slot state=%u +2F8=%u +2F9=%u +40=%X +20=%X +10=%llX +328=%llX dt=%.3f", frames, a.st, a.f8, a.f9, a.v40, a.v20,
                (unsigned long long)a.p10, (unsigned long long)a.p328, dt);
        last = a;
        have = true;
    }
}
void FatTick(uint64_t pchr, double dt) {  // game thread, inside the kick window
    static uint64_t lastCap = 0;
    static int frames = 0, faults = 0, forced = 0;
    static FcSnap last;
    static bool have = false;
    const uint64_t cap = g_fs0CapChr.load();
    const uint64_t s = g_fs0FirstK0.load(), ss = g_spSealSlot.load();
    if (cap != lastCap) { lastCap = cap; frames = faults = forced = 0; have = false; }
    if (dt < 0.35 || dt > 2.5 || frames >= 400) {
        if (g_fatWin.exchange(0) && dt > 2.5) {
            FcSnap a;
            FcRead(s, a);
            Log("FormAttach done: %d forced ticks, %d faults, state-1 forced=%d; final player slot state=%u +20=%X +40=%X +10=%llX +328=%llX t=%.3f", frames, faults,
                forced, a.st, a.v20, a.v40, (unsigned long long)a.p10, (unsigned long long)a.p328, Now());
        }
        return;
    }
    g_fatWin.store(1);
    if (!FcCall(pchr)) ++faults;
    ++frames;
    FcSnap a;
    FcRead(s, a);
    if (!forced && s && ss && a.v20 == g_fs0Id.load() && a.f8 == 0 && a.st == 0) {
        uint8_t mine[0x20] = {}, seal[0x20] = {};
        Copy(mine, s + 0x60, 0x20);
        const bool rs = Copy(seal, ss + 0x60, 0x20);
        uint32_t sst = 0;
        Rd(ss + 0x18, sst);
        const bool w1 = rs && WrBytes(s + 0x60, seal, 0x20);
        const bool w2 = w1 && WrU32(s + 0x18, 1);
        forced = 1;
        Log("FormAttach FORCE state 1: player slot %llX req[+60] was id=%X +68=%X +70=%llX +78=%X -> seal slot %llX (state %u) id=%X +68=%X +70=%llX +78=%X; copy=%d state=1 w=%d dt=%.3f",
            (unsigned long long)s, *(uint32_t*)mine, *(uint32_t*)(mine + 8), (unsigned long long)*(uint64_t*)(mine + 0x10), *(uint32_t*)(mine + 0x18),
            (unsigned long long)ss, sst, *(uint32_t*)seal, *(uint32_t*)(seal + 8), (unsigned long long)*(uint64_t*)(seal + 0x10), *(uint32_t*)(seal + 0x18), w1, w2, dt);
        FcRead(s, a);
    }
    FatTickStateLog(a, frames, dt, last, have);
}
// pc #55327 [Spirit] FormHide=1 - hide+puppet fallback step 1: 0.5 s after the FormSlot0 seal capture call the game's own SetHideModel A550E8(chr, 1)
// on the player (writes [chr+B440]=1; the part code 3FFFEC/40343C/406EDC and 8591B read that byte; Tenshin end 1AB4C5C uses it) and show it again
// with A550E8(chr, 0) 20 s later. Logs [chr+B440] before/after. 2 = also pin the seal chr position [+110] to the player's every frame while hidden.
std::atomic<int> g_fhMode{0};
// pc #55492: read-only end observation. Native LA end clears bit 1 of ext+188
// (Tenshin controller ext+178, flags +10); actor removal unlinks actor+E0 from the 16-bucket table.
std::atomic<int> g_fhUntilEnd{0};
struct FormHideEndWatch {
    uint64_t player = 0, seal = 0, actorGlobal = 0;
    bool active = false, laGuard = false, laSeen = false, sealSeen = false;
    double nextPoll = 0;
    const char* ended = nullptr;
};
FormHideEndWatch g_fhEnd;

bool FormHideCodeMatches(uint64_t rva, const uint8_t* want, size_t n) {
    uint8_t bytes[128] = {}; // shellWriter guard is 75 bytes (#56115: 64 made mode 4 never install)
    return n <= sizeof(bytes) && Copy(bytes, GameAt(Grva((uint32_t)rva)), n) && memcmp(bytes, want, n) == 0;
}
bool FormHideCodeMatchesMasked(uint64_t rva, const uint8_t* want, const uint8_t* mask, size_t n) {
    const uint32_t resolved = Grva((uint32_t)rva);
    uint8_t bytes[128] = {};
    if (!resolved || n > sizeof(bytes) || !Copy(bytes, g_base + resolved, n)) return false;
    for (size_t i = 0; i < n; ++i)
        if ((!mask || mask[i]) && bytes[i] != want[i]) return false;
    return true;
}
// Unknown is -1, never 'absent'. Only a complete, bounded walk can establish absence.
int FormHideSealPresent(uint64_t global, uint64_t seal) {
    uint64_t mgr = 0, buckets = 0;
    if (!global || !Rd(global, mgr) || !mgr || !Rd(mgr + 0xBA0, buckets) || !buckets) return -1;
    unsigned budget = 4096;
    for (unsigned i = 0; i < 16; ++i) {
        uint64_t node = 0, count = 0;
        if (!Rd(buckets + i * 16, node) || !Rd(buckets + i * 16 + 8, count) || count > budget) return -1;
        budget -= (unsigned)count;
        for (uint64_t n = 0; n < count; ++n) {
            if (!node) return -1;
            if (node == seal + 0xE0) return 1;  // no dereference of the borrowed seal actor
            if (!Rd(node, node)) return -1;
        }
        if (node) return -1;  // count/list mismatch or cycle; do not infer despawn
    }
    return 0;
}
// report #19 v2 (#66107): a form may only bind to an actor that was NOT alive when this soul core was pressed. Test C (#66091): DOWN uses
// 2/3 began on a C17E3 actor at the same address as use 1's. One rule for every core (#61094/#61123): at each press the whole actor
// table (same 16-bucket walk as FormHideSealPresent) is snapshot; any seal found in it is rejected. Resolved on its own (g_fhEnd.actorGlobal
// is only set once a form began with FormHideUntilEnd on).
static uint64_t ResolveActorTableGlobal() {
    const uint32_t r = Grva(0x2BF7E8);
    if (!r) return 0;
    // sub rsp,28; mov rdx,rcx; mov rcx,[rip+disp32]; test rcx,rcx; je +C; add rcx,0xB98; call +0x11
    static const uint8_t h0[] = {0x48,0x83,0xEC,0x28,0x48,0x8B,0xD1,0x48,0x8B,0x0D};
    static const uint8_t h1[] = {0x48,0x85,0xC9,0x74,0x0C,0x48,0x81,0xC1,0x98,0x0B,0,0,0xE8,0x11,0,0,0};
    uint8_t b[31] = {};
    if (!Copy(b, g_base + r, sizeof(b)) || memcmp(b, h0, sizeof(h0)) != 0 || memcmp(b + 14, h1, sizeof(h1)) != 0) return 0;
    int32_t rel = 0;
    memcpy(&rel, b + 10, 4);
    return g_base + r + 14 + (int64_t)rel;
}
uint64_t ActorTableGlobal() {
    static uint64_t g = 0; static bool tried = false;
    if (tried) return g;
    tried = true;
    g = ResolveActorTableGlobal();
    if (!g) PSkip_Off("SoulCores", "actor table lookup (2BF7E8 guard)", nullptr);  // #163749: seal presence checks read 'unknown'
    return g;
}
// TASK #148163 (pc2 FAIL #148163: all 194 fired entities read 'actor table 0' while still firing - the +0xBA0 table holds characters
// only). Fired projectile / effect entities are looked up in the game's object registry, the same table its own exists-check uses
// (lookup 1182160: key = qword [obj] (type nibble | sub<<4, id), 0x1000 buckets at [reg+0x10], node = obj+0xE0). 1 in, 0 gone, -1 unread.
uint64_t ObjRegGlobal() {
    static uint64_t g = 0; static bool tried = false;
    if (tried) return g;
    tried = true;
    static const uint8_t lookupHead[] = {0xC1,0xE2,0x04,0x44,0x8B,0xC9,0x41,0x83,0xE1,0x0F,0x44,0x89,0x44,0x24,0x24,0x44,0x0B,0xCA,
        0x44,0x89,0x4C,0x24,0x20,0x41,0x83,0xE1,0xF0,0x48,0x8B,0x4C,0x24,0x20,0x41,0xC1,0xE1,0x0C,0x45,0x0B,0xC8,0x43,0x8D,0x04,0xC9,
        0x41,0xC1,0xE9,0x10,0x8B,0xD0,0xC1,0xEA,0x0B,0x33,0xD0,0x48,0x8B,0x05};
    int32_t rel = 0;
    if (FormHideCodeMatches(0x1182160, lookupHead, sizeof(lookupHead)) && GrvaRel(0x1182199, 0x1182160) && GrvaRel(0x118219D, 0x1182160) &&
        Rd(GameAt(Grva(0x1182199)), rel))  // #anybuild: disp + next ip inside the byte-checked head (not a second, unrelated match)
        g = GameAt(Grva(0x118219D)) + rel;
    if (!g) PSkip_Off("SoulCores", "object registry lookup (1182160 guard)", nullptr);  // #163749
    return g;
}
int ObjRegPresent(uint64_t obj, uint64_t key) {  // never dereferences obj itself; the stored key also rejects a reused address
    const uint64_t gl = ObjRegGlobal(); uint64_t reg = 0, tbl = 0, node = 0;
    if (!obj || !key || !gl || !Rd(gl, reg) || !reg || !Rd(reg + 0x10, tbl) || !tbl) return -1;
    const uint32_t h = (((uint32_t)key & ~0xFu) << 12) | (uint32_t)(key >> 32), e = h * 9u;
    const uint32_t b = (((e >> 11) ^ e) + (h >> 16)) & 0xFFFu;
    if (!Rd(tbl + (uint64_t)b * 16, node)) return -1;
    for (unsigned s = 0; node; ++s) {
        if (s > 512) return -1;
        if (node == obj + 0xE0) { uint64_t k = 0; return Rd(node - 0xE0, k) ? (k == key ? 1 : 0) : -1; }
        if (!Rd(node, node)) return -1;
    }
    return 0;
}
struct PressSnap { std::vector<uint64_t> nodes; double t = -100; bool ok = false; uint64_t player = 0; float groundY = 0; };
PressSnap g_pressSnap;
double PressSnapT() { return g_pressSnap.t; }  // #136367
void SealExitReplayPressReset();
bool PressSnapTake(double now) {  // false = table unreadable (then nothing is rejected by it; the other guards still apply)
    SealExitReplayPressReset();
    g_pressSnap.nodes.clear(); g_pressSnap.t = now; g_pressSnap.ok = false;
    g_pressSnap.player = 0;
    const uint64_t player = FkPlayer(); float pos[4] = {};
    if (player && Copy(pos, player + 0x110, sizeof(pos)) && std::isfinite(pos[1])) {
        g_pressSnap.player = player; g_pressSnap.groundY = pos[1];
    }
    uint64_t mgr = 0, buckets = 0; const uint64_t global = ActorTableGlobal();
    if (!global || !Rd(global, mgr) || !mgr || !Rd(mgr + 0xBA0, buckets) || !buckets) return false;
    unsigned budget = 4096;
    for (unsigned i = 0; i < 16; ++i) {
        uint64_t node = 0, count = 0;
        if (!Rd(buckets + i * 16, node) || !Rd(buckets + i * 16 + 8, count) || count > budget) return false;
        budget -= (unsigned)count;
        for (uint64_t n = 0; n < count; ++n) {
            if (!node) return false;
            g_pressSnap.nodes.push_back(node);
            if (!Rd(node, node)) return false;
        }
    }
    std::sort(g_pressSnap.nodes.begin(), g_pressSnap.nodes.end());
    g_pressSnap.ok = true;
    return true;
}
bool AliveAtPress(uint64_t chr) {  // chr was in the actor table when the current press was snapshot
    return chr && g_pressSnap.ok && std::binary_search(g_pressSnap.nodes.begin(), g_pressSnap.nodes.end(), chr + 0xE0);
}
void FormHideEndBegin(uint64_t player, uint64_t seal) {
    g_fhEnd = {};
    if (!g_fhUntilEnd.load()) return;
    g_fhEnd.player = player;
    g_fhEnd.seal = seal;
    g_fhEnd.active = true;
    static const uint8_t endHead[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x57,0x48,0x81,0xEC,0xC0,0,0,0,0x80,0x61,0x10,0xFD};
    static const uint8_t beginBit[] = {0x24,0xEF,0x33,0xD2,0x0C,0x02,0x88,0x41,0x10};
    g_fhEnd.laGuard = FormHideCodeMatches(0x1AB4C5C, endHead, sizeof(endHead)) && FormHideCodeMatches(0x843040, beginBit, sizeof(beginBit));
    // Verify the removal wrapper including its RIP-relative manager load (disp32 masked), bucket offset and unlink-call target.
    g_fhEnd.actorGlobal = ResolveActorTableGlobal();
    static bool laNoted = false, atNoted = false;  // #163749: once per process (runs at every form start)
    if (!g_fhEnd.laGuard && !laNoted) { laNoted = true; PSkip_Off("SoulCores", "FormHideUntilEnd LA guard (1AB4C5C/843040)", "FormHideUntilEnd"); }
    if (!g_fhEnd.actorGlobal && !atNoted) { atNoted = true; PSkip_Off("SoulCores", "FormHideUntilEnd actor table guard (2BF7E8)", "FormHideUntilEnd"); }
    Log("FormHideUntilEnd begin player=%llX seal=%llX LAguard=%d actorTableGuard=%d (unobserved signals fall back to 20s)",
        (unsigned long long)player, (unsigned long long)seal, g_fhEnd.laGuard, g_fhEnd.actorGlobal != 0);
}
const char* FormHideEndReason(uint64_t player, uint64_t seal, double hideT) {
    const double now = Now();
    if (!g_fhUntilEnd.load()) return now - hideT >= 20.0 ? "timer" : nullptr;
    if (!g_fhEnd.active || g_fhEnd.player != player || g_fhEnd.seal != seal) return "end-context-change";
    if (g_fhEnd.ended) return g_fhEnd.ended;
    if (now >= g_fhEnd.nextPoll) {
        g_fhEnd.nextPoll = now + 0.1;
        uint64_t ext = 0;
        uint8_t flags = 0;
        const bool laRead = g_fhEnd.laGuard && Rd(player + 0x3A0, ext) && ext && Rd(ext + 0x188, flags);
        if (laRead && (flags & 2)) {
            if (!g_fhEnd.laSeen) Log("FormHideUntilEnd observed LA active player=%llX", (unsigned long long)player);
            g_fhEnd.laSeen = true;
        } else if (g_fhEnd.laSeen) {
            g_fhEnd.ended = laRead ? "LA-ended" : "LA-state-unreadable";
        } else {
            const int present = FormHideSealPresent(g_fhEnd.actorGlobal, seal);
            if (present == 1) {
                if (!g_fhEnd.sealSeen) Log("FormHideUntilEnd observed seal in actor table seal=%llX", (unsigned long long)seal);
                g_fhEnd.sealSeen = true;
            } else if (g_fhEnd.sealSeen) g_fhEnd.ended = present == 0 ? "seal-despawn" : "seal-table-unreadable";
        }
    }
    if (!g_fhEnd.ended && !g_fhEnd.laSeen && !g_fhEnd.sealSeen && now - hideT >= 20.0) g_fhEnd.ended = "unobserved-end-fallback-20s";
    return g_fhEnd.ended;
}
bool FormHideEndHolding(uint64_t player, uint64_t seal) {
    return g_fhUntilEnd.load() && g_fhMode.load() && g_fhEnd.active && !g_fhEnd.ended && g_fhEnd.player == player && g_fhEnd.seal == seal &&
        (g_fhEnd.laSeen || g_fhEnd.sealSeen);
}
// pc #55665: pin the seal chr onto the player's spot every tick while hidden: position [+110] (16 B) and the 3x3 rotation rows at
// [+FormPinRot] (default 0x120: +120 right, +130 up, +140 forward; ally chr dumps #55310) when every row of both chrs is a unit vector,
// so the yokai turns with the stick. LA can outlive its seal: in end-driven mode never write onto a removed actor.
std::atomic<int> g_fhRotOff{0x120};
// pc #55842 [Spirit] FormPinWarp=1 (default): +110 alone is re-driven every frame from the physics controller [[chr+3B0]+30] (ally: 5129B
// 1.9 m off after 2034 +110 pins). Move it like the game's own warp: CharacterSetPositionYaw 1C27010 = 669AB8(chr, pos, 0) (sets +110 via
// 3578E0, the controller [[chr+3B0]+30] pos, history +260/+2B0, +340) + rotation rows +120..+14C + [[chr+3B0]+8]+D8 |= 11h. 0 = old +110 write.
std::atomic<int> g_fhWarp{1};
static bool FormPinWarpCall(uint64_t cap, const float* pos) {
    static const uint8_t want[29] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
                                     0x48, 0x83, 0xEC, 0x30, 0x41, 0x8A, 0xE8, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9};
    static int guard = -1;
    if (guard < 0) {
        uint8_t b[sizeof(want)] = {};
        guard = Copy(b, GameAt(Grva(kSetPositionYawFn)), sizeof(b)) && memcmp(b, want, sizeof(b)) == 0;
        Log("FormPinWarp: 669AB8 guard %s", guard ? "ok" : "differs - falling back to the +110 write");
        if (!guard) PSkip_Off("SoulCores", "FormPinWarp (669AB8 guard)", "FormPinWarp");  // #163749
    }
    if (!guard) return false;
    alignas(16) float p[4] = {pos[0], pos[1], pos[2], 1.0f};  // 3578E0 / 669C40 use movaps
    __try {
        ((void (*)(uint64_t, float*, uint8_t))(GameAt(Grva(kSetPositionYawFn))))(cap, p, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        guard = 0;
        Log("FormPinWarp: 669AB8 faulted on chr %llX - disabled", (unsigned long long)cap);
        return false;
    }
    return true;
}
std::atomic<int> g_fh4Mask{0x7F};  // pc #56435 [Spirit] FH4Mask bits: 1 B440, 2 B444, 4 root+3A8, 8 root+248, 16 shell46 alpha, 32 FormPin, 64 pin warp
bool FormPin(uint64_t pchr, uint64_t cap) {
    if (!(g_fh4Mask.load() & 32)) return true;
    if (g_fhUntilEnd.load() && FormHideSealPresent(g_fhEnd.actorGlobal, cap) != 1) return false;
    float pos[4] = {};
    if (!Copy(pos, pchr + 0x110, 16)) return false;
    uint64_t ag = g_fhEnd.actorGlobal;  // only call into the game on a chr that is provably still in the actor table
    if (!ag) {  // FormHideUntilEnd off: same RIP-relative actor manager load as FormHideEndBegin, opcode-checked
        static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
        int32_t rel = 0;
        if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
        static bool noted = false;  // #163749: per frame - one note per process
        if (!ag && !noted) { noted = true; PSkip_Off("SoulCores", "FormPinWarp (2BF7EF actor manager guard)", "FormPinWarp"); }
    }
    const bool warped = g_fhWarp.load() && (g_fh4Mask.load() & 64) && FormHideSealPresent(ag, cap) == 1 && FormPinWarpCall(cap, pos);
    if (!warped && !WrBytes(cap + 0x110, pos, 16)) return false;
    static uint64_t loggedCap = 0;
    float m[12] = {}, sm[12] = {};
    const int ro = g_fhRotOff.load();
    if (ro > 0 && Copy(m, pchr + ro, sizeof(m)) && Copy(sm, cap + ro, sizeof(sm))) {
        bool unit = true;
        for (int r = 0; r < 3; ++r) {
            const float* a = m + r * 4; const float* b = sm + r * 4;
            const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], sn = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
            unit = unit && n > 0.98f && n < 1.02f && sn > 0.98f && sn < 1.02f;
        }
        const bool rot = unit && WrBytes(cap + ro, m, sizeof(m));
        uint64_t comp = 0, xf = 0;
        if (rot && warped && Rd(cap + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) {  // 1C27010's transform-dirty mark after the rows
            uint32_t fl = 0;
            if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); }
        }
        if (loggedCap != cap) {
            loggedCap = cap;
            Log("FormPin first: rot +%X player fwd=%.3f %.3f %.3f seal fwd=%.3f %.3f %.3f copied=%d warp=%d pos=%.2f %.2f %.2f", ro,
                m[8], m[9], m[10], sm[8], sm[9], sm[10], rot, warped, pos[0], pos[1], pos[2]);
        }
    }
    return true;
}
// human #130649: once the stick is allowed, the attack keeps playing but must not walk the yokai.
// The player position is the only position. Facing follows the player every frame, not the press yaw.
// The input tick runs before that root motion, so HkMotionSpeed calls this again once the move is in the body.
static void FormSteerHold(uint64_t player, uint64_t seal, double now) {
    // TASK #140119 (Gaki Chief 92E03 hung the game thread 0.07 s after its seal despawned by itself, 3 of 3 runs): the steer hold kept
    // writing position/yaw into the freed seal before the seal-despawn end ran. Same rule as 4d94344b: never write a seal that is not
    // provably in the actor table (unreadable table = no write).
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1) {
        static uint64_t goneLogged = 0;
        if (goneLogged != seal) { goneLogged = seal; Log("FormSteer hold: seal %llX is not in the actor table - no pin/write t=%.3f", (unsigned long long)seal, now); }
        return;
    }
    FormPin(player, seal);
    float pos[4] = {};
    if (!Copy(pos, player + 0x110, 12) || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return;
    uint64_t prm = 0, comp = 0;
    if (Rd(seal + 0x3B0, prm) && prm && Rd(prm + 0x30, comp) && comp)
        WrBytes(comp + 0x70, pos, 12);
    const int ro = g_fhRotOff.load();
    float rows[12] = {};
    if (ro <= 0 || !Copy(rows, player + ro, sizeof(rows))) return;
    const float yaw = std::atan2(rows[8], rows[10]);
    if (!std::isfinite(yaw)) return;
    if (comp) {
        WrBytes(comp + 0xA4, &yaw, 4);
        WrBytes(comp + 0x200, &yaw, 4);
    }
    static double next = 0;
    static uint64_t logged = 0;
    if (logged != seal || now >= next) {
        Log("FormSteer hold: body pinned, facing %.1f deg (live) t=%.3f", yaw * 57.29578f, now);
        logged = seal;
        next = now + 1.0;
    }
}
// pc #56910 [Spirit] FormFollowSeal: traveling soul cores (d-pad DOWN) move their yokai away from the player, so FormPin (seal -> player)
// would hold it in place. 1 = every frame warp the hidden player onto the seal (669AB8 on the player + its rotation rows), camera keeps
// following the player, who reappears where the yokai stops. 2 = auto: seal bound from the spawn hit (no FormSlot0 capture) -> follow; else no pin for the first FormFollowProbeMs after the seal is bound;
// seal moved >= FormFollowCm (default 400, was 150) from its first position -> follow, else pin as before. 0 = off (pin only).
std::atomic<int> g_fhFollow{0}, g_fhFollowProbeMs{600}, g_fhFollowCm{400};
