// forms_steer.inc - form follow / steer (bosslog.cpp 3076-3868).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// human #130495 / #130513 / #130570 / #130619: [Spirit] FormSteer=1.
// The attack does not arm the stick. Idle is action 0x1. FormSteerCm arms only after that, if the
// physics body has then moved. A landing of 46-83 cm stays off. 0 = off.
// The character root (chr+0x110) is the spot the player follows. On 11-22 11:12 pm the still core
// 5129B moved 93-154 cm there, and the moving core 5216E moved 430-1300 cm while the stick stayed
// off, because that travel happened during the attack. FormSteerTravelCm (default 300) arms the
// stick when the root leaves its start by that far, attack or not. Attacks stay blocked.
// FormBlockLS is put back when the form ends. The keys are re-read about twice a second.
std::atomic<int> g_formSteer{0}, g_formSteerCm{10}, g_formSteerTravelCm{300}, g_formSteerMove{5};
// human #139904/#139906 (TASK #139948): [Spirit] FormSteerSpeed=<cm/s> (0 = off, old fixed FormSteerMove multiplier). While the stick
// steers, each step is scaled so the player moves at this speed: a slow yokai is boosted (at most FormSteerMove x), a fast one is
// slowed (down to x0.2). One rule for every core; the baseline is Whirlmonk's steered speed.
std::atomic<int> g_formSteerSpeed{1500};  // human #141255 1300 -> 1500  // TASK #140882 (human #140742): on by default, Wheelmonk 5216E native 262 cm/s x5 (spawn-139948 log)
// TASK #136197 / #136987: any Transform use may steer; the travel / idle-body detection below decides (still cores never arm).
// TASK #137000 (human #136998): cores whose yokai the travel / idle detection has armed at least once (overlay shows TM). Same id table as
// FormCoreCalls (call 1 = moved), saved [Spirit] FormCoresMoved. Guarded by g_coreEditLock.
ScCallTable g_movedTab;
bool g_movedLoaded = false;
static void MovedLoadLocked() {
    if (g_movedLoaded) return;
    g_movedLoaded = true;
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoresMoved", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    sc_table_parse(&g_movedTab, b);
}
static void FormCoreMarkMoved(uint32_t id) {
    if (!id) return;
    AcquireSRWLockExclusive(&g_coreEditLock);
    MovedLoadLocked();
    const bool add = sc_table_get(&g_movedTab, id) < 0 && sc_table_set(&g_movedTab, id, 1);
    if (add) {
        wchar_t b[SC_TABLE_MAX * 16] = L"";
        sc_table_format(&g_movedTab, b, sizeof b / sizeof b[0]);
        WritePrivateProfileStringW(L"Spirit", L"FormCoresMoved", b, IniPath());
    }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (add) Log("FormCore %X: yokai moves (detected) -> overlay TM (TASK #137000)", id);
}
static bool FormCoreMovedImpl(uint32_t id) {
    if (!id) return false;
    AcquireSRWLockExclusive(&g_coreEditLock);
    MovedLoadLocked();
    const bool m = sc_table_get(&g_movedTab, id) > 0;
    ReleaseSRWLockExclusive(&g_coreEditLock);
    return m;
}
static bool FormCoreEquippedIdsImpl(uint32_t out[2]) {
    out[0] = g_equippedCore[0].load(); out[1] = g_equippedCore[1].load();
    return g_equippedReady.load();
}
static bool FormSteerForCore(uint64_t seal) {
    const uint32_t core = FormCoreOf(seal);  // TASK #142639
    int c = -1;
    if (core) { AcquireSRWLockShared(&g_coreEditLock); c = sc_table_get(&g_callTab, core); ReleaseSRWLockShared(&g_coreEditLock); }
    return sc_call_moveable(c, g_formSteer.load(std::memory_order_relaxed) > 0);
}
int g_fbLSIni = 1;
// human #61127: every soul-core yokai spawned turned off to the right of where the player faced. [Spirit] FormFaceOnSpawn=1: on the first
// follow frame of a seal, write the player's facing rows (the facing at the press) into the seal before the player starts copying the seal.
std::atomic<int> g_fhFaceOnSpawn{1};
std::atomic<int> g_pressSlot{0};  // #61200 d-pad slot of the current form's press (1 LEFT, 2 DOWN)
// #61127 v2: the game reuses one seal object across uses, so turn once per bound form (set at SealEndOnHit bind), not once per address
std::atomic<bool> g_fhFaceReq{false};
// #61152: the row write alone did not hold (human: yokai still face right). Also turn it through the game's own setter
// CharacterSetPositionYaw (Player::SetPos tail, rematch.cpp F_SETPOSYAW, yaw deg = atan2(fwd.x, fwd.z)), and log the seal's yaw
// after 0.1/0.5/1.0 s to see whether the game turns it back.
static bool FormFaceSetYaw(uint64_t chr, const float* pos, float yawDeg) {
    static uintptr_t fn = 1;  // 1 = not resolved yet; same resolve + check as rematch.cpp ResolveWarp (E8 at tail_a+0xB, in the image)
    if (fn == 1) {
        fn = 0;
        const uintptr_t a = Site("chk:SetPos_tail_a");
        uint8_t e = 0; int32_t rel = 0;
        if (a && Copy(&e, a + 0xB, 1) && e == 0xE8 && Rd(a + 0xC, rel)) fn = a + 0xB + 5 + rel;
        Log("FormFace: game yaw setter %s", fn ? "found" : "not found - rows only");
        if (!fn) PSkip_Off("SoulCores", "FormFace yaw setter", "FormFaceOnSpawn");  // #163749
    }
    if (!fn) return false;
    alignas(16) float p[4] = {pos[0], pos[1], pos[2], 1.0f};
    __try { ((void (*)(uint64_t, const float*, float))fn)(chr, p, yawDeg); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}
struct { uint64_t cap; double t; float yaw; int n; } g_faceChk = {};  // game thread
std::atomic<int> g_fhFaceSetter{0};
// #61168 hold: offset d measured at bind, last = the yaw we left the seal at; fixes/kept = frames re-turned / frames the game kept ours
struct { uint64_t cap; float d; float last; int fixes; int kept; } g_faceHold = {};  // game thread
// turn a 3-row (right, up, fwd; 4 floats each) matrix about world Y by a degrees: yaw = atan2(fwd.x, fwd.z) grows by a
static void FormRotYaw(float* r, float a) {
    const float c = std::cos(a * 0.01745329f), s = std::sin(a * 0.01745329f);
    for (int i = 0; i < 3; ++i) { float* v = r + i * 4; const float x = v[0], z = v[2]; v[0] = x * c + z * s; v[2] = -x * s + z * c; }
}
// write the turned rows to the seal at ro and to its mirror copy at +0x210 (Temp/yawfind out4: same layout, same yaw) when the
// mirror really holds the same facing; mark the transform dirty like the player copy does
// #83188: never infer writable quaternions from float-shaped heap bytes.
// The old scan selected [seal+20]+44C and wrote +450/+458, which are
// native timed-lerp list metadata (27E92C), causing the 468FC null-node crash.
// Facing uses the known movement yaw fields and transform rows below only.
static bool FormFaceWrite(uint64_t cap, int ro, const float* r) {
    if (!WrBytes(cap + ro, r, 48)) return false;
    float mr[12] = {};
    if (ro == 0x120 && Copy(mr, cap + 0x210, sizeof(mr)) && std::isfinite(mr[8]) && std::isfinite(mr[10])) {
        const float n = mr[8] * mr[8] + mr[10] * mr[10];
        if (n > 0.9f && n < 1.1f) WrBytes(cap + 0x210, r, 48);
    }
    uint64_t comp = 0, xf = 0;
    if (Rd(cap + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) { uint32_t fl = 0; if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); } }
    return true;
}
// #82256: form-start player height is a conservative ceiling, never the leaping seal's height.
// No terrain query is inferred: horizontal following and downward movement remain native.
// human #140988/#140992 (stuck in the ground after turning back on a ledge): the start height alone is wrong once the yokai has walked
// up or down. Its physics body ([[seal+3B0]+30]+70, the controller that collides with the ground) is where it really stands, so that height
// is tracked during the form: the follow ceiling is the higher of the start and the body, and the exit puts the player back on the body's
// last ground height (start height only if the body was never readable). One rule for every core.
// TASK #138833 (human #138827): safe = last spot this press stood within 80 cm of the ground height (live yokai body, else start). A
// Transform warps the player with 669AB8 (no collision), so a lunge can carry it under the map (44A82 live 11-26 3:07 pm: 735 m down).
// Same rule for every core; [Spirit] FormMaxDropCm (0 = off).
struct FormFollowGroundState { uint64_t owner = 0; float y = 0; bool used = false; float bodyY = 0; bool bodyHave = false;
    float safe[3] = {}; bool haveSafe = false; int falls = 0; };
FormFollowGroundState g_followGround;
static bool FormSteerBodyPos(uint64_t seal, float* p);
uint64_t ActorTableGlobal();
static bool FormFollowGroundBody();  // defined after g_fh4
std::atomic<int> g_formMaxDropCm{1000};
std::atomic<ULONGLONG> g_formStickAt{0};  // last raw left-stick push past the XInput deadzone (read before FormBlockPad clears it)
bool FormFollowWrite(uint64_t player, const float* target, bool* didWarp = nullptr) {
    const bool warped = g_fhWarp.load() && FormPinWarpCall(player,target);
    if (didWarp) *didWarp=warped;
    if (!warped) return WrBytes(player+0x110,target,16);
    float actual[4]={};
    if (!Copy(actual,player+0x110,16) || !std::isfinite(actual[0]) || !std::isfinite(actual[1]) || !std::isfinite(actual[2])) return false;
    if (actual[1] > target[1]) { actual[1]=target[1]; return WrBytes(player+0x110,actual,16); }
    return true;
}
void FormFollowGroundBegin(uint64_t player) {
    // Each press owns its height; never reuse a previous form or area baseline.
    g_followGround = {};
    float p[4] = {};
    if (Copy(p, player + 0x110, sizeof(p)) && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]))
        g_followGround = {player,
            g_pressSnap.player == player && g_pressSnap.t > 0 && Now() >= g_pressSnap.t && Now() - g_pressSnap.t <= 8.5
                ? g_pressSnap.groundY : p[1], false};
    if (g_followGround.owner) { memcpy(g_followGround.safe, p, 12); g_followGround.haveSafe = true; }
}
// TASK #138833: once per tick during a form. On the ground -> remember the spot. Fallen more than FormMaxDropCm under
// the start height -> put the player back on the last ground spot (the yokai may keep going; the player does not).
void FormFallGuard(uint64_t player, double now) {
    const int drop = g_formMaxDropCm.load();
    if (drop <= 0 || !player || player != g_followGround.owner) return;
    float p[4] = {};
    if (!Copy(p, player + 0x110, sizeof(p)) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return;
    // human #140988: the yokai walks up and down; its live body height is the ground (start height only without a body read)
    const float ground = FormFollowGroundBody() ? g_followGround.bodyY : g_followGround.y;
    if (std::fabs(p[1] - ground) <= 80.f) { memcpy(g_followGround.safe, p, 12); g_followGround.haveSafe = true; return; }
    if (!g_followGround.haveSafe || p[1] >= ground - (float)drop) return;
    float back[4] = { g_followGround.safe[0], g_followGround.safe[1], g_followGround.safe[2], p[3] };
    const bool ok = FormFollowWrite(player, back);
    if (g_followGround.falls++ < 3)
        Log("FormFallGuard: player %.1f %.1f %.1f is %.0f cm under the ground -> back to %.1f %.1f %.1f ok=%d t=%.3f",
            p[0], p[1], p[2], ground - p[1], back[0], back[1], back[2], ok, now);
}
bool FormFollowGroundTarget(uint64_t player, float* pos) {
    if (!player || player != g_followGround.owner || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    FormFollowGroundBody();
    const float ceil = g_followGround.bodyHave ? (std::max)(g_followGround.y, g_followGround.bodyY) : g_followGround.y;
    pos[1] = (std::min)(pos[1], ceil);
    return true;
}
bool FormFollowGroundRestore(uint64_t player) {
    if (player != g_followGround.owner || !g_followGround.used) return true;
    float pos[4] = {};
    if (!Copy(pos, player + 0x110, sizeof(pos))) return false;
    const float before = pos[1];
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    // TASK #136113: a small end snap is the camera bump. Live 5:07-5:09 pm the restore moved Y by 1 to 53
    // (E0E94 and 5129B). Leave those. A real miss (more than 80, the camera's own spike hold) still goes back.
    // human #141230/#141250: the player ends where the yokai stands NOW, never at an old sample. Live 05:07:16 (BR b44165d0): the seal
    // had left the actor table, the restore used a body Y read earlier (23097.4) and pulled the player down from 23250.0 into the
    // ground. No live body read = no height of ours: the player stays where the game put them (no ground check of our own).
    if (!FormFollowGroundBody()) {
        Log("FormFollow restore Y: player=%llX before=%.1f - yokai body not readable now (last %s %.1f), player left where the game put them",
            (unsigned long long)player, before, g_followGround.bodyHave ? "body" : "start", g_followGround.bodyHave ? g_followGround.bodyY : g_followGround.y);
        return true;
    }
    const float ground = g_followGround.bodyY;  // human #140988: where the yokai stands
    // TASK #138833: more than FormMaxDropCm under the live yokai ground = under the map (pushed through a wall): X/Z back to the last
    // spot the player stood on, not Y alone at an off-map X/Z.
    const int drop = g_formMaxDropCm.load();
    const bool fell = drop > 0 && g_followGround.haveSafe && before < ground - (float)drop;
    if (!fell && std::fabs(before - ground) <= 80.f) {
        Log("FormFollow restore Y: player=%llX before=%.1f ground=%.1f (%s) start=%.1f dY=%.1f skipped (under 80)", (unsigned long long)player,
            before, ground, g_followGround.bodyHave ? "yokai body" : "start", g_followGround.y, before - ground);
        return true;
    }
    if (fell) { memcpy(pos, g_followGround.safe, 12);
        Log("FormFollow restore: fell %.0f cm -> last ground spot %.1f %.1f %.1f", ground - before, pos[0], pos[1], pos[2]); }
    else pos[1] = ground; // exit puts the player on the yokai body's last ground height (start height only without a body read)
    const bool changed = pos[1] != before || fell;
    const bool ok = !changed || FormFollowWrite(player,pos);
    Log("FormFollow restore Y: player=%llX before=%.1f restored=%.1f start=%.1f changed=%d ok=%d", (unsigned long long)player,
        before, pos[1], g_followGround.y, changed, ok);
    return ok;
}
// FormFollow helpers (split #164023)
static __forceinline void FfFaceCheckLog(const float (&sm)[12], const uint64_t cap) {
    if (g_faceChk.cap == cap && g_faceChk.n < 3) {
        static const double at[3] = {0.1, 0.5, 1.0};
        const double el = Now() - g_faceChk.t;
        if (el >= at[g_faceChk.n]) {
            float d = std::atan2(sm[8], sm[10]) * 57.29578f - g_faceChk.yaw; while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f;
            Log("FormFace check: seal %llX %.2f s after the turn is %+.1f deg off the press facing (hold: %d re-turns, %d frames kept)",
                (unsigned long long)cap, el, d, g_faceHold.cap == cap ? g_faceHold.fixes : -1, g_faceHold.cap == cap ? g_faceHold.kept : -1);
            ++g_faceChk.n;
        }
    }
}
bool FormFollow(uint64_t pchr, uint64_t cap) {
    uint64_t ag = g_fhEnd.actorGlobal;  // never read a removed seal (same actor-table lookup as FormPin)
    if (!ag) {
        static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
        int32_t rel = 0;
        if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
        static bool noted = false;  // #163749: per frame - one note per process
        if (!ag && !noted) { noted = true; PSkip_Off("SoulCores", "FormFollowSeal (2BF7EF actor manager guard)", "FormFollowSeal"); }
    }
    if (FormHideSealPresent(ag, cap) != 1) return false;
    float pos[4] = {};
    if (!Copy(pos, cap + 0x110, 16) || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    float followPos[4]; memcpy(followPos, pos, sizeof(followPos));
    if (!FormFollowGroundTarget(pchr, followPos)) return false;
    bool warped=false;
    if (!FormFollowWrite(pchr,followPos,&warped)) return false;
    g_followGround.used = true;
    float m[12] = {}, sm[12] = {};
    const int ro = g_fhRotOff.load();
    bool rot = false;
    static uint64_t facedCap = 0;
    if (g_fhFaceReq.load()) facedCap = 0;
    if (facedCap != cap && ro > 0 && Copy(sm, cap + ro, sizeof(sm)) && Copy(m, pchr + ro, sizeof(m))) {
        facedCap = cap; g_fhFaceReq.store(false);
        const float yawP = std::atan2(m[8], m[10]) * 57.29578f, yawS = std::atan2(sm[8], sm[10]) * 57.29578f;
        float d = yawS - yawP; while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f;
        bool unit = true;
        for (int r = 0; r < 3; ++r) { const float* a = m + r * 4; const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2]; unit = unit && n > 0.98f && n < 1.02f; }
        bool faced = false, setter = false;
        // human #61168: the game setter (SetPos tail) froze the yokai (no attacks) and did not turn it (a1de5c8d: still -48/-28 off for 1 s).
        // Off by default ([Spirit] FormFaceSetter=1 brings it back). Instead: hold the yaw every follow frame (FormFaceHold below).
        float tgt = yawP - d; while (tgt > 180.f) tgt -= 360.f; while (tgt < -180.f) tgt += 360.f;
        if (g_fhFaceOnSpawn.load() > 0 && g_fhFaceSetter.load() > 0 && unit && std::fabs(d) > 2.f) setter = FormFaceSetYaw(cap, pos, tgt);
        g_faceChk = {cap, Now(), yawP, 0};
        g_faceHold = {};
        if (setter) faced = true;
        else if (g_fhFaceOnSpawn.load() > 0 && unit && std::fabs(d) > 2.f) {
            Log("FormFace: typed yaw/rows only; heuristic quaternion writes disabled (83188)");
            YwArm(cap);
            // human #61219/#61241 (probe 78649ff8): the game rebuilds rows +120 every frame from the seal's movement component
            // comp=[[seal+3B0]+30] (vt+2A0 builds the matrix from the euler at comp+A0, yaw radians at +A4; +200 holds the same yaw).
            // Turn that source by -offset once: the yokai is then drawn, aims and hits along the player's facing (its own turning still applies).
            {
                uint64_t prm = 0, comp = 0;
                if (g_fhFaceComp.load() > 0 && Rd(cap + 0x3B0, prm) && prm && Rd(prm + 0x30, comp) && comp) {
                    static const int offs[2] = {0xA4, 0x200};
                    char cd[160]; int co = 0; cd[0] = 0; int nt = 0;
                    for (int k = 0; k < 2; ++k) {
                        float y = 0;
                        if (!Copy(&y, comp + offs[k], 4) || !std::isfinite(y)) continue;
                        float e = y * 57.29578f - yawS; while (e > 180.f) e -= 360.f; while (e < -180.f) e += 360.f;
                        if (std::fabs(e) > 1.5f) { co += sprintf_s(cd + co, sizeof(cd) - co, " +%X=%.1f(not spawn yaw, left)", offs[k], y * 57.29578f); continue; }
                        float ny = y - d * 0.01745329f; while (ny > 3.1415927f) ny -= 6.2831855f; while (ny < -3.1415927f) ny += 6.2831855f;
                        if (WrBytes(comp + offs[k], &ny, 4)) { ++nt; co += sprintf_s(cd + co, sizeof(cd) - co, " +%X %.1f->%.1f", offs[k], y * 57.29578f, ny * 57.29578f); }
                    }
                    Log("FormFace: movement comp %llX yaw turned at %d place(s):%s", (unsigned long long)comp, nt, cd);
                }
            }
            FormRotYaw(sm, -d);
            faced = FormFaceWrite(cap, ro, sm);
            if (faced) g_faceHold = {cap, d, yawP, 1, 0};
        }
        Log("FormFace: seal %llX spawned yaw %.1f, player yaw %.1f (seal off by %+.1f deg) -> %s", (unsigned long long)cap, yawS, yawP, d,
            faced ? (setter ? "base yaw set to player - offset (game setter)" : "seal rows + mirror turned by -offset, held every frame") : "left as is");
        return true;  // next frame copies the (now turned) seal back to the player as usual
    }
    if (ro > 0 && Copy(sm, cap + ro, sizeof(sm)) && Copy(m, pchr + ro, sizeof(m))) {
        if (g_faceHold.cap == cap) {
            // the game rebuilds the seal rows each frame as (its base yaw + motion) = our last yaw + offset -> turn back by -offset again.
            // If it kept our yaw (only the yokai's own turning moved it), leave it: no double turn, no spin.
            const float yS = std::atan2(sm[8], sm[10]) * 57.29578f;
            float dl = yS - g_faceHold.last; while (dl > 180.f) dl -= 360.f; while (dl < -180.f) dl += 360.f;
            if (std::fabs(dl - g_faceHold.d) < 6.f) {
                FormRotYaw(sm, -g_faceHold.d);
                if (FormFaceWrite(cap, ro, sm)) ++g_faceHold.fixes;
                g_faceHold.last = std::atan2(sm[8], sm[10]) * 57.29578f;
            } else { g_faceHold.last = yS; ++g_faceHold.kept; }
        }
        FfFaceCheckLog(sm, cap);
        bool unit = true;
        for (int r = 0; r < 3; ++r) {
            const float* a = m + r * 4; const float* b = sm + r * 4;
            const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], sn = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
            unit = unit && n > 0.98f && n < 1.02f && sn > 0.98f && sn < 1.02f;
        }
        rot = unit && WrBytes(pchr + ro, sm, sizeof(sm));
        uint64_t comp = 0, xf = 0;
        if (rot && warped && Rd(pchr + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) {
            uint32_t fl = 0;
            if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); }
        }
    }
    static uint64_t loggedCap = 0;
    static double nextLog = 0;
    const double now = Now();
    if (loggedCap != cap || now >= nextLog) {
        Log("FormFollow %s: player %llX -> seal %llX pos=%.1f %.1f %.1f warp=%d rot=%d t=%.3f", loggedCap != cap ? "first" : "at",
            (unsigned long long)pchr, (unsigned long long)cap, followPos[0], followPos[1], followPos[2], warped, rot, now);
        loggedCap = cap; nextLog = now + 1;
    }
    return true;
}
// pc #55469: mode 3 writes only the guarded hide byte, without SetHideModel's fade or seal-position pinning.
// Keep its saved byte separate from the native modes; never invoke native unhide for a direct-byte hide.
// pc #55704 [Spirit] FormHidePress=1 (mode 3): hide on the d-pad LEFT (seal) press edge so the throw is never drawn; the capture ~1.3 s
// later adopts the hide. No capture within 2.5 s = not a seal -> restore. FormHideExtra=1: a second seal chr loaded while hidden
// (EE49E, ~0.5 s after the capture) gets the same hide byte, restored at the end only if it is still in the actor table.
std::atomic<int> g_fhPress{0}, g_fhExtra{1};
// pc #55814: pc2's pipe pad never reaches XInputGetState, so PadButtons() misses LEFT. Also fire the press-hide on the seal ACTION: the
// player's current action id = dword [[ctrl+0xE8]], ctrl = [[pchr+0x3B0]+8] (358528 inlined; Training frame_probe_game.h), read every frame
// from the 2E6C34 input tick. A change to a seal-use id hides on that frame. Ids: [Spirit] FormHideSealAct (hex list, up to 4) plus one
// learned live: the action that started 0.6..2.0 s before a seal capture (nearest to the ~1.27 s press->capture gap). FormHideActLog=1 logs
// every player action change (20/s cap) so the seal id shows in the log.
std::atomic<uint32_t> g_fhActIds[4];
std::atomic<int> g_fhActN{0}, g_fhActLog{1}, g_fhActLearn{0};
std::atomic<uint32_t> g_fhActLearned{0};
uint32_t PlayerActId(uint64_t pchr) {
    uint64_t ai = 0, ctrl = 0, p = 0;
    uint32_t id = 0xFFFFFFFF;
    if (!pchr || !Rd(pchr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, p)) return 0xFFFFFFFF;
    if (!p) return 0xFFFF;
    return Rd(p, id) ? id : 0xFFFFFFFF;
}
bool FhIsSealAct(uint32_t id) {
    if (id == 0xFFFF || id == 0xFFFFFFFF || id == 0) return false;
    if (id == g_fhActLearned.load()) return true;
    for (int i = 0, n = g_fhActN.load(); i < n; ++i)
        if (g_fhActIds[i].load() == id) return true;
    return false;
}
// Returns true on the frame the player's action changes to a seal-use id. Keeps a 16-entry start history for the learner.
// human #58733: cores that summon a human ally (A9F39: action 0x28B6, no seal throw) spawn a live "seal" too; only a capture that follows
// the seal throw (0x28FD family) within FormNeedSealActSec may begin a form, so those cores behave like the plain game. 0 = off.
bool FormSealExited(uint64_t actor);
bool FormSealContinuation(uint64_t actor);
void RetireFormSeals(uint64_t seal);
double g_sealEdgeT = -100;
double g_formEndT = -100;  // TASK #144253: when the last form ended (a snapshot taken before it belongs to a finished press)
extern std::atomic<uint32_t> g_ftActs[4];
extern std::atomic<int> g_ftN;
std::atomic<int> g_formNeedSealActMs{0};
std::atomic<int> g_formNeedUseMs{2200};  // report #19, see FormNeedUseMs  // human #58806: 0 = off - a running core use has no throw action, so the guard dropped real forms
std::atomic<int> g_sealEndMinMs{1500};
std::atomic<int> g_sealCancelEndMs{600};  // pc2 #59480: 0 = off (>0 = on)
double g_throwCutT = -100; uint32_t g_throwCutAct = 0;
// report #19 (human 11-04): a soul-core throw that ends with no yokai (trap/buff core, or a refused use) kept the player hidden + frozen
// 2.5 s. g_throwDoneT = when the player's action left the seal/FastThrow throw family; [Spirit] SealNoSpawnEndMs after it with no seal
// spawn hit since the press, the press hide ends. Universal: keyed on the game's own action change, no core list. 0 = off.
double g_throwDoneT = -100;
std::atomic<int> g_noSpawnEndMs{400};
// report #22 (human 11-04 8:02 pm): the game's own proof that it really used a soul core is the seal orb (effect 0x6254D, the same orb
// object for every core; OrbSkip hooks see it ~70-90 ms after the accept). Accepts the game refused (cooldown / state: 7 of 9 DOWN
// presses, no item used, no throw) never make one. g_orbT = last time the orb was seen; g_orbHooked = the OrbSkip hooks are in, so its
// absence means something. Universal, no core list.
std::atomic<double> g_orbT{-100};
std::atomic<bool> g_orbHooked{false};
std::atomic<int> g_orbSpawnMs{1800};  // [Spirit] SealOrbSpawnMs: after the orb, how long a press hide waits for the yokai (16127: 0.6-1.73 s)
const char* g_fh4EndWhy = "";  // reason of the last FormHide=4 end (game thread), read by the learners at the form-off edge
bool UseConfirmedSince(double t) {  // the game threw the seal orb, or the player entered a seal action, since t
    return (g_orbHooked.load() && g_orbT.load() >= t - 0.05) || g_sealEdgeT >= t - 0.05;
}
// #82145: cold-load known cores can spawn at +5.49 s; allow up to eight seconds. Only a confirmed transform press gets extra time.
// Use an absolute press deadline so repeated ticks / late orb events cannot extend it indefinitely.
double KnownTransformWaitUntil(double start) {
    const double press = g_pickT.load();
    return g_pickCore.load() && ScOn() && press >= start - 1.5 && press <= start + .05 && UseConfirmedSince(press)
        ? press + 8.0 : -100.0;
}
bool UseFamilyAct(uint32_t id) {  // a seal-use action (learned/configured) or a FastThrow throw id
    if (FhIsSealAct(id)) return true;
    for (int i = 0, n = g_ftN.load(); i < n; ++i) if (g_ftActs[i].load() == id) return true;
    return false;
}
bool UseCategoryAct(uint32_t id) {  // same action category (high byte) as the configured throw ids, e.g. the running throw 0x28B2
    if (UseFamilyAct(id)) return true;
    if (id > 0xFFFF || g_ftN.load() <= 0) return false;
    return (id >> 8) == (g_ftActs[0].load() >> 8);
}
// pc #59670 TEST ONLY: [Spirit] DebugForceThrowCut=N fakes a hit cut on every Nth seal throw: DebugForceThrowCutMs (default 150) after the
// seal action starts, the throw is marked cut as if the player had gone straight to 0x271F, and the seal that still comes out of that
// throw is despawned with no form (a real cut throws no seal). 0 = off (release).
std::atomic<int> g_dbgForceCut{0}, g_dbgForceCutMs{150};
double g_dbgCutSuppress = -1;  // until then a new seal / seal action begins no form (the faked cut's leftover seal)
bool FhSealActTick(uint64_t pchr, uint64_t cap, double capT, double now) {
    if (FormSealExited(cap) || FormSealContinuation(cap)) return false;
    static double dbgCutAt = 0;
    static int dbgThrows = 0;
    if (dbgCutAt > 0 && now >= dbgCutAt) {
        dbgCutAt = 0;
        g_throwCutT = now; g_throwCutAct = 0x271F; g_dbgCutSuppress = now + 3.0;
        Log("DebugForceThrowCut: throw %d marked cut by a faked hit (0x271F) t=%.3f", dbgThrows, now);
    }
    static uint32_t last = 0xFFFFFFFF;
    static uint64_t lastChr = 0;
    static struct { uint32_t id; double t; } hist[16] = {};
    static int hn = 0;
    static double learnedFor = -1;
    static int64_t sec = -1;
    static int inSec = 0;
    const uint32_t id = PlayerActId(pchr);
    if (pchr != lastChr) { lastChr = pchr; last = id; hn = 0; return false; }
    bool edge = false;
    if (id != last && id != 0xFFFFFFFF) {
        const uint32_t prev = last;
        last = id;
        hist[hn % 16] = {id, now};
        ++hn;
        edge = FhIsSealAct(id);
        if (edge) {
            g_sealEdgeT = now; g_throwCutT = -100;
            if (const int n = g_dbgForceCut.load(); n > 0 && now >= g_dbgCutSuppress && ++dbgThrows % n == 0) dbgCutAt = now + g_dbgForceCutMs.load() / 1000.0;
        }
        else if (FhIsSealAct(prev) && id != 0xFFFF) {  // pc2 #59533: normal 28FD -> 28FB (a FastThrow id); straight to e.g. 0x271F = cut by a hit
            bool ft = false;
            for (int i = 0, n = g_ftN.load(); !ft && i < n; ++i) ft = g_ftActs[i].load() == id;
            if (!ft) { g_throwCutT = now; g_throwCutAct = id; }
        }
        // human #58738: some yokai cores (30744, bottom slot) throw with 0x28FB only, never 0x28FD; any FastThrow throw id counts as the seal throw
        else for (int i = 0, n = g_ftN.load(); i < n; ++i) if (g_ftActs[i].load() == id) { g_sealEdgeT = now; break; }
        if (id != 0xFFFF && UseFamilyAct(prev) && !UseFamilyAct(id)) g_throwDoneT = now;
        if (g_fhActLog.load()) {
            if ((int64_t)now != sec) { sec = (int64_t)now; inSec = 0; }
            if (++inSec <= 20 || edge) Log("FormHide=3 player action 0x%X -> 0x%X%s t=%.3f", prev, id, edge ? " (seal action)" : "", now);
        }
    } else if (id == 0xFFFFFFFF) {
        last = id;
    }
    if (g_fhActLearn.load() && cap && capT != learnedFor && now - capT < 1.0) {
        learnedFor = capT;
        int best = -1;
        double bestD = 9;
        bool knownNear = false;  // pc #56639: FastThrow ends the throw early, so an attack nearer 1.27 s got learned (0x7ED); a known seal act wins
        for (int k = 0; k < 16 && k < hn; ++k) {
            const auto& h = hist[(hn - 1 - k) % 16];
            if (capT - h.t >= 0 && capT - h.t <= 2.5 && FhIsSealAct(h.id)) knownNear = true;
        }
        for (int k = 0; k < 16 && k < hn && !knownNear; ++k) {
            const auto& h = hist[(hn - 1 - k) % 16];
            const double gap = capT - h.t;
            if (gap < 0.6 || gap > 2.0 || h.id == 0xFFFF) continue;
            const double d = gap > 1.27 ? gap - 1.27 : 1.27 - gap;
            if (d < bestD) { bestD = d; best = (hn - 1 - k) % 16; }
        }
        if (best >= 0) {
            const uint32_t cand = hist[best].id;
            const bool known = FhIsSealAct(cand);
            if (!known && !g_fhActLearned.load()) g_fhActLearned.store(cand);
            Log("FormHide=3 seal action learn: capture %llX, action 0x%X started %.3f s before it (%s) learned=0x%X", (unsigned long long)cap, cand,
                capT - hist[best].t, known ? "already known" : "new", g_fhActLearned.load());
        } else {
            Log("FormHide=3 seal action learn: capture %llX, no player action start 0.6..2.0 s before it", (unsigned long long)cap);
        }
    }
    return edge;
}
// pc #55953 / ally #55928: experimental full-blend + root-multiplier hold.
// Keep the native +240 fade controller intact (FE37A0 consumes its +248).
struct Fh4State {
    uint64_t owner = 0, seal = 0, root = 0;
    double started = 0, capT = -1, nextLog = 0, nextShellLog = 0;
    uint8_t hide = 0;
    float blend = 0, multiplier = 0, fade = 1;
    uint64_t sealRoot = 0;  // pc #56435: seal's model root, refreshed by the tick at 10 Hz (hooks used to walk the actor table per call)
    double nextSealPoll = 0;
    bool fromSpawn = false;  // pc #56910: seal bound from the spawn hit, not a FormSlot0 capture
    bool keepSeal = false;  // #66107: the begin kept its first armed seal over a later capture -> a newer capture is not a capture-change
    int follow = -1;  // pc #56910 FormFollowSeal: -1 undecided (auto probe), 0 pin seal to player, 1 player follows seal
    float sealP0[4] = {};
    double followT0 = 0;
    bool steer = false;  // human #130495: yokai body left its spawn spot, left stick steers
    float steerD = 0;    // farthest cm the body moved from that spot this form
    float steerP0[4] = {};  // human #130536: body spawn, not the attack root and not the follow probe
    bool steerHave = false;
    bool steerAtkNoted = false;  // one log per form while the attack moves the spot and the body is not idle
    float steerRoot0[4] = {};    // human #130619: chr+0x110 at the first sample, not slid during the attack
    float steerRootD = 0;        // farthest cm that root moved from steerRoot0
    bool steerRootHave = false;
};
Fh4State g_fh4;
// human #140988: the yokai body's ground height for FormFollowGroundTarget / FormFollowGroundRestore
static bool FormFollowGroundBody() {  // true = the yokai body was read live this call
    const uint64_t seal = g_fh4.seal;
    float b[4] = {};
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1 || !FormSteerBodyPos(seal, b)) return false;
    if (!g_followGround.bodyHave) Log("FormFollow ground: yokai body at Y %.1f (start %.1f) t=%.3f", b[1], g_followGround.y, Now());
    g_followGround.bodyY = b[1]; g_followGround.bodyHave = true;
    return true;
}
bool PickFormActive() { return g_fh4.owner != 0; }
bool FormSealContinuation(uint64_t actor) { return actor && g_fh4.owner && actor == g_fh4.seal; }
// pc #56938 (human #56933): no attacks or items while FormHide=4 owns the player (press/capture -> restore). [Spirit] FormBlockPad = XInput
// button mask dropped from the game's XInputGetState for that window (default 0xFF4F = every button except Start, Back and R3: attacks,
// items, dodge/sprint, d-pad, guard), FormBlockRT=1 zeroes both triggers, FormBlockLS=1 zeroes the left stick (no walking; pc #56964 /
// human #56935: no actions at all, camera free -> right stick untouched). The IAT slot is taken on the FIRST form start, not at load, so this hook sits outside EngineFix's PadLatency/VPad hooks
// and also masks the harness pipe pad. Keyboard (DirectInput) is not masked. 0 = off.
std::atomic<int> g_fbMask{0xFF4F}, g_fbRT{1}, g_fbLS{1};
// GH #332: [Spirit] FormShortcutTabs = 1 (default): the shortcut-tab chord (RB held + d-pad LEFT / RIGHT) reaches the game during a
// form (common/form_tab_chord.h); RB alone, a bare d-pad press (a soul core use) and every other masked button stay hidden. 0 = off.
std::atomic<int> g_fbTabs{1};
formtab::State g_fbTab[4];
// human #122288: [Spirit] FormCrouchCancel = window in ms (default 200 per human #122339, 0 = off). From the soul-core press (d-pad LEFT/DOWN edge or the
// game's accept) until press + window, FormBlockPad lets L3 (0x0040) and the left stick through, so the game's own crouch (and its seal
// cancel) is never masked. FccPadTick (below) decides the cancel itself.
std::atomic<int> g_fccMs{200};  // human #122339: 200 ms default
std::atomic<ULONGLONG> g_fccPassUntil{0};  // GetTickCount64 deadline of the left-stick pass-through window
// human #122339: the crouch press inside the window only cancels - the game never sees it (no real crouch). L3 is eaten from the press
// until press + window, and a press that went down inside the window stays eaten until it is released.
std::atomic<ULONGLONG> g_fccEatUntil{0};
bool g_fccEatHeld[4] = {};
std::atomic<long> g_fccEaten{0};
std::atomic<bool> g_fbActive{false};
std::atomic<long> g_fbDropped{0};
std::atomic<ULONGLONG> g_fbSince{0};  // safety: never mask longer than 30 s even if the restore never runs
// ally #57627 (human #57621): [Spirit] FormStyleSwitch=1 - a samurai<->ninja style shift pressed during the form is remembered (the
// pad stays masked, the form is not disturbed) and replayed right after the form ends, so the player comes back in the new style.
// The chord is replayed as pressed: RT alone (Type A: RT tap) or RT held + A (Type E / Nioh 2 layout: RT+A). RT+B/X/Y (burst break,
// guardian skills) are ignored. Each style press toggles the queue (two presses = no change). Tracked per XInput user (ally has the
// built-in pad and the virtual pad, read in turn every frame). 0 = off.
std::atomic<int> g_fbStyle{1};
// human #58381: [Spirit] FormStyleLive=1 - the style chord (RT, and A while RT is held) is NOT masked during the form, so the game can
// switch at once (the replay after a DOWN form landed 1-2 s late: the game ignores it while the player recovers). At the form end the
// replay only runs if the style did not change live. 0 = mask it and replay (old way).
std::atomic<int> g_fbStyleLive{1};
// human #58422: the style switch's own effect (flash on the hidden player) ruins the form visuals -> [Spirit] FormStyleFxHide=1: while a
// form is up, every effect the game creates ON THE PLAYER within FormStyleFxHideMs of a style chord is moved far below the floor
// (no id list: whatever the switch spawns, also on new styles/cores). 0 = off.
std::atomic<int> g_fbStyleFx{1}, g_fbStyleFxMs{1000};
std::atomic<double> g_fbStyleT{-1e9};
std::atomic<int> g_fbStyleQ{0}, g_fbInjUser{0};  // queued chord: 0 none, 1 RT tap, 2 RT+A
struct FbUserSt { bool rt = false, chordA = false, other = false; ULONGLONG lastRt = 0; };
FbUserSt g_fbUser[4];
std::atomic<ULONGLONG> g_fbInjT0{0};
std::atomic<int> g_fbStyle0{-1}, g_fbTries{0};  // human #58307: style (chr+A95C, 0 samurai / 1 ninja) at the form end, replay attempts
uint64_t FkPlayer();
std::atomic<int> g_styleFree{-1}, g_fbPressStyle{-1}, g_fbPressArm{-1};  // human #58330: style read outside forms (A95C is not the real style mid-form)
int FbStyleNow() { const uint64_t pl = FkPlayer(); uint32_t v = 0; return pl && Rd(pl + ActorHiOff(0xA95C), v) && v <= 1 ? (int)v : -1; }
using FbXGet = DWORD(WINAPI*)(DWORD, void*);
FbXGet g_fbPrev = nullptr;
struct FbPad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
struct FbState { DWORD packet; FbPad pad; };
DWORD WINAPI HkFormBlockPad(DWORD user, void* st) {
    const DWORD r = g_fbPrev ? g_fbPrev(user, st) : ERROR_DEVICE_NOT_CONNECTED;
    if (r == ERROR_SUCCESS && st && user < 4) {  // human #122339: eat the crouch-cancel L3 (form up or not)
        FbState* s = (FbState*)st;
        if (s->pad.buttons & 0x0040) {
            if (g_fccEatHeld[user] || GetTickCount64() < g_fccEatUntil.load(std::memory_order_relaxed)) {
                if (!g_fccEatHeld[user]) { g_fccEatHeld[user] = true; g_fccEaten.fetch_add(1, std::memory_order_relaxed); }
                s->pad.buttons &= (WORD)~0x0040;
            }
        } else g_fccEatHeld[user] = false;
    }
    if (r == ERROR_SUCCESS && st && g_fbActive.load(std::memory_order_relaxed) && GetTickCount64() - g_fbSince.load(std::memory_order_relaxed) < 30000) {
        FbState* s = (FbState*)st;
        if (g_fbStyle.load(std::memory_order_relaxed) && user < 4) {  // ally #57627: watch for a style shift chord (raw, before masking)
            FbUserSt& u = g_fbUser[user];
            const ULONGLONG now = GetTickCount64();
            const bool rt = s->pad.rt > 128;
            if (rt) { if (!u.rt) { u.rt = true; u.chordA = false; u.other = false; } u.lastRt = now; }
            if (u.rt) {
                if ((s->pad.buttons & 0x1000) && !u.chordA && !u.other) g_fbStyleT.store(Now(), std::memory_order_relaxed);  // human #58445: the switch fires on A
                if (s->pad.buttons & 0x1000) u.chordA = true;   // XINPUT_GAMEPAD_A
                if (s->pad.buttons & 0xE000) u.other = true;    // B / X / Y: burst break or guardian skill, not a style shift
            }
            if (!rt && u.rt && now - u.lastRt >= 60) {  // released for 60 ms: a read in between that misses RT is not a release
                u.rt = false;
                if (!u.other) {
                    const int c = u.chordA ? 2 : 1, q = g_fbStyleQ.load() ? 0 : c;
                    g_fbStyleQ.store(q); g_fbInjUser.store((int)user);
                    Log("FormStyleSwitch: %s during the form (pad %u) -> %s", c == 2 ? "RT+A" : "RT tap", user, q ? "queued" : "cancelled");
                }
            }
        }
        const BYTE rawRt = s->pad.rt; const WORD rawA = s->pad.buttons & 0x1000, rawB = s->pad.buttons;
        WORD m = (WORD)g_fbMask.load(std::memory_order_relaxed);
        const bool trig = g_fbRT.load(std::memory_order_relaxed);
        bool ls = g_fbLS.load(std::memory_order_relaxed);
        if (std::abs((int)s->pad.lx) > 7849 || std::abs((int)s->pad.ly) > 7849) g_formStickAt.store(GetTickCount64(), std::memory_order_relaxed);  // TASK #138833
        if (GetTickCount64() < g_fccPassUntil.load(std::memory_order_relaxed)) ls = false;  // human #122288 window: stick free; L3 eaten above (#122339)
        if ((s->pad.buttons & m) || (trig && (s->pad.rt || s->pad.lt)) || (ls && (s->pad.lx || s->pad.ly))) g_fbDropped.fetch_add(1, std::memory_order_relaxed);
        s->pad.buttons &= (WORD)~m;
        if (g_fbTabs.load(std::memory_order_relaxed) && user < 4) s->pad.buttons |= (WORD)(formtab::Step(g_fbTab[user], rawB) & rawB);  // GH #332
        if (trig) { s->pad.rt = 0; s->pad.lt = 0; }
        if (ls) { s->pad.lx = 0; s->pad.ly = 0; }
        if (g_fbStyle.load(std::memory_order_relaxed) && g_fbStyleLive.load(std::memory_order_relaxed) && rawRt > 128) {  // human #58381
            s->pad.rt = rawRt; s->pad.buttons |= rawA;
        }
    } else if (r == ERROR_SUCCESS && user == 0 && !g_fbActive.load(std::memory_order_relaxed) && !g_fbInjT0.load(std::memory_order_relaxed)) {
        static ULONGLONG nextRd = 0; const ULONGLONG t = GetTickCount64();
        if (t >= nextRd) { nextRd = t + 50; const int v = FbStyleNow(); if (v >= 0) g_styleFree.store(v); }
    }
    if (r == ERROR_SUCCESS && st && !g_fbActive.load(std::memory_order_relaxed) && g_fbInjT0.load(std::memory_order_relaxed) && (int)user == g_fbInjUser.load()) {  // ally #57627: replay
        const ULONGLONG t0 = g_fbInjT0.load(), t = GetTickCount64();
        const int c = g_fbStyleQ.load();
        FbState* s = (FbState*)st;
        // human #58373: 800 ms between tries made the switch land 1-2 s after the form (felt like a late queued switch). Now a short
        // pulse every 400 ms (RT 30..150, A 60..120), style checked from 150 ms on, so it lands on the first frame the game accepts it.
        if (t >= t0 + 150) {  // human #58307: the game often drops the replay (player not actionable yet) -> confirm via chr+A95C, retry
            const int cur = FbStyleNow(), s0 = g_fbStyle0.load();
            if (s0 < 0 || cur < 0 || cur != s0) {
                Log("FormStyleSwitch: %s after try %d (style %d -> %d) t=%.3f", s0 < 0 || cur < 0 ? "done, style unreadable" : "style changed", g_fbTries.load(), s0, cur, Now());
                g_fbInjT0.store(0); g_fbStyleQ.store(0);
            } else if (t >= t0 + 400) {
                if (g_fbTries.load() < 8) { g_fbTries.fetch_add(1); g_fbInjT0.store(t); Log("FormStyleSwitch: style still %d, retry %d t=%.3f", cur, g_fbTries.load(), Now()); }
                else { Log("FormStyleSwitch: style still %d after %d tries - gave up", cur, g_fbTries.load()); g_fbInjT0.store(0); g_fbStyleQ.store(0); }
            }
        }
        else if (t >= t0 + 30) {     // RT held 30..150 ms after the try starts
            s->pad.rt = 255;
            if (c == 2 && t >= t0 + 60 && t < t0 + 120) s->pad.buttons |= 0x1000;  // + A while RT is held
        }
    }
    if (r == ERROR_SUCCESS && st) {  // #83466: replay of a press that was queued during the old seal's ghost exit
        if (const WORD b = pressq::Buttons(g_pressQ, GetTickCount64())) ((FbState*)st)->pad.buttons |= b;
    }
    return r;
}
void** FbXInputSlot() {
    if (!ControllerFeaturesOn()) return nullptr;
    uint8_t* base = (uint8_t*)g_img.base;
    __try {
        auto nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dd.VirtualAddress) return nullptr;
        for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dd.VirtualAddress); d->Name; ++d) {
            const char* dll = (const char*)(base + d->Name);
            if (_strnicmp(dll, "xinput", 6) != 0 || !d->OriginalFirstThunk || !d->FirstThunk) continue;
            const bool ord2 = _strnicmp(dll, "xinput1_", 8) == 0;
            auto names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
            auto iat = (void**)(base + d->FirstThunk);
            for (int i = 0; names[i].u1.AddressOfData; ++i) {
                const ULONGLONG e = names[i].u1.AddressOfData;
                if (IMAGE_SNAP_BY_ORDINAL64(e)) { if (ord2 && IMAGE_ORDINAL64(e) == 2) return &iat[i]; }
                else if (!strcmp(((IMAGE_IMPORT_BY_NAME*)(base + e))->Name, "XInputGetState")) return &iat[i];
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}
// #81339: PadButtons() asks xinput's export, which the pipe pad (game IAT patch) never reaches; the pick reads the game's import
// instead (the one below any FormBlockPad hook: no masking / style injection), falling back to PadButtons().
int PickMenuGate() {
    const char* why;
    const int game = N3GameMenu("SoulCores", N3GS_GATE_PAD, &why);  // unknown = the press counts: refusing it would end every form
    if (why) Log("FormCore: %s: a d-pad press in a game menu counts as a soul core press", why);
    const auto* ms = static_cast<const N3MenuStateApi*>(N3ToolGet(N3_MENUSTATE_SVC, 1, nullptr));  // v1 fields only; absent = no mod menu
    const int mod = ms && N3_SVC_HAS(ms, N3MenuStateApi, game_menu_gate) && ms->game_menu_gate ? ms->game_menu_gate() & N3MS_GATE_MOD_MENU : 0;
    return (game > 0 ? 1 : 0) | mod;
}
WORD PickPadButtons() {
    static void** slot = FbXInputSlot();
    FbXGet f = g_fbPrev ? g_fbPrev : (slot ? (FbXGet)*slot : nullptr);
    if (!f || f == (FbXGet)&HkFormBlockPad) return PadButtons(nullptr, nullptr);
    struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
    for (DWORD u = 0; u < 4; ++u) if (f(u, &st) == 0) return st.buttons;
    return PadButtons(nullptr, nullptr);  // #81425: import sees no pad: the export path (Proton / real pad) decides
}
// pc #97485: EngineFix's PadDebug row asks whether FormBlockPad is hiding the pad from the game right now (same test as HkFormBlockPad).
extern "C" __declspec(dllexport) int Nioh3SoulCores_PadBlockActive() {
    return g_fbActive.load(std::memory_order_relaxed) && GetTickCount64() - g_fbSince.load(std::memory_order_relaxed) < 30000 ? 1 : 0;
}
// The GameState tool holds "the player is in a form" (shared/abi/gamestate_abi.h, form_set): whoever wants to know asks it, not us.
// From the Core tick (soulcores.cpp ScCoreTick): every N3GS_FORM_REFRESH_MS while blocking, one 0 when it ends.
extern "C" void ScFormTick(void) {
    static ULONGLONG last = 0;
    static int was = 0;
    const int on = Nioh3SoulCores_PadBlockActive();
    const ULONGLONG now = GetTickCount64();
    if (on == was && (!on || now - last < N3GS_FORM_REFRESH_MS)) return;
    const N3GameStateApi* t = static_cast<const N3GameStateApi*>(N3ToolGet(N3_GAMESTATE_SVC, 2, nullptr));
    if (!t) return;
    t->form_set(on);
    last = now;
    was = on;
}
// human #122339: the hook install, shared by the first form start and the crouch-cancel press (L3 must be eaten before any form).
bool FbEnsureHooked() {
    static bool hooked = false, tried = false;
    if (!tried) {
        tried = true;
        void** slot = FbXInputSlot();
        N3Page page = {};
        if (slot && *slot && N3PageOpen(&page, slot, sizeof(void*), PAGE_READWRITE)) {
            g_fbPrev = (FbXGet)*slot;  // published before the swap so the hook never calls a null original
            InterlockedExchangePointer(slot, (void*)&HkFormBlockPad);
            N3PageClose(&page);
            hooked = true;
        }
        Log("FormBlockPad: %s mask=%04X triggers=%d leftStick=%d", hooked ? "XInputGetState hooked (outermost)" : "no XInputGetState import - off", g_fbMask.load(), g_fbRT.load(), g_fbLS.load());
    }
    return hooked;
}
void FormBlockSet(bool on) {
    if (!g_fbMask.load() && !g_fbRT.load() && !g_fbLS.load()) return;
    const bool hooked = on ? FbEnsureHooked() : g_fbPrev != nullptr;
    if (!hooked || g_fbActive.exchange(on) == on) return;
    if (on) { g_fbPressStyle.store(g_fbPressArm.load() >= 0 ? g_fbPressArm.load() : g_styleFree.load()); g_fbDropped.store(0); g_fbSince.store(GetTickCount64()); g_fbStyleQ.store(0); g_fbInjT0.store(0);
        for (auto& u : g_fbUser) u.rt = true, u.chordA = false, u.other = true, u.lastRt = GetTickCount64();  // an RT held at the press is not a style shift
        for (auto& tb : g_fbTab) formtab::Reset(tb);  // GH #332: a d-pad held at the form start counts as pressed without RB
        for (DWORD u = 0; u < 4; ++u) g_fbTab[u].eaten = formtab::kTabs;
        Log("FormBlockPad: all actions + walking blocked (camera free) t=%.3f", Now()); }
    else {
        Log("FormBlockPad: released, %ld blocked pad reads t=%.3f", g_fbDropped.load(), Now());
        const int live = FbStyleNow(), ps = g_fbPressStyle.load();
        if (g_fbStyle.load() && g_fbStyleQ.load() && g_fbStyleLive.load() && ps >= 0 && live >= 0 && live != ps) {  // human #58381
            Log("FormStyleSwitch: switched live during the form (style %d -> %d), no replay t=%.3f", ps, live, Now());
            g_fbStyleQ.store(0);
        }
        if (g_fbStyle.load() && g_fbStyleQ.load()) {  // ally #57627: replay the chord 50..250 ms after the form ends
            g_fbStyle0.store(g_fbPressStyle.load() >= 0 ? g_fbPressStyle.load() : FbStyleNow()); g_fbTries.store(1);
            g_fbInjT0.store(GetTickCount64());
            Log("FormStyleSwitch: replaying the style shift (%s, pad %d, style %d) at the form end t=%.3f", g_fbStyleQ.load() == 2 ? "RT+A" : "RT tap", g_fbInjUser.load(), g_fbStyle0.load(), Now());
        }
    }
}
// pc #56435: per-second cost counters (hook calls, real writes, QPC ticks inside our code, game ticks = frames)
struct Fh4Perf { std::atomic<long> parts{0}, mult{0}, alpha{0}, writes{0}, ticks{0}; std::atomic<long long> qpc{0}; };
Fh4Perf g_fh4Perf;
struct Fh4Timer { long long t0 = (long long)Qpc(); ~Fh4Timer() { g_fh4Perf.qpc.fetch_add((long long)Qpc() - t0); } };
// Heap fields: plain SEH write, and only when the value differs (no VirtualQuery/VirtualProtect, no needless store).
template <class T>
static bool Fh4Set(uint64_t a, T v) {
    T cur{};
    if (!Rd(a, cur)) return false;
    if (cur == v) return true;
    __try { *(volatile T*)a = v; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    g_fh4Perf.writes.fetch_add(1);
    return true;
}
SRWLOCK g_fh4Lock = SRWLOCK_INIT;
std::atomic<bool> g_fh4Ready{false}, g_fh4Fault{false};
void* g_fh4PartsOrig = nullptr;
void* g_fh4MultiplierOrig = nullptr;
void* g_fh4AlphaOrig = nullptr;

// human #58205: the player's own k8/k6 before the start fade-out (PlayerFadeOut), so FormHide never adopts the faded 0 as the restore value
float g_plOutK8 = 0.f, g_plOutK6 = 0.f;
// All helpers below run with g_fh4Lock held. No stale-root restore on replacement.
void Fh4Restore(uint64_t player) {
    if (g_fh4.steer) g_fbLS.store(g_fbLSIni);  // human #130495: next form blocks the stick again
    FormBlockSet(false);  // input comes back even when the hide restore below has to retry
    bool ok = true;
    if (player == g_fh4.owner && player == FkPlayer()) {
        if (!FormFollowGroundRestore(player)) ok = false;
        uint64_t root = 0; float current = 0; uint8_t h = 0;
        if (!Rd(player + 0x20, root)) ok = false;
        else if (root && root == g_fh4.root) {
            if (!Rd(root + 0x3A8, current)) ok = false;
            else if (current == 0 && !Fh4Set(root + 0x3A8, g_fh4.multiplier)) ok = false;
            if (!Rd(root + 0x248, current)) ok = false;
            else if (current == 0 && !Fh4Set(root + 0x248, g_fh4.fade)) ok = false;
        }
        const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
        if (!Rd(player + ho, h)) ok = false;
        else if (h == 1 && !Fh4Set(player + ho, g_fh4.hide)) ok = false;
        if (!Rd(player + bo, current)) ok = false;
        else if (current == 1.f && !Fh4Set(player + bo, g_fh4.blend)) ok = false;
    }
    Log("FormHide=4 restore owner=%llX current=%llX root=%llX ok=%d",
        (unsigned long long)g_fh4.owner, (unsigned long long)player, (unsigned long long)g_fh4.root, ok);
    if (!ok) { g_fh4Fault.store(true); return; } // retain backup for retry
    if (FormSteerForCore(g_fh4.seal) && g_fh4.owner && !g_fh4.steer && (g_fh4.steerD > 0.5f || g_fh4.steerAtkNoted || g_fh4.steerRootD > 0.5f))
        Log("FormSteer: stick stayed off (body %.0f cm, root %.0f cm, need %d, travel %d, attack-only=%d)",
            g_fh4.steerD, g_fh4.steerRootD, g_formSteerCm.load(), g_formSteerTravelCm.load(), g_fh4.steerAtkNoted ? 1 : 0);
    g_fh4 = {}; g_fhEnd.active = false; g_followGround = {};
}
bool Fh4ClampRoot(uint64_t chr, uint64_t root, bool nativeFresh) {
    uint64_t actual = 0;
    if (!chr || chr != g_fh4.owner || chr != FkPlayer() || !root ||
        !Rd(chr + 0x20, actual) || actual != root) return false;
    // #56154: the seal chr is captured ~1.2 s after the press, before its model root exists;
    // a missing/unknown seal is the end-reason's job, so only refuse a real shared root here.
    if (g_fh4.sealRoot && g_fh4.sealRoot == root) return false;
    float k8 = 0;
    if (!Rd(root + 0x3A8, k8) || !std::isfinite(k8)) return false;
    // ally #56104: k6=[root+248]=0 also hides slots 6/16-19 (dark throw layer, head, weapon) that k8=0 leaves.
    float k6 = 0;
    if (!Rd(root + 0x248, k6) || !std::isfinite(k6)) return false;
    if (!g_fh4.root) {
        g_fh4.root = root; g_fh4.multiplier = k8; g_fh4.fade = k6;
        if (k8 == 0 && g_plOutK8 > 0) g_fh4.multiplier = g_plOutK8;  // human #58205: faded out by us, not by the game
        if (k6 == 0 && g_plOutK6 > 0) g_fh4.fade = g_plOutK6;
    }
    else if (g_fh4.root != root) return false; // do not adopt a new model while holding the old one
    else {
        if (nativeFresh || k8 != 0) g_fh4.multiplier = k8;
        if (k6 != 0) g_fh4.fade = k6;
    }
    const int m = g_fh4Mask.load();
    return (!(m & 4) || Fh4Set(root + 0x3A8, 0.f)) && (!(m & 8) || Fh4Set(root + 0x248, 0.f));
}
// pc #56223: the seal yokai fades itself out ~5 s after its spawn: its own model root fade [[seal+20]+248] goes 1 -> 0 at +5.0..+5.5 s
// (ally trace, B440/B444/+3A8 of the seal never change), then it asks for despawn at +5.7 s (held by SealDefer). Nobody was visible from
// then until the SealDefer deadline. [Spirit] FormSealKeep=1 (default) holds the seal root +248 at 1.0 while FormHide=4 owns a captured
// seal that is still in the actor table, with its own root (never the player's).
std::atomic<int> g_fhSealKeep{1};
