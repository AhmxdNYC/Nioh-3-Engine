// forms_camera.inc - form camera, form size, FormKey input hook (bosslog.cpp 9902-10705).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// TASK #148015 (human #148009/#148010/#148016): during a Soul Transformation the game camera is based on the yokai, not the
// hidden player. The camera picks its origin chr in 3B5B88: [topcam+5B8] if set, else PlayerCharacterGet(0); 2AEAA8 copies it
// into cam+4B8 each frame and 2AB9F8 frames the lock-on target from [[origin+3B0]+8]+AE0. The game's own event command
// 20DD72C(chr) sets that override on the top camera and 20D4F28() releases it (66FC28 uses both). Transform only (FormHide4
// hides the player; summons never get here). Game thread.
static int CamOriginCall(uint64_t chr) {
    __try {
        if (chr) ((void (*)(uint64_t))(GameAt(Grva(kCameraFollowFn))))(chr);
        else ((void (*)())(GameAt(Grva(kCameraReleaseFn))))();
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
static uint64_t LockTargetOf(uint64_t chr) {
    uint64_t c = 0, st = 0, t = 0;
    if (chr && Copy(&c, chr + 0x3B0, 8) && c && Copy(&st, c + 8, 8) && st) Copy(&t, st + 0xAE0, 8);
    return t;
}
void SoulCameraOriginTick(uint64_t player, uint64_t seal, bool active) {
    static uint64_t onSeal = 0; static double nextLog = 0;
    const bool want = active && g_cameraOnYokai.load() && Grva(kCameraFollowFn) && Grva(kCameraReleaseFn);
    if (want && onSeal != seal) {
        const int rc = CamOriginCall(seal);
        onSeal = rc == 0 ? seal : 0;
        Log("SoulCamera origin -> yokai %llX rc=%d (lock target player=%llX yokai=%llX)", (unsigned long long)seal, rc,
            (unsigned long long)LockTargetOf(player), (unsigned long long)LockTargetOf(seal));
        nextLog = Now() + 1;
    } else if (!want && onSeal) {
        const int rc = CamOriginCall(0);
        Log("SoulCamera origin -> player (released) rc=%d", rc);
        onSeal = 0;
    } else if (onSeal && Now() >= nextLog) {
        nextLog = Now() + 1;
        Log("SoulCamera origin on yokai %llX: lock target player=%llX yokai=%llX", (unsigned long long)onSeal,
            (unsigned long long)LockTargetOf(player), (unsigned long long)LockTargetOf(onSeal));
    }
}
// SoulCameraVerticalTick helpers (split #163592)
static __forceinline void SoulCameraSessionEndLog(const bool active, const double& cap, const uint64_t& serial, const float& maxY) {
    if(g_cameraVerticalSession.load() && (!active || cap!=g_fh4.capT)) {
        Log("SoulCamera press=%llu max seal dY=%.2f (absolute seal-player Y)",serial,maxY);
        g_cameraVerticalSession.store(0);
    }
}
void SoulCameraVerticalTick(uint64_t player) {
    static soulcamera::Target target;
    float sp[4]={},pp[4]={};
    const uint64_t seal=g_fh4.seal;
    // All reads go through SEH Copy. Membership precedes actor reads; stable
    // key/root checks bracket the position copy to reject a recycled identity.
    static uint64_t boundSeal=0,boundRoot=0;static uint32_t boundKey=0;
    static double boundCap=-1;static bool rejected=false;
    if(boundCap!=g_fh4.capT || boundSeal!=seal) {
        boundCap=g_fh4.capT;boundSeal=seal;boundRoot=0;boundKey=0;rejected=false;
    }
    uint64_t rootBefore=0,rootAfter=0;uint32_t keyBefore=0,keyAfter=0;
    bool valid=g_cameraFollowVertical.load()!=0 && player && g_fh4.owner==player && seal && !rejected &&
        FormHideSealPresent(g_fhEnd.actorGlobal,seal)==1 &&
        Copy(&keyBefore,seal,4) && keyBefore && Copy(&rootBefore,seal+0x20,8) && rootBefore;
    if(valid) {
        if(!boundRoot){boundRoot=rootBefore;boundKey=keyBefore;}
        valid=rootBefore==boundRoot && keyBefore==boundKey &&
            Copy(sp,seal+0x110,16) && Copy(pp,player+0x110,16) &&
            Copy(&keyAfter,seal,4) && Copy(&rootAfter,seal+0x20,8) &&
            keyAfter==boundKey && rootAfter==boundRoot;
        if(!valid)rejected=true; // never adopt recycled storage within this capture
    }
    static uint64_t serial=0; static double cap=-1; static float maxY=0;
    const bool active=valid && std::isfinite(sp[1]) && std::isfinite(pp[1]);
    SoulCameraSessionEndLog(active, cap, serial, maxY);
    if(active && !g_cameraVerticalSession.load()) {
        cap=g_fh4.capT;maxY=0;g_cameraVerticalSession.store(++serial);
    }
    SoulCameraOriginTick(player,seal,active);
    {   // pc2 #148479: camera distance x sqrt(drawn size), 1..CameraSizeMaxPct/100, only while the camera is on the yokai
        float k=1.f; const float r=active && g_cameraOnYokai.load() ? FormDrawnSize(seal) : 0.f;
        if(r>1.f) k=(std::min)(std::sqrt(r),g_cameraSizeMax.load());
        static float logged=1.f; if(std::fabs(k-logged)>0.01f){Log("SoulCamera distance x%.2f (yokai drawn size x%.2f)",k,r);logged=k;}
        g_cameraSizeScale.store(k);
    }
    const float y=target.Sample(player,seal,g_fh4.capT,sp[1],pp[1],active);
    maxY=(std::max)(maxY,std::fabs(y));
    g_cameraVerticalTarget.store(y);g_cameraVerticalStamp.store(GetTickCount64());
}
extern "C" __declspec(dllexport) float Nioh3SoulCores_CameraVerticalTarget() {
    if(!g_cameraFollowVertical.load() || GetTickCount64()-g_cameraVerticalStamp.load()>250)return 0;
    return g_cameraVerticalTarget.load();
}
extern "C" __declspec(dllexport) float Nioh3SoulCores_CameraSizeScale() {
    if(GetTickCount64()-g_cameraVerticalStamp.load()>250)return 1.f;
    return g_cameraSizeScale.load();
}
extern "C" __declspec(dllexport) uint64_t Nioh3SoulCores_CameraVerticalSession() {
    if(!g_cameraFollowVertical.load() || GetTickCount64()-g_cameraVerticalStamp.load()>250)return 0;
    return g_cameraVerticalSession.load();
}
void FkSlot0Tick(uint64_t pchr) {  // game thread
    SealLifeTick();
    FormHideDirectTick(pchr);  // also restores a mode-3 hide after mode/capture changes
    FormHide4Tick(pchr);
    SoulCameraVerticalTick(pchr);
    if (const int mode = g_fhMode.load(); mode && mode != 3 && mode != 4) FormHideTick(pchr);  // pc #55327: native modes unchanged
    static uint64_t kicked = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (g_fs0Active.load() && cap && kicked != cap && g_fs0Mode.load() != 9 && Now() - g_fs0CapT >= 0.3) {
        kicked = cap;
        if (g_fzsMode.load()) {  // ally/pc #55150 [Spirit] FormZeroSlot=1: zero the player kind-0 slot +2C0..+2F7 (902C00 copies it into obj +190.. / +2A4..)
            const uint64_t ps = g_fs0FirstK0.load();
            char hb[0x38 * 3 + 4];
            Hex(hb, sizeof(hb), ps + 0x2C0, 0x38);
            static const uint8_t z[0x38] = {};
            const bool ok = ps && WrBytes(ps + 0x2C0, z, sizeof(z));
            Log("FormZeroSlot player slot %llX +2C0..+2F7 zeroed ok=%d (was %s)", (unsigned long long)ps, ok, hb);
        }
        Fs0Reload(pchr, "player after FormSlot0 apply");
        SwArm(g_fs0FirstK0.load(), "after-apply");
        SpArm();
    }
    {   // ally #55149 [Spirit] FormObjFix=1: 0.6 s after the capture (the player kind-0 slot has committed its own 40244A obj by then), copy the
        // seal obj's fields that differ onto the player obj: +004 dword (P=1 S=0), +190..+1AF (slot +2C0/+2D0 transform block, P 24.8/20.1/16.1 S 0),
        // +2A4 (slot +2F0), +2AC dword. 2 = also +370..+397 (P 30.0/-4.0/2, S 0/+4.0/-1). Logs before/after.
        static uint64_t fx = 0;
        if (g_foxMode.load() && g_fs0Active.load() && cap && fx != cap && Now() - g_fs0CapT >= 0.6) {
            fx = cap;
            uint64_t po = 0, so = 0;
            const uint64_t ps = g_fs0FirstK0.load(), ss = g_spSealSlot.load();
            if (ps) Rd(ps + 0x10, po);
            if (ss) Rd(ss + 0x10, so);
            uint32_t pid = 0, sid = 0;
            Rd(po, pid);
            Rd(so, sid);
            if (!po || !so || (pid >> 4) != (sid >> 4)) {
                Log("FormObjFix skipped: player obj=%llX id %X, seal obj=%llX id %X (need both, same id)", (unsigned long long)po, pid >> 4, (unsigned long long)so, sid >> 4);
            } else {
                struct { uint32_t off, len; } rg[] = {{0x4, 4}, {0x190, 0x20}, {0x2A4, 4}, {0x2AC, 4}, {0x370, 0x28}};
                const int n = g_foxMode.load() >= 2 ? 5 : 4;
                char hb[0x28 * 3 + 4], ha[0x28 * 3 + 4];
                for (int i = 0; i < n; ++i) {
                    uint8_t buf[0x28];
                    Hex(hb, sizeof(hb), po + rg[i].off, rg[i].len);
                    const bool ok = Copy(buf, so + rg[i].off, rg[i].len) && WrBytes(po + rg[i].off, buf, rg[i].len);
                    Hex(ha, sizeof(ha), po + rg[i].off, rg[i].len);
                    Log("FormObjFix player obj %llX +%03X ok=%d before %s after %s", (unsigned long long)po, rg[i].off, ok, hb, ha);
                }
            }
        }
    }
    {   // pc #54948 FormApply: 0.1 s and 1.0 s after the kick (kick = capture + 0.3 s)
        static uint64_t fa1 = 0, fa2 = 0;
        const double dt = Now() - g_fs0CapT;
        if (g_faMode.load() && g_fs0Active.load() && cap && kicked == cap) {
            if (fa1 != cap && dt >= 0.4) { fa1 = cap; FaApply(pchr, 1); }
            if (fa2 != cap && dt >= 1.3) { fa2 = cap; FaApply(pchr, 2); }
        }
        if (g_fcMode.load() && g_fs0Active.load() && cap && kicked == cap) FcTick(pchr, dt);  // pc #55034 FormCommit
        if (g_fatMode.load() && g_fs0Active.load() && cap && kicked == cap) FatTick(pchr, dt);  // pc #55111 FormAttach
    }
    const bool timeout = g_fs0Active.load() && Now() - g_fs0CapT > 60.0 && !FormHideEndHolding(pchr, cap);
    if (g_fs0Restore.exchange(0) || timeout) {
        if (g_fs0Active.exchange(0)) {
            g_fs0DoneChr.store(cap);
            // pc #56639: mode 9 is capture only (nothing swapped), so nothing to reload; the 60 s reload wrote -1 into 64 cached slots after a
            // shrine/area reload had freed them (crash at title: pointer 27A'FFFFFFFF).
            if (g_fs0Mode.load() != 9 && pchr == g_fs0SlotChr) Fs0Reload(pchr, timeout ? "player after FormSlot0 restore (60 s)" : "player after FormSlot0 restore");
            else Log("FormSlot0 restore%s: capture cleared, no slot reload (mode %d) t=%.3f", timeout ? " (60 s)" : "", g_fs0Mode.load(), Now());
        }
        g_fs0Id.store(0);
        g_fs0CapChr.store(0);
        kicked = 0;
    }
}
uint64_t FkPack(uint64_t key) {
    uint64_t m = 0;
    const uintptr_t fn = GFn(Grva(kTableFindFn), "soul core key pack 133440 (game address not found)");
    if (!fn || !Grva(kTableMgrGlobal) || !Rd(GameAt(Grva(kTableMgrGlobal)), m) || !m) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint64_t))fn)(m, key);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uint64_t FkModel(uint64_t key, int& fault) {
    fault = 0;
    const uintptr_t fn = GFn(Grva(kFormModelFn), "soul core model lookup 1175400 (game address not found)");
    if (!fn) { fault = 1; return 0; }
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(key, 3);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = 1;
        return 0;
    }
}
uint64_t FkGameKey(uint32_t id) {  // 0x134314(-, id) = 0x300000000 + id with the game's optional remap (SetForm 74C675)
    const uintptr_t fn = GFn(Grva(0x134314), "soul core game key 134314 (game address not found)");
    if (!fn) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(0, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// #136368 (human #136365/#136374: 'weird delay' on the first one or two uses after starting the game). Live pid 51048: the first use of
// 5216E bound its yokai 2.06 s after the press (cold-wait, the game loading that character), every later use 0.42 s; no mod work
// in the gap (60 fps held). Fix, every core: once the equipped cores are known, request each one's character resources with the
// game's own Load::Character call (3F9E58(id,2,0), the Training boss preload) and hold that ref while it stays equipped; an
// unequipped core's ref goes back with 1C1DF80(id,0) (exact inverse). Already loaded = no ref taken. [Spirit] FormPreloadCores=0: off.
std::atomic<int> g_formPreload{1};
uint64_t FkGameKey(uint32_t id);
uint64_t FkPack(uint64_t key);
bool CoreResReady(uint32_t id) {
    if (!id) return false;
    const uint64_t key = FkGameKey(id);
    const uint64_t e = key ? FkPack(key) : 0;
    uint8_t v = 0;
    return e && Rd(e + 0x2C8, v) && v != 0;
}
// TASK #143219 (human #143217): soul core smoke preload check. Static RE D:/nioh3-re/formsize-143133/re-smoke.md: EffectCreate 4CE90C
// resolves an id through 0x4CFA64(0, id), a pure map lookup that is non-zero only once a loaded effect file registered that id; a miss
// spawns nothing (no late spawn, no queued load). The smoke comes with the yokai's character pack, which FormPreloadCores already loads
// with 3F9E58, so when each equipped core is ready this checks every smoke id (shared cover/exit smoke 62557 62DF5, the learned exit
// centre ids, SealExitFxId) and logs which are ready before the first use. [Spirit] FormPreloadSmoke=0: off.
std::atomic<int> g_formPreloadSmoke{1};
static bool FxIdRegistered(uint32_t id) {
    const uint32_t r = Grva(0x4CFA64);
    if (!r) return false;
    __try { return ((uint32_t(*)(uint64_t, uint32_t))(g_base + r))(0, id) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void FormPreloadSmokeCheck(int y, uint32_t core) {
    if (!g_formPreloadSmoke.load()) return;
    uint32_t ids[32]; int n = 0;
    auto add = [&](uint32_t v) { if (!v || n >= 32) return; for (int i = 0; i < n; ++i) if (ids[i] == v) return; ids[n++] = v; };
    add(0x62557); add(0x62DF5);
    for (int i = 0; i < g_fxrCtrN; ++i) add(g_fxrCtr[i]);
    for (int i = 0; i < g_sxfN; ++i) add(g_sxfIds[i]);
    int ready = 0; char miss[256] = {}; size_t m = 0;
    for (int i = 0; i < n; ++i) {
        if (FxIdRegistered(ids[i])) ++ready;
        else if (m + 8 < sizeof miss) m += (size_t)snprintf(miss + m, sizeof miss - m, " %X", ids[i]);
    }
    Log("FormPreload smoke Y%d core %X: %d/%d smoke effects ready before the first use%s%s", y + 1, core, ready, n, ready < n ? ", not ready:" : "", miss);
}
struct CorePre { uint32_t id = 0; double reqT = -1; bool held = false, done = false; };
CorePre g_corePre[2];
// #136427 (regression): the live yokai holds no type-3 ref of its own (notes/rva-1C1DF80-2026-10-15.md s3), so an Equip core swap
// mid-form must not drop our ref while that core's yokai is out: a release waits here until no form and no ghost seal are alive.
uint32_t g_preRelease[8]; int g_preReleaseN = 0;
void CorePreloadTick() {  // game thread (PickPoll), 4 Hz
    static double last = -100;
    const double now = Now();
    if (now - last < 0.25) return;
    last = now;
    const bool busy = PickFormActive() || PickGhostAlive();
    if (g_preReleaseN && !busy) {
        for (int i = 0; i < g_preReleaseN; ++i) {
            if (const uint32_t rel = Grva(kCoreReleaseFn)) {
                __try { ((void (*)(uint32_t, uint32_t))(g_base + rel))(g_preRelease[i], 0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            }
            Log("FormPreload core %X: deferred ref released (1C1DF80), form over", g_preRelease[i]);
        }
        g_preReleaseN = 0;
    }
    const bool on = g_formPreload.load() != 0 && g_equippedReady.load() && (gamerva::g_known || IsDlc2());
    for (int y = 0; y < 2; ++y) {
        CorePre& p = g_corePre[y];
        const uint32_t id = on ? g_equippedCore[y].load() : p.id;  // off / not ready: keep what we hold (a load screen must not drop it)
        if (id == p.id) {
            if (p.held && !p.done && (CoreResReady(id) || now - p.reqT > 30.0)) {
                p.done = true;
                Log("FormPreload Y%d core %X: %s %.0f ms after the request", y + 1, id, CoreResReady(id) ? "ready" : "still not ready", (now - p.reqT) * 1000.0);
                FormPreloadSmokeCheck(y, id);  // TASK #143219
            }
            continue;
        }
        if (p.held && p.id) {
            const uint32_t old = p.id;
            if (busy && g_preReleaseN < (int)(sizeof g_preRelease / sizeof g_preRelease[0])) {
                g_preRelease[g_preReleaseN++] = old;
                Log("FormPreload Y%d core %X unequipped during a form: ref release deferred until the form ends", y + 1, old);
            } else {
                if (const uint32_t rel = Grva(kCoreReleaseFn)) {
                    __try { ((void (*)(uint32_t, uint32_t))(g_base + rel))(old, 0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
                }
                Log("FormPreload Y%d core %X unequipped: ref released (1C1DF80)", y + 1, old);
            }
        }
        p = CorePre{};
        p.id = id;
        if (!id) continue;
        if (CoreResReady(id)) { p.done = true; Log("FormPreload Y%d core %X: already loaded, no request", y + 1, id); FormPreloadSmokeCheck(y, id); continue; }
        bool fault = false;
        const uint32_t reqFn = Grva(0x3F9E58);
        if (!reqFn) fault = true;
        else { __try { ((void (*)(uint32_t, uint32_t, uint32_t))(g_base + reqFn))(id, 2, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { fault = true; } }
        p.held = !fault; p.reqT = now; p.done = fault;
        Log("FormPreload Y%d core %X: %s t=%.3f", y + 1, id, fault ? "request faulted (left to the first use)" : "character resources requested (3F9E58)", now);
    }
}
uint64_t FkRec(uint32_t id) {
    uint64_t ctx = 0, db = 0;
    const uintptr_t fn = GFn(Grva(kSoulCoreRecFn), "soul core record lookup 3748E0 (game address not found)");
    if (!fn || !Grva(kDataDbGlobal) || !Rd(GameAt(Grva(kDataDbGlobal)), ctx) || !ctx || !Rd(ctx + 0x3F0, db) || !db) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(db, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uint32_t FkPlayerSlot0Off() {
    static std::atomic<uint32_t> cached{0};
    uint32_t v = cached.load(std::memory_order_relaxed);
    if (v) return v;
    v = 0xCDu * 0x18u;
    const uint32_t callRva = Grva(0x23A910B);
    uint8_t c[5] = {}, f[36] = {};
    if (g_base && callRva && Copy(c, g_base + callRva, sizeof(c)) && c[0] == 0xE8) {
        int32_t rel = 0;
        memcpy(&rel, c + 1, 4);
        if (Copy(f, g_base + callRva + 5 + rel, sizeof(f)) && f[19] == 0x48 && f[20] == 0x63 && f[21] == 0xC1) {
            if (f[22] == 0x48 && f[23] == 0x8D && f[24] == 0x0C && f[25] == 0x40 &&
                f[26] == 0x48 && f[27] == 0x8B && f[28] == 0x84 && f[29] == 0xCA) {
                uint32_t off = 0;
                memcpy(&off, f + 30, 4);
                if (off >= 0x100u && off <= 0x4000u) v = off;
            } else if (f[22] == 0x48 && f[23] == 0x05 && f[28] == 0x48 && f[29] == 0x8D && f[30] == 0x04 && f[31] == 0x40) {
                uint32_t idx = 0;
                memcpy(&idx, f + 24, 4);
                if (idx >= 0x10u && idx <= 0x400u) v = idx * 0x18u;
            }
        }
    }
    cached.store(v, std::memory_order_relaxed);
    return v;
}
uint64_t FkPlayer() {
    uint64_t pt = 0, pl = 0;
    return G_PTAB && Rd(G_PTAB, pt) && pt && Rd(pt + FkPlayerSlot0Off(), pl) ? pl : 0;
}
// pc #55219 [Spirit] EquipDiff=1, log only: which player structure changes when one armor piece is equipped. A side thread snapshots every
// 250 ms: player chr 0..0x10000 (incl. the chr+9F0 part slots and the part-46 slot at ~chr+9F90), appearance blk [chr+560] 0..0x840, and the
// first 0x400 of every object pointer found at slot+10 for the 64 slots after chr+A10 (stride 0x340). Trigger = blk dword +814 goes 0 -> !0 or
// the record blk+C..+53C changes. before = snapshot 0.5 s before the trigger, after = 2 s after it; noise = offsets that also differ between two
// pre-trigger snapshots (0.75 s / 0.5 s before). Logs every non-noise differing qword (cap 500 lines per trigger, 3 triggers).
struct EdSnap { uint64_t chr, blk; double t; uint8_t c[0x10000]; uint8_t b[0x840]; uint64_t obj[64]; uint8_t o[64][0x400]; };
static EdSnap* g_edRing = nullptr;  // 4 entries
static void EdTake(EdSnap& s, uint64_t chr) {
    s.chr = chr;
    s.t = Now();
    s.blk = 0;
    Rd(chr + 0x560, s.blk);
    if (!Copy(s.c, chr, sizeof(s.c))) memset(s.c, 0, sizeof(s.c));
    if (!s.blk || !Copy(s.b, s.blk, sizeof(s.b))) memset(s.b, 0, sizeof(s.b));
    const uint32_t slotBase = ActorHiOff(0xA10);
    for (int i = 0; i < 64; ++i) {
        s.obj[i] = 0;
        Rd(chr + slotBase + (uint64_t)i * 0x340 + 0x10, s.obj[i]);
        if (!s.obj[i] || !Copy(s.o[i], s.obj[i], 0x400)) memset(s.o[i], 0, 0x400);
    }
}
static uint32_t EdRecHash(const EdSnap& s) {
    uint32_t h = 2166136261u;
    for (int i = 0xC; i < 0x53C; ++i) h = (h ^ s.b[i]) * 16777619u;
    return h;
}
static int EdDiff(const char* tag, const uint8_t* a, const uint8_t* b, const uint8_t* n0, const uint8_t* n1, size_t len, uint64_t base, int budget) {
    int lines = 0, noisy = 0, diffs = 0;
    for (size_t off = 0; off + 8 <= len; off += 8) {
        if (!memcmp(a + off, b + off, 8)) continue;
        if (memcmp(n0 + off, n1 + off, 8)) { ++noisy; continue; }
        ++diffs;
        if (lines < budget) {
            uint64_t x, y;
            memcpy(&x, a + off, 8);
            memcpy(&y, b + off, 8);
            Log("EquipDiff %s +%05zX (%llX): %016llX -> %016llX", tag, off, (unsigned long long)(base + off), (unsigned long long)x, (unsigned long long)y);
            ++lines;
        }
    }
    Log("EquipDiff %s: %d changed qwords (%d logged), %d noisy skipped", tag, diffs, lines, noisy);
    return lines;
}
// EdThread helpers (split #161540)
static void EdDiffAll(uint64_t chr, const EdSnap& before, const EdSnap* after, const EdSnap& old) {
    int budget = 500;
    budget -= EdDiff("CHR", before.c, after->c, old.c, before.c, sizeof(before.c), chr, budget);
    budget -= EdDiff("BLK", before.b, after->b, old.b, before.b, sizeof(before.b), before.blk, budget > 0 ? budget : 0);
    for (int i = 0; i < 64 && budget > 0; ++i) {
        if (before.obj[i] != after->obj[i]) {
            Log("EquipDiff SLOT %d (+%X) obj %llX -> %llX", i, ActorHiOff(0xA10) + i * 0x340, (unsigned long long)before.obj[i], (unsigned long long)after->obj[i]);
            --budget;
        } else if (before.obj[i]) {
            char tg[32];
            snprintf(tg, sizeof(tg), "SLOT%d.OBJ", i);
            budget -= EdDiff(tg, before.o[i], after->o[i], old.o[i], before.o[i], 0x400, before.obj[i], budget);
        }
    }
}
DWORD WINAPI EdThread(LPVOID) {
    g_edRing = (EdSnap*)VirtualAlloc(nullptr, sizeof(EdSnap) * 6, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_edRing) { Log("EquipDiff: no memory"); return 0; }
    EdSnap* after = g_edRing + 4;
    EdSnap* tmp = g_edRing + 5;
    int n = 0, triggers = 0;
    uint32_t lastDirty = 0, lastHash = 0;
    bool haveHash = false;
    Log("EquipDiff: armed (snapshot every 250 ms, trigger = blk+814 0->!0 or record change)");
    while (triggers < 3) {
        Sleep(250);
        const uint64_t chr = FkPlayer();
        if (!chr) { n = 0; haveHash = false; continue; }
        EdSnap& cur = g_edRing[n % 4];
        EdTake(cur, chr);
        ++n;
        uint32_t dirty = 0;
        memcpy(&dirty, cur.b + 0x814, 4);
        const uint32_t h = EdRecHash(cur);
        // ally #55240 run: removing the chest piece fired neither trigger (the player wears a fixed appearance), so also trigger on any chr+A10
        // slot obj change, or by hand: the file EquipDiff.go next to the ASI (deleted when seen; 'touch' it right before the change)
        static uint64_t lastObjSum = 0;
        uint64_t objSum = 0;
        for (int i = 0; i < 64; ++i) objSum = objSum * 31 + cur.obj[i];
        wchar_t gof[MAX_PATH];
        swprintf_s(gof, L"%sEquipDiff.go", ModDir());
        const bool manual = GetFileAttributesW(gof) != INVALID_FILE_ATTRIBUTES && DeleteFileW(gof);
        const bool slotTrig = n > 4 && lastObjSum && objSum != lastObjSum;
        lastObjSum = objSum;
        if (manual) Log("EquipDiff: manual trigger file seen");
        const bool trig = n > 4 && (manual || slotTrig || (cur.blk && ((dirty && !lastDirty) || (haveHash && h != lastHash))));
        const uint32_t ld = lastDirty, lh = lastHash;
        lastDirty = dirty;
        lastHash = h;
        haveHash = cur.blk != 0;
        if (!trig) continue;
        ++triggers;
        // ring: cur = n-1, before = n-3 (0.5 s), noise pair = n-4 (0.75 s) vs n-3
        EdSnap& before = manual ? cur : g_edRing[(n - 3) % 4];
        EdSnap& old = manual ? g_edRing[(n - 2) % 4] : g_edRing[(n - 4) % 4];
        Log("EquipDiff TRIGGER #%d%s chr=%llX blk=%llX +814 %08X -> %08X rec hash %08X -> %08X t=%.3f (before t=%.3f)", triggers,
            manual ? " (manual, after = +12 s)" : slotTrig ? " (slot obj change)" : "", (unsigned long long)chr,
            (unsigned long long)cur.blk, ld, dirty, lh, h, cur.t, before.t);
        Sleep(manual ? 12000 : 2000);  // manual: 12 s to make the change in the menu and close it
        EdTake(*after, chr);
        if (after->chr != before.chr) { Log("EquipDiff: player chr changed, skipped"); continue; }
        EdDiffAll(chr, before, after, old);
        (void)tmp;
        n = 0;  // rebuild the baseline ring
    }
    Log("EquipDiff: done (%d triggers)", triggers);
    return 0;
}
void EdStart() {
    if (!g_base) g_base = g_img.base;
    if (!G_PTAB) G_PTAB = Site("g:PlayerTab");
    HANDLE t = CreateThread(nullptr, 0, &EdThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}
struct FkChr {
    uint64_t chr, M, m8, m10, key, gkey, model, pack;
    uint32_t w0, idx;
    int loaded, fault;
};
void FkRead(uint64_t chr, FkChr& o) {
    memset(&o, 0, sizeof(o));
    o.chr = chr;
    o.loaded = -1;
    if (!chr) return;
    Rd(chr, o.w0);
    o.key = 0x300000000ull + (o.w0 >> 4);
    o.gkey = FkGameKey(o.w0 >> 4);
    if (Rd(chr + 0x50, o.M) && o.M) {
        Rd(o.M + 8, o.m8);
        Rd(o.M + 0x10, o.m10);
        Rd(o.M + 0xA0, o.idx);
    }
    o.pack = FkPack(o.key);
    uint8_t l = 0;
    if (o.pack && Rd(o.pack + 0x2C8, l)) o.loaded = l;
    o.model = FkModel(o.key, o.fault);
}
void FkLogChr(const char* who, const FkChr& c) {
    Log("FormKey %s chr=%llX [chr]=%X id=[chr]>>4=%X key=%llX gamekey(134314)=%llX pack=%llX loaded=%d model=1175400(key,3)=%llX fault=%d M=[chr+50]=%llX [M+8]=%llX [M+10]=%llX idxA0=%u match8=%d match10=%d",
        who, (unsigned long long)c.chr, c.w0, c.w0 >> 4, (unsigned long long)c.key, (unsigned long long)c.gkey, (unsigned long long)c.pack, c.loaded,
        (unsigned long long)c.model, c.fault, (unsigned long long)c.M, (unsigned long long)c.m8, (unsigned long long)c.m10, c.idx & 0xFF,
        c.model && c.model == c.m8, c.model && c.model == c.m10);
}
// 2916C5C entry (rcx = spirit mgr): creator inputs [mgr+0x10] and rec+0x38 charId (logged when mgr/id changes)
void HkFormKeySpawn(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!g_fkOn.load() || a < 0x10000) return;
    uint32_t id = 0xFFFFFFFF;
    Rd(a + 0x10, id);
    const bool chg = g_fkMgr.exchange(a) != a;
    if (g_fkMgrId.exchange(id) == id && !chg) return;
    const uint64_t rec = id != 0xFFFFFFFF ? FkRec(id) : 0;
    uint32_t charId = 0;
    if (rec) Rd(rec + 0x38, charId);
    g_fkLogged.store(0);  // a new summon: log its chr again once it is loaded
    Log("FormKey creator 2916C5C mgr=%llX [mgr+10]=%u(0x%X) rec=%llX charId[rec+38]=%u(0x%X) t=%.3f", (unsigned long long)a, id, id,
        (unsigned long long)rec, charId, charId, Now());
}
int FkSetFormCall(uint64_t st, uint32_t x, int& ret) {
    const uintptr_t fn = GFn(Grva(kSetFormFn), "soul core SetForm call 74C2FC (game address not found)");
    if (!fn) return 1;
    __try {
        ret = ((uint8_t(*)(uint64_t, uint32_t))fn)(st, x);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
void FkSwap(uint64_t st, uint64_t key) {
    uint64_t pchr = 0, M = 0, m10a = 0, m10b = 0, d8a = 0, d8b = 0;
    uint32_t a68 = 0, a68b = 0;
    Rd(st + 0xE0, pchr);
    if (pchr && Rd(pchr + 0x50, M) && M) Rd(M + 0x10, m10a);
    Rd(st + 0xA68, a68);
    Rd(st + 0x1D8, d8a);
    uint32_t x = g_fkX.load();
    if (!x) x = a68 ? a68 : 0x6E73;
    if (x == a68) WrU32(st + 0xA68, 0);  // 74C608 returns early when id == [state+A68]
    g_fkHits = 0;
    g_fkCell = key;
    Log("FormKey swap called 74C2FC(state=%llX, X=%X) key=%llX A68 was %X chr=[state+E0]=%llX [[chr+50]+10]=%llX state+1D8=%llX", (unsigned long long)st, x,
        (unsigned long long)key, a68, (unsigned long long)pchr, (unsigned long long)m10a, (unsigned long long)d8a);
    int ret = -1;
    const int fault = FkSetFormCall(st, x, ret);
    const uint64_t left = g_fkCell;
    g_fkCell = 0;  // disarm (the stub clears it itself when it fires)
    if (M) Rd(M + 0x10, m10b);
    Rd(st + 0xA68, a68b);
    Rd(st + 0x1D8, d8b);
    if (fault && x == a68) WrU32(st + 0xA68, a68);
    Log("FormKey swap ret al=%d fault=%d overrideHits=%ld cellLeft=%llX A68 %X -> %X [[chr+50]+10] %llX -> %llX state+1D8 %llX -> %llX", ret & 0xFF, fault, g_fkHits,
        (unsigned long long)left, a68, a68b, (unsigned long long)m10a, (unsigned long long)m10b, (unsigned long long)d8a, (unsigned long long)d8b);
}
// pc #56639: the player chr changed (title, area load): forget everything bound to the old one. Never call the game with the old actors.
void FormPlayerChange(uint64_t pchr) {
    static uint64_t last = 0;
    if (pchr == last) return;
    const uint64_t old = last;
    last = pchr;
    if (!old) return;
    const uint64_t held = g_sdHeld;
    g_sdHeld = 0; g_sdSkips = 0;
    g_fs0Active.store(0); g_fs0CapChr.store(0); g_fs0Id.store(0); g_fs0Restore.store(0);
    Log("FormReset player chr %llX -> %llX: dropped held seal %llX, FormSlot0 capture cleared, FormHide=4 owner %llX (ends as player-change)",
        (unsigned long long)old, (unsigned long long)pchr, (unsigned long long)held, (unsigned long long)g_fh4.owner);
}
// pc #56639: the human stayed invincible after a FormHide=4 form. The player's i-frame flag is ctrl+EA0 (Training frame meter, pc #35618;
// dodge sets it ~0.34 s). [Spirit] FormInvulnFix=1 (default): for 10 s after the form ends, an EA0 that stays set > 0.6 s is cleared.
// Also logs EA0 during/after the form and a diff of ctrl 0..0x1000 / chr 0..0xC000 (before the form vs. 1 s and 2 s after, stable values only).
std::atomic<int> g_fiFix{1};
struct FiSnap { uint8_t c[0x1000]; uint8_t p[0xC000]; bool ok; };
static FiSnap* g_fiSnap = nullptr;  // [0] before, [1] end+1 s, [2] end+2 s
static void FiTake(FiSnap& s, uint64_t ctrl, uint64_t chr) { s.ok = Copy(s.c, ctrl, sizeof(s.c)) && Copy(s.p, chr, sizeof(s.p)); }
static void FiDiff(const char* nm, const uint8_t* b, const uint8_t* a1, const uint8_t* a2, size_t n, int& lines) {
    for (size_t o = 0; o + 4 <= n && lines < 120; o += 4) {
        uint32_t vb, v1, v2;
        memcpy(&vb, b + o, 4); memcpy(&v1, a1 + o, 4); memcpy(&v2, a2 + o, 4);
        if (v1 != v2 || v1 == vb) continue;
        ++lines;
        Log("FormInvuln diff %s+%zX before %08X after %08X", nm, o, vb, v1);
    }
}
void FormInvulnTick(uint64_t ctrl, uint64_t pchr) {
    static bool was = false;
    static double endT = -1, stuck = -1, nextLog = 0;
    static int snaps = 0;
    const double now = Now();
    const uint32_t iframeOff = ActCtrlIframeOff();
    uint8_t e = 0;
    Rd(ctrl + iframeOff, e);
    if (g_fh4.owner && g_fh4.owner == pchr) {
        if (!was) {
            was = true;
            if (!g_fiSnap) g_fiSnap = new (std::nothrow) FiSnap[3];
            if (g_fiSnap) FiTake(g_fiSnap[0], ctrl, pchr);
            snaps = 1;
            Log("FormInvuln form start ctrl=%llX EA0=%u act=0x%X", (unsigned long long)ctrl, e, PlayerActId(pchr));
        } else if (now >= nextLog) {
            Log("FormInvuln during form EA0=%u act=0x%X", e, PlayerActId(pchr));
        }
        if (now >= nextLog) nextLog = now + 2;
        return;
    }
    if (was) { was = false; endT = now; stuck = -1; nextLog = 0; Log("FormInvuln form end EA0=%u act=0x%X", e, PlayerActId(pchr)); }
    if (endT < 0) return;
    const double dt = now - endT;
    if (dt > 10) { endT = -1; return; }
    if (g_fiSnap && snaps == 1 && dt >= 1.0) { FiTake(g_fiSnap[1], ctrl, pchr); snaps = 2; }
    if (g_fiSnap && snaps == 2 && dt >= 2.0) {
        FiTake(g_fiSnap[2], ctrl, pchr); snaps = 3;
        int lines = 0;
        if (g_fiSnap[0].ok && g_fiSnap[1].ok && g_fiSnap[2].ok) {
            FiDiff("ctrl", g_fiSnap[0].c, g_fiSnap[1].c, g_fiSnap[2].c, sizeof(g_fiSnap[0].c), lines);
            FiDiff("chr", g_fiSnap[0].p, g_fiSnap[1].p, g_fiSnap[2].p, sizeof(g_fiSnap[0].p), lines);
        }
        Log("FormInvuln diff done: %d stable changed dwords (snap ok %d%d%d)", lines, g_fiSnap[0].ok, g_fiSnap[1].ok, g_fiSnap[2].ok);
    }
    if (now >= nextLog) { nextLog = now + 1; Log("FormInvuln after form +%.1f s EA0=%u act=0x%X", dt, e, PlayerActId(pchr)); }
    if (!e) { stuck = -1; return; }
    if (stuck < 0) { stuck = now; return; }
    if (now - stuck > 0.6 && g_fiFix.load()) {
        const uint8_t z = 0;
        const bool ok = WrBytes(ctrl + iframeOff, &z, 1);
        Log("FormInvuln: ctrl+EA0 stuck at %u for %.2f s after the form - cleared ok=%d act=0x%X", e, now - stuck, ok, PlayerActId(pchr));
        stuck = -1;
    }
}
// 2E6C34 entry (rcx = input state; game thread): spirit chr check + the pending swap
// split from HkFormKeyInputBody (#160413): FormKey model / key-swap arming at the first load of a summon or seal chr
static void FkSpawnArm(uint64_t pchr, uint64_t schr, bool seal, const FkChr& s, const FkChr& p, uint64_t dkey) {
        if (seal && g_fkModelMode.load() && g_fkSwap.load() && ScOn()) {  // human #61869: forms OFF = no model / key swap
            if (s.m10 && s.m10 != p.m8 && s.m10 != p.m10) {
                g_fkSwap.store(0);
                g_fkMHits = 0;
                g_fkMVal = s.m10;
                g_fkMArmT = Now();
                g_fkMCell = s.m10;
                g_fkMSchr.store(schr);
                g_fkPartHits = 0;
                g_fkPartSwaps = 0;
                Log("FormKey PART armed FormPart=%d: seal chr=%llX sealBody[[schr+E8]+248]=%X F26C4(seal)=%X F26C4(player)=%X", g_fkPartMode.load(),
                    (unsigned long long)schr, FkSealBody(schr), FkBodyId(schr), FkBodyId(pchr));
                g_tenReq.store(1);  // the game's own LA transform request on the next 2E6C34 call
                Log("FormKey MODEL armed: 74C79D returns seal [[chr+50]+10]=%llX once (player M+8=%llX M+10=%llX); LA request 0x4E queued",
                    (unsigned long long)s.m10, (unsigned long long)p.m8, (unsigned long long)p.m10);
            } else {
                g_fkLogged.store(0);  // look at the next seal spawn (the 2nd figure)
                Log("FormKey MODEL: seal chr has no own slot-1 model (M+10=%llX) - waiting for the next spawn", (unsigned long long)s.m10);
            }
        } else if (!g_fkAppearMode.load() && ScOn() && g_fkSwap.exchange(0)) {  // FormAppear replaces the key swap
            uint64_t key = s.gkey ? s.gkey : s.key;
            if (dkey && (key == (p.gkey ? p.gkey : p.key) || !s.w0)) key = dkey;
            g_fkPendKey.store(key);
            g_fkPendT = Now();
            g_fkPendPolls = 0;
            Log("FormKey swap armed key=%llX: waiting for its pack (+2C8), timeout 5 s", (unsigned long long)key);
        }
}
// split from HkFormKeyInputBody (#160413): log the loaded summon / seal chr once and arm the swap
static void FkSpawnLoaded(uint64_t pchr, uint64_t mgr, uint64_t inst, uint64_t schr, uint64_t sst, bool seal, uint32_t sealDesc) {
    if (schr && sst == 2 && g_fkLogged.exchange(schr) != schr) {
        FkChr s, p;
        FkRead(schr, s);
        FkRead(pchr, p);
        uint32_t id = 0xFFFFFFFF, charId = 0;
        if (!seal) Rd(mgr + 0x10, id);
        const uint64_t rec = id != 0xFFFFFFFF ? FkRec(id) : 0;
        if (rec) Rd(rec + 0x38, charId);
        if (seal)
            Log("FormKey seal chr loaded (683F74/65A8A8 path) chr=%llX desc[0]=%X motion=%X t=%.3f", (unsigned long long)schr, sealDesc, g_fkSealMotion.load(), Now());
        else
            Log("FormKey summon loaded mgr=%llX inst=%llX state=%llu [mgr+10]=%u(0x%X) rec=%llX charId[rec+38]=%u(0x%X) t=%.3f", (unsigned long long)mgr,
                (unsigned long long)inst, (unsigned long long)sst, id, id, (unsigned long long)rec, charId, charId, Now());
        FkLogChr("spirit", s);
        FkLogChr("player", p);
        FkAppearLog(seal ? "seal" : "spirit", schr);
        FkAppearLog("player", pchr);
        if (seal && !g_fkAppSeal.load() && g_ppOn.load()) {  // pc2 #4045 run: the title screen used all 4000 lines; fresh budget at the first seal chr
            Log("PartProbe: budget reset at first seal chr (so far F3D78 %ld, 2C4450 %ld calls)", g_ppF3Hits, g_ppC4Hits);
            InterlockedExchange(&g_ppLines, 0);
        }
        if (seal && g_fkAppearMode.load() && ScOn()) FkAppearApply(pchr, schr);  // human #61869
        // ally #54204: the seal figures shared the player's model pointer. If the chr key is the player's own, use desc[0] as the body id.
        uint64_t dkey = 0, dpack = 0;
        uint8_t dl = 0;
        if (seal && sealDesc) {
            dkey = FkGameKey(sealDesc);
            if (!dkey) dkey = 0x300000000ull + sealDesc;
            dpack = FkPack(dkey);
            if (dpack) Rd(dpack + 0x2C8, dl);
            int f = 0;
            const uint64_t dm = FkModel(dkey, f);
            Log("FormKey seal desc key=%llX pack=%llX loaded=%u model=1175400(key,3)=%llX fault=%d sameAsPlayerKey=%d", (unsigned long long)dkey,
                (unsigned long long)dpack, dl, (unsigned long long)dm, f, (s.gkey ? s.gkey : s.key) == (p.gkey ? p.gkey : p.key));
        }
        FkSpawnArm(pchr, schr, seal, s, p, dkey);
    }
}
// FkModelSlotTick helpers (split #164678)
static __forceinline void FkRebuild(const uint64_t& pchr, const uint8_t& ix, bool& rebuilt, const double& ixOnT) {
    if (ix && !rebuilt && g_fkPartMode.load() >= 2 && g_fkPartSwaps == 0 && ixOnT && Now() - ixOnT > 0.3) {
        rebuilt = true;
        const LONG h0 = g_fkPartHits;
        const bool ok = FkRebuildParts(pchr);
        Log("FormKey PART forced rebuild F3478(chr+9F0,0) ok=%d part47 loads %ld -> %ld swaps=%ld t+%.2f s", ok, h0, g_fkPartHits, g_fkPartSwaps,
            Now() - g_fkMArmT);
    }
}
static __forceinline void FkIxLog(const uint64_t& a, const uint8_t& ix, uint8_t& lastIx, const uint64_t& slot, const uint64_t& cur) {
    if (ix != lastIx) {
        uint32_t a68 = 0;
        Rd(a + 0xA68, a68);
        Log("FormKey MODEL player idxA0 %u -> %u slot=%llX cur=%llX A68=%X t+%.2f s", lastIx, ix, (unsigned long long)slot, (unsigned long long)cur, a68,
            Now() - g_fkMArmT);
        lastIx = ix;
    }
}
static __forceinline void FkWrite(const uint64_t& slot, const uint64_t& cur, const uint8_t& ix, uint64_t& wSlot, uint64_t& wOld, double& lastRe) {
    if (slot && cur != g_fkMVal) {
        if (wSlot != slot) { wSlot = slot; wOld = cur; }
        const bool ok = WrBytes(slot, (const void*)&g_fkMVal, 8);
        if (Now() - lastRe > 1.0) {
            lastRe = Now();
            Log("FormKey MODEL WRITE active slot idx=%u [%llX] %llX -> %llX ok=%d t+%.2f s", ix, (unsigned long long)slot, (unsigned long long)cur,
                (unsigned long long)g_fkMVal, ok, Now() - g_fkMArmT);
        }
    }
}
static __forceinline void FkRestore(const bool& ended, uint64_t& wSlot, uint64_t& wOld, uint8_t& lastIx) {
    if (ended || Now() - g_fkMArmT > 90.0) {
        if (wSlot && wOld) {
            uint64_t v = 0;
            if (Rd(wSlot, v) && v == g_fkMVal) WrBytes(wSlot, &wOld, 8);
        }
        Log("FormKey MODEL %s: restored [%llX] <- %llX, hits74C79D=%ld part47Loads=%ld part47Swaps=%ld", ended ? "LA ended" : "TIMEOUT 90 s",
            (unsigned long long)wSlot, (unsigned long long)wOld, g_fkMHits, g_fkPartHits, g_fkPartSwaps);
        g_fkMSchr.store(0);
        if (g_fs0Active.load()) g_fs0Restore.store(1);
        wSlot = wOld = 0;
        lastIx = 0xFF;
        g_fkMCell = 0;
        g_fkMVal = 0;
    }
}
// split from HkFormKeyInputBody (#160413): model mode, keep the seal model in the player's active slot and restore it
static void FkModelSlotTick(uint64_t a, uint64_t pchr) {
    if (g_fkMVal) {  // model mode. ally #54340: the LA transform does not pass 74C79D; it switches the player's active slot ([M+A0] 0 -> 2) to
        // the LA model. So while armed, put the seal yokai's model into the ACTIVE slot [M+8+idx*8] (idx != 0) and keep it there; restore at idx 0.
        static uint64_t wSlot = 0, wOld = 0;
        static uint8_t lastIx = 0xFF;
        static double lastRe = 0;
        uint64_t M = 0;
        uint8_t ix = 0;
        if (Rd(pchr + 0x50, M) && M) Rd(M + 0xA0, ix);
        const uint64_t slot = M && ix ? M + 8 + 8ull * ix : 0;
        uint64_t cur = 0;
        if (slot) Rd(slot, cur);
        static double ixOnT = 0;
        static bool rebuilt = false;
        if (!ix) ixOnT = 0;
        else if (!ixOnT) { ixOnT = Now(); rebuilt = false; }
        FkRebuild(pchr, ix, rebuilt, ixOnT);
        FkIxLog(a, ix, lastIx, slot, cur);
        FkWrite(slot, cur, ix, wSlot, wOld, lastRe);
        const bool ended = wSlot && !ix;
        FkRestore(ended, wSlot, wOld, lastIx);
    }
}
// split from HkFormKeyInputBody (#160413): call FkSwap once the pending key's pack is loaded (5 s timeout)
static void FkPendKeyTick(uint64_t a) {
    if (const uint64_t key = g_fkPendKey.load()) {
        const uint64_t pack = FkPack(key);
        uint8_t l = 0;
        if (pack) Rd(pack + 0x2C8, l);
        ++g_fkPendPolls;
        if (l) {
            g_fkPendKey.store(0);
            Log("FormKey pack ready key=%llX pack=%llX after %d polls %.2f s", (unsigned long long)key, (unsigned long long)pack, g_fkPendPolls, Now() - g_fkPendT);
            FkSwap(a, key);
        } else if (Now() - g_fkPendT > 5.0) {
            g_fkPendKey.store(0);
            Log("FormKey swap TIMEOUT key=%llX pack=%llX loaded=%u after %d polls: not called", (unsigned long long)key, (unsigned long long)pack, l, g_fkPendPolls);
        }
    }
}
void HkFormKeyInputBody(uint64_t a) {
    uint64_t pchr = 0;
    Rd(a + 0xE0, pchr);
    const uint64_t pl = FkPlayer();
    if (!pchr || !pl || pchr != pl) return;  // pc #56639: only the live player (playerChr=0 at title/load ran this for every char, every frame)
    FormPlayerChange(pchr);
    FkAppearTick(pchr);
    FkSlot0Tick(pchr);
    FormInvulnTick(a, pchr);
    if (g_fkState.exchange(a) != a) Log("FormKey player state=%llX chr=[state+E0]=%llX playerChr=%llX", (unsigned long long)a, (unsigned long long)pchr, (unsigned long long)pl);
    const uint64_t mgr = g_fkMgr.load();
    uint64_t inst = 0, schr = 0, sst = 0;
    if (mgr && Rd(mgr + 0x128, inst) && inst) {
        Rd(inst + 0x30, schr);
        Rd(inst, sst);
    }
    bool seal = false;
    uint32_t sealDesc = 0;
    if (!(schr && sst == 2)) {  // no guardian spirit: the seal's 65A8A8 spawn
        if (const uint64_t c = g_fkSealChr.load()) {
            schr = c;
            sst = 2;
            seal = true;
            sealDesc = g_fkSealDesc.load();
        }
    }
    FkSpawnLoaded(pchr, mgr, inst, schr, sst, seal, sealDesc);
    FkModelSlotTick(a, pchr);
    FkPendKeyTick(a);
}
void HkFormKeyInput(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!g_fkOn.load()) return;
    __try {
        HkFormKeyInputBody(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_fkCell = 0;
        g_fkPendKey.store(0);
        Log("FormKey: exception in the input hook (swap disarmed; the game continues)");
    }
}
