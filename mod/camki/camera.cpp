#include "camera.h"

#include <algorithm>
#include <cmath>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../shared/camki_ini.h"
#include "../shared/soul_camera_vertical.h"
#include "../shared/pattern_skip.h"  // #163749
#include "game.h"
#include "../shared/gamerva.h"
#include "hook.h"
#include "logic.h"
#include "rt.h"
#include "screen.h"
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

/*
 * Live fields, from the decompile of the third-person camera update 2aeaa8 (rcx = camera, same object as 2b0e4c):
 *   cam+0xB0  boom length. 2aeaa8 sets it from 2aafc4 each frame, blends it (450 pull, 953730, 9565e4), then after
 *             2b0e4c it reads it again: eye = pivot + normalize(cam+0x310 - pivot) * [cam+0xB0].
 *   cam+0x40  lens in radians. Set from 2aae2c each frame, pulled toward 0.8290314 (47.5 deg) by the pitch blend, then
 *             after 2b0e4c copied into the output camera +0x148 (manager +0x178 is that copy).
 *   2b0e4c (the hooked entry) reads neither field and writes neither, so a store at its entry is what the eye and the
 *   lens use this frame. +2F8 is a timer (2aeaa8 adds dt up to 1000; 900.5 in the 1.0.16 log was 900 + dt), and
 *   +290/+294 are one-shot stick deltas that force 2b0e4c's early exit, so none of them is written any more.
 *
 * While a game screen is open (equipment appearance, other menus, photo mode) the writes stop.
 * The right/up offset eases back to 0 and eases out again after the screen closes. Distance and lens are not stored
 * while it is open, so the blend at 9565e4 keeps the game's own values.
 */
static const uint32_t kOrbitFn = 0x2b0e4c;
static const uint32_t kFovFn = 0x8dad94;
static const uint32_t kBlendFn = 0x9565e4;
static const uint32_t kOutFn = 0x243ed0;
static const uint32_t kOutRet = 0x2afc59;
/* GH #242: the game's closest-hit ray cast and its collision world (both read by 2acdc4, the camera's own wall/floor
   check: call at 2ad1c4 passes rcx = [45b9e50], mask 0x6000, gridCheck 1). */
static const uint32_t kRayFn = 0x19bb08;
static const uint32_t kRayWorld = 0x45b9e50;

// ---- settings (Nioh3CamKiProbe.ini, written by the EngineFix Camera page) ----
static volatile int g_distOn;
static volatile int g_fovOn;
static volatile float g_distSet;
static volatile float g_fovDeg;
static volatile float g_offRightSet;
static volatile float g_offUpSet;
static volatile float g_yawSet;
static volatile float g_pitchSet;
static volatile float g_marginSet = 15.f;  /* TASK #194554 CamFloorMargin */
static volatile int g_lockPct = 100;  // #178504. 100 = the game's lock-on snap.

// "Key=<number>" at the start of the line (no spaces around '='), section ignored.
static int IniFloat(const char* s, const char* key, float* out) {
    size_t n = strlen(key);
    float sign = 1.f, v = 0.f, div = 1.f;
    int frac = 0, any = 0;
    if (strncmp(s, key, n) != 0 || s[n] != '=') return 0;
    s += n + 1;
    if (*s == '+') s++;
    else if (*s == '-') { sign = -1.f; s++; }
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') {
            any = 1;
            if (!frac) v = v * 10.f + (float)(*s - '0');
            else { div *= 10.f; v += (float)(*s - '0') / div; }
        } else if (*s == '.' && !frac) {
            frac = 1;
        } else break;
    }
    if (!any) return 0;
    *out = sign * v;
    return 1;
}

// LoadCamIni split (#162594): one ini line's distance, fov and offset keys
static __forceinline void CamIniParse(const char* line, int& sawDist, int& sawFov, float& dist, float& fov, float& offR,
                                      float& offU) {
    if (IniFloat(line, CAMKI_KEY_DIST, &dist)) sawDist = 1;
    if (IniFloat(line, CAMKI_KEY_FOV, &fov)) sawFov = 1;
    IniFloat(line, CAMKI_KEY_RIGHT, &offR);
    IniFloat(line, CAMKI_KEY_UP, &offU);
}

// clamp the shoulder offsets to +-kOffsetMax (#162594)
static __forceinline void CamIniClampOffsets(float& offR, float& offU) {
    const float kOffMax = camki_ini::kOffsetMax;
    if (!(offR >= -kOffMax && offR <= kOffMax)) offR = offR > 0.f ? kOffMax : -kOffMax;
    if (!(offU >= -kOffMax && offU <= kOffMax)) offU = offU > 0.f ? kOffMax : -kOffMax;
}

// publish the loaded settings to the hooks (#162594)
static __forceinline void CamIniStore(float offR, float offU, float dist, float fov, int distOn, int fovOn) {
    g_offRightSet = offR;
    g_offUpSet = offU;
    g_distSet = distOn ? dist : 0.f;
    g_fovDeg = fovOn ? fov : 0.f;
    g_distOn = distOn;
    g_fovOn = fovOn;
}

void LoadCamIni(void) {
    wchar_t path[MAX_PATH];
    char line[160];
    int sawDist = 0, sawFov = 0, distOn = 0, fovOn = 0, sawLock = 0, sawYaw = 0, sawPitch = 0, sawMargin = 0;
    float margin = 15.f;
    float dist = 0.f, fov = 0.f, offR = 0.f, offU = 0.f, lockF = 100.f, yaw = 0.f, pitch = 0.f;
    if (!BesideAsi(L"" CAMKI_INI_FILE, path)) return;
    if (FILE* f = _wfopen(path, L"rb")) {
        while (fgets(line, (int)sizeof line, f)) {
            if (line[0] == ';' || line[0] == '#') continue;
            CamIniParse(line, sawDist, sawFov, dist, fov, offR, offU);
            if (IniFloat(line, CAMKI_KEY_LOCK, &lockF)) sawLock = 1;
            if (IniFloat(line, CAMKI_KEY_YAW, &yaw)) sawYaw = 1;
            if (IniFloat(line, CAMKI_KEY_PITCH, &pitch)) sawPitch = 1;
            if (IniFloat(line, CAMKI_KEY_MARGIN, &margin)) sawMargin = 1;
        }
        fclose(f);
        distOn = sawDist && dist >= camki_ini::kDistMin && dist <= camki_ini::kDistMax;
        fovOn = sawFov && fov >= camki_ini::kFovMin && fov <= camki_ini::kFovMax;
    }
    if (distOn != g_distOn || fovOn != g_fovOn || (distOn && dist != g_distSet) || (fovOn && fov != g_fovDeg))
        Log("CAM ini dist=%s%.1f fov=%s%.1f", distOn ? "" : "off ", distOn ? dist : 0.f, fovOn ? "" : "off ", fovOn ? fov : 0.f);
    CamIniClampOffsets(offR, offU);
    if (offR != g_offRightSet || offU != g_offUpSet)
        Log("CAM ini offset right=%.1f up=%.1f%s", offR, offU, (offR == 0.f && offU == 0.f) ? " (released, native camera)" : "");
    if (!sawYaw) yaw = 0.f;
    if (yaw < -180.f) yaw = -180.f;
    if (yaw > 180.f) yaw = 180.f;
    if (!sawPitch) pitch = 0.f;
    if (pitch < -80.f) pitch = -80.f;
    if (pitch > 80.f) pitch = 80.f;
    if (yaw != g_yawSet || pitch != g_pitchSet)
        Log("CAM ini yaw=%.1f pitch=%.1f (0 = today's camera)", yaw, pitch);
    g_yawSet = yaw;
    g_pitchSet = pitch;
    margin = OffsetMargin(sawMargin, margin);
    if (margin != g_marginSet) Log("CAM ini floor margin %.0f (15 = default)", margin);
    g_marginSet = margin;
    int lockPct = 100;
    if (sawLock) {
        if (!(lockF >= 0.f && lockF <= 100.f)) lockF = lockF < 0.f ? 0.f : 100.f;
        lockPct = (int)(lockF + 0.5f);
    }
    if (lockPct != g_lockPct) Log("CAM ini lock-on strength %d (0 = camera stays, 100 = game snap)", lockPct);
    g_lockPct = lockPct;
    CamIniStore(offR, offU, dist, fov, distOn, fovOn);
}

// ---- distance + lens: written at the entry of 9565e4 (blend) and again at 2b0e4c (orbit) ----
enum Touch { kTouchIniOff, kTouchUnreadable, kTouchOutOfRange, kTouchWrote, kTouchRead };

static const char* TouchWord(int st) {
    if (st == kTouchRead) return "read";
    if (st == kTouchWrote) return "wrote";
    if (st == kTouchOutOfRange) return "out-of-range";
    if (st == kTouchUnreadable) return "unreadable";
    return "ini-off";
}

// Writes `set` only while the live float is inside [lo, hi] (so it is the field we expect).
static int TouchFloat(uint8_t* cam, int off, int on, float lo, float hi, float set, float* curOut) {
    float cur = 0.f;
    *curOut = 0.f;
    if (!on) return kTouchIniOff;
    if (!cam || !Rd((uintptr_t)(cam + off), &cur, 4)) return kTouchUnreadable;
    *curOut = cur;
    if (cur < lo || cur > hi) return kTouchOutOfRange;
    if (!Wr((uintptr_t)(cam + off), &set, 4)) return kTouchUnreadable;
    return kTouchWrote;
}

struct DistLens {
    float b0, fov40;  // live values before the write
    int bs, fs;       // Touch states
    int Wrote() const { return bs == kTouchWrote || fs == kTouchWrote; }
};
static DistLens ApplyDistLens(uint8_t* cam) {
    DistLens r;
    const int hold = ScreenHold();
    r.bs = TouchFloat(cam, 0x0b0, CamApply(g_distOn, hold), 50.f, 4000.f, g_distSet, &r.b0);
    r.fs = TouchFloat(cam, 0x40, CamApply(g_fovOn, hold), 0.3f, 1.6f, g_fovDeg * 0.017453292f, &r.fov40);
    return r;
}

static volatile LONG g_orbitCalls;
static volatile LONG g_orbitWrites;
static volatile uint64_t g_orbitCamSeen;
static volatile float g_orbitTimerSeen;
static volatile float g_b0Seen;
static volatile int g_b0St;
static volatile float g_camFovSeen;
static volatile int g_camFovSt;

static void OrbitTouch(uint8_t* cam, uint64_t*) {
    float timer = 0.f;
    const DistLens r = ApplyDistLens(cam);
    if (r.Wrote()) InterlockedIncrement(&g_orbitWrites);
    const LONG n = InterlockedIncrement(&g_orbitCalls);
    Rd((uintptr_t)(cam + 0x2f8), &timer, 4);
    g_orbitCamSeen = (uint64_t)(uintptr_t)cam;
    g_orbitTimerSeen = timer;
    g_b0Seen = r.b0;
    g_b0St = r.bs;
    g_camFovSeen = r.fov40;
    g_camFovSt = r.fs;
    if (FirstOrNth(n, 4, 120))
        Log("ORBIT fire n=%ld cam=%llx +B0 %s %.1f +40 %s %.4f (+2F8 timer %.1f read only)",
            (long)n, (unsigned long long)(uintptr_t)cam, TouchWord(r.bs), r.b0, TouchWord(r.fs), r.fov40, timer);
}

/*
 * 9565e4(cam, pivot*, dist* = cam+B0, lens* = cam+40, ...) is the last blend 2aeaa8 runs on +B0/+40 before
 * 2af0d2 reads +B0 into the eye offset that 2b0e4c chases into cam+310, and cam+310 becomes the eye (2aeaa8, after
 * collision: eye = [cam+310]). 1.0.18 wrote +B0 at 2b0e4c entry, after that read, so only collision saw 900.
 * Writing here, at entry, also lets the game's own scripted blend in 9565e4 (+1F0 timer) still run on top.
 */
static volatile LONG g_blendCalls;
static volatile LONG g_blendWrites;
static volatile float g_blendB0Seen;

static void BlendTouch(uint8_t* cam, uint64_t*) {
    const DistLens r = ApplyDistLens(cam);
    if (r.Wrote()) InterlockedIncrement(&g_blendWrites);
    const LONG n = InterlockedIncrement(&g_blendCalls);
    g_blendB0Seen = r.b0;
    if (FirstOrNth(n, 4, 120))
        Log("BLEND fire n=%ld cam=%llx +B0 %s %.1f +40 %s %.4f",
            (long)n, (unsigned long long)(uintptr_t)cam, TouchWord(r.bs), r.b0, TouchWord(r.fs), r.fov40);
}

/* 8dad94 is a 16:9 helper fed from the manager camera copy. Read only: +178 and +458 show whether the source write reached the copies. */
static volatile LONG g_fovCalls;
static volatile uint64_t g_fovCamSeen;
static volatile float g_fovSeen;
static volatile int g_fovSt;
static volatile float g_copyFovSeen;
static volatile int g_copyFovSt;

static void FovTouch(uint8_t* cam, uint64_t*) {
    float cur = 0.f, copy = 0.f;
    const int st = Rd((uintptr_t)(cam + 0x178), &cur, 4) ? kTouchRead : kTouchUnreadable;
    const int cst = Rd((uintptr_t)(cam + 0x458), &copy, 4) ? kTouchRead : kTouchUnreadable;
    const LONG n = InterlockedIncrement(&g_fovCalls);
    g_fovCamSeen = (uint64_t)(uintptr_t)cam;
    g_fovSeen = cur;
    g_fovSt = st;
    g_copyFovSeen = copy;
    g_copyFovSt = cst;
    if (FirstOrNth(n, 4, 120))
        Log("FOV fire n=%ld cam=%llx +178 %s %.4f +458 %s %.4f",
            (long)n, (unsigned long long)(uintptr_t)cam, TouchWord(st), cur, TouchWord(cst), copy);
}

// ---- soul-core follow: Nioh3BossRematch exports the transformed form's camera height target and size scale ----
struct BossRematchCamera {
    float (*target)() = nullptr;      // Nioh3BossRematch_CameraVerticalTarget
    uint64_t (*session)() = nullptr;  // Nioh3BossRematch_CameraVerticalSession (0 = no transformation)
    float (*scale)() = nullptr;       // Nioh3BossRematch_CameraSizeScale
    ULONGLONG retryAt = 0;
};
static BossRematchCamera g_br;
// BossRematch may load after us or be a build without one of the exports: look again once a second until found.
static void FindBossRematchCamera() {
    if (g_br.target && g_br.scale) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_br.retryAt) return;
    g_br.retryAt = now + 1000;
    HMODULE m = N3ModW(L"Nioh3BossRematch");
    if (!m) return;
    if (!g_br.target) {
        g_br.target = (float (*)())GetProcAddress(m, "Nioh3BossRematch_CameraVerticalTarget");
        g_br.session = (uint64_t (*)())GetProcAddress(m, "Nioh3BossRematch_CameraVerticalSession");
    }
    if (!g_br.scale) g_br.scale = (float (*)())GetProcAddress(m, "Nioh3BossRematch_CameraSizeScale");
}

static uint64_t g_soulSession=0;
static float g_soulTarget=0;
static float SoulVerticalOffset(int hold) {
    static soulcamera::Spring spring;
    static LARGE_INTEGER prior={},freq={};LARGE_INTEGER tick;QueryPerformanceCounter(&tick);
    if(!freq.QuadPart)QueryPerformanceFrequency(&freq);
    const float dt=prior.QuadPart && freq.QuadPart ? (float)((double)(tick.QuadPart-prior.QuadPart)/freq.QuadPart) : 0;
    prior=tick;
    g_soulSession=!hold && g_br.session ? g_br.session() : 0;
    g_soulTarget=g_soulSession && g_br.target ? g_br.target() : 0;
    static uint64_t press=0;static float pressMaxStep=0,rawMaxStep=0,priorTarget=0;const float before=spring.y;
    const float result=spring.Step(g_soulTarget,dt,g_soulSession!=0,g_soulSession);
    if(spring.started) {
        if(g_soulSession){press=g_soulSession;pressMaxStep=0;rawMaxStep=0;priorTarget=g_soulTarget;}
        Log("SOUL press=%llu %s blend start offset=%.3f",press,g_soulSession?"enter":"exit",before);
    }
    if(g_soulSession){rawMaxStep=(std::max)(rawMaxStep,std::fabs(g_soulTarget-priorTarget));priorTarget=g_soulTarget;}
    pressMaxStep=(std::max)(pressMaxStep,std::fabs(result-before));
    if(spring.finished)Log("SOUL press=%llu %s blend end offset=%.3f max frame step=%.3f blend max step=%.3f raw max step=%.3f held spikes=%u",
        press,g_soulSession?"enter":"exit",result,pressMaxStep,spring.maxStep,rawMaxStep,spring.rejectedSpikes);
    return result;
}
static bool ApplySoulVertical(uint8_t* out,float y) {
    if(!std::isfinite(y)||y==0)return false;
    float eye[4],target[4];
    if(!Rd((uintptr_t)(out+0x10),eye,16)||!Rd((uintptr_t)(out+0x20),target,16)||!Fin3(eye)||!Fin3(target))return false;
    eye[1]+=y;target[1]+=y;
    return Wr((uintptr_t)(out+0x14),&eye[1],4) && Wr((uintptr_t)(out+0x24),&target[1],4);
}

// pc2 #148479: during a soul transformation pull the eye back from the target by BossRematch's size scale (sqrt of the yokai's drawn size,
// capped), eased so the start and end do not snap. Direction (yaw/pitch) and the target point are unchanged.
static float g_soulDist=1.f;
static bool ApplySoulDistance(uint8_t* out) {
    float want=g_br.scale && g_soulSession ? g_br.scale() : 1.f;
    if(!std::isfinite(want)||want<1.f)want=1.f; if(want>6.f)want=6.f;
    const float d=want-g_soulDist; g_soulDist=(d<0.005f&&d>-0.005f)?want:g_soulDist+d*0.1f;
    if(g_soulDist<=1.0001f)return false;
    float eye[4],target[4];
    if(!Rd((uintptr_t)(out+0x10),eye,16)||!Rd((uintptr_t)(out+0x20),target,16)||!Fin3(eye)||!Fin3(target))return false;
    for(int i=0;i<3;++i)eye[i]=target[i]+(eye[i]-target[i])*g_soulDist;
    return Wr((uintptr_t)(out+0x10),eye,12);
}

/*
 * Camera position offset (CamOffsetRight / CamOffsetUp).
 * 2aeaa8 ends by filling its output camera (rsi = param_2, the manager camera at mgr+30): +10 eye, +20 target,
 * +30 up, +140..+150 lens, then calls 243ed0(out, 1, 1), which builds the view matrices from those fields
 * (call at rva 2afc54, return 2afc59). 243ed0 is shared by many cameras, so the hook only acts when its return
 * address is 2afc59. Eye and target both move by the same vector, so the view direction (yaw/pitch) is unchanged.
 * Nothing in the camera's own state (cam+10/+20/+270/+310, 2ab9f8 does not read the output) is touched, so there
 * is no feedback: with both offsets at 0 the hook writes nothing and the game camera is the native one.
 */
static uint64_t g_outRetAbs;
static volatile LONG g_outCalls;
static volatile LONG g_outWrites;
static float g_offRight;
static float g_offUp;
static float g_yaw;
static float g_pitch;
static volatile float g_offEyeSeen[3];
static volatile float g_offRightSeen;
static volatile float g_offUpSeen;

// #178512: add yaw and pitch, in degrees, to the eye while it stays the same distance from the target.
// Zero does not write, so the stick keeps today's camera. Same output-camera site as the position offset.
static bool OrbitEye(float* eye, const float* tgt, float yawDeg, float pitchDeg) {
    const float v0 = eye[0] - tgt[0], v1 = eye[1] - tgt[1], v2 = eye[2] - tgt[2];
    const float dist = sqrtf(v0 * v0 + v1 * v1 + v2 * v2);
    if (!(dist > 1.f)) return false;
    const float horiz = sqrtf(v0 * v0 + v2 * v2);
    const float yaw = atan2f(v0, v2) + yawDeg * 0.017453292f;
    float pitch = atan2f(v1, horiz) + pitchDeg * 0.017453292f;
    const float lim = 80.f * 0.017453292f;
    if (pitch > lim) pitch = lim;
    if (pitch < -lim) pitch = -lim;
    const float cp = cosf(pitch), sp = sinf(pitch);
    eye[0] = tgt[0] + dist * cp * sinf(yaw);
    eye[1] = tgt[1] + dist * sp;
    eye[2] = tgt[2] + dist * cp * cosf(yaw);
    return std::isfinite(eye[0]) && std::isfinite(eye[1]) && std::isfinite(eye[2]);
}

static float Ease(float cur, float want) {
    float d = want - cur;
    if (d < 0.5f && d > -0.5f) return want;
    return cur + d * 0.2f;
}

/* GH #242: the offset moves the eye after the game's own floor/wall check (2acdc4), so it could push the eye into the
   ground. Cast the game's camera ray from the game's eye along the offset, 15 units past it (the game's margin), and
   keep only the part of the offset that stays 15 units clear (see OffsetHitK / OffsetKStep in logic.h). The ray start
   is the game's eye, which the game already keeps clear, so a hit means our offset is what enters geometry.
   Runs only in the 2afc59 branch: 243ed0 is called there by 2aeaa8 on the thread that ran 2acdc4's casts this frame. */
typedef void* (*RayCastFn)(void* world, const float* start, const float* end, float* hitPos, float* hitNormal,
                           uint64_t mask, char gridCheck, void* ignore);
static RayCastFn g_rayFn;
static uint64_t g_rayWorldAbs;
static float g_offK = 1.f;
static volatile LONG g_rayFaults;
static volatile LONG g_rayHits;

static int CallRay(void* world, const float* s, const float* e, float* hit, float* nrm, int* hitOut) {
    __try {
        *hitOut = g_rayFn(world, s, e, hit, nrm, 0x6000, 1, nullptr) != nullptr;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LONG n = InterlockedIncrement(&g_rayFaults);
        if (n <= 3) Log("OFFSET ray faulted %08lX (n=%ld)%s", GetExceptionCode(), (long)n, n >= 3 ? ", offset collision off" : "");
        return 0;
    }
}

static void OffsetCollide(const float* eye, float* d) {
    alignas(16) float s[4], e[4], hit[4], nrm[4];
    void* world = nullptr;
    float want = 1.f, dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    int isHit = 0;
    const float m = g_marginSet;  /* 2acdc4 margin 15 (extEye = eye + dir*15, eye = hit - 15); CamFloorMargin, TASK #194554 */
    if (!(dl > 0.01f)) return;
    if (g_rayFn && g_rayWorldAbs && g_rayFaults < 3 && Rd(g_rayWorldAbs, &world, 8) && (uintptr_t)world > 0x10000) {
        s[0] = eye[0]; s[1] = eye[1]; s[2] = eye[2]; s[3] = 1.f;
        OffsetRayEnd(s, d, dl, m, e);
        hit[0] = hit[1] = hit[2] = 0.f; hit[3] = 1.f;
        if (CallRay(world, s, e, hit, nrm, &isHit) && isHit && Fin3(hit)) {
            want = OffsetHitK(Dist3(s, hit), dl, m);
            LONG n = InterlockedIncrement(&g_rayHits);
            if (FirstOrNth(n, 3, 600))
                Log("OFFSET collide n=%ld offset %.1f hit at %.1f -> keep %.2f", (long)n, dl, Dist3(s, hit), want);
        }
    }
    g_offK = OffsetKStep(g_offK, want);
    d[0] *= g_offK; d[1] *= g_offK; d[2] *= g_offK;
}

static void OutTouch(uint8_t* out, uint64_t* retSlot) {
    float eye[4], tgt[4], f[3], r[3], u[3], len, d[3];
    LONG n;
    if (!retSlot || !g_outRetAbs || *retSlot != g_outRetAbs) return;
    InterlockedIncrement(&g_outCalls);
    const int hold = ScreenHold();
    FindBossRematchCamera();
    const float soulY=SoulVerticalOffset(hold);
    const bool soulApplied=ApplySoulVertical(out,soulY);
    ApplySoulDistance(out);
    static uint64_t measured=0;static float maxSeal=0,maxApplied=0;
    if(measured!=g_soulSession) {
        if(measured)Log("SOUL press=%llu max seal dY=%.2f max applied cam dY=%.2f",measured,maxSeal,maxApplied);
        measured=g_soulSession;maxSeal=maxApplied=0;
    }
    if(measured){maxSeal=(std::max)(maxSeal,std::fabs(g_soulTarget));if(soulApplied)maxApplied=(std::max)(maxApplied,std::fabs(soulY));}
    g_offRight = Ease(g_offRight, OffWant(g_offRightSet, hold));
    g_offUp = Ease(g_offUp, OffWant(g_offUpSet, hold));
    g_yaw = Ease(g_yaw, OffWant(g_yawSet, hold));
    g_pitch = Ease(g_pitch, OffWant(g_pitchSet, hold));
    g_offRightSeen = g_offRight;
    g_offUpSeen = g_offUp;
    const bool pos = g_offRight != 0.f || g_offUp != 0.f;
    const bool ang = g_yaw != 0.f || g_pitch != 0.f;
    if (!pos && !ang) return;
    if (!Rd((uintptr_t)(out + 0x10), eye, 16) || !Rd((uintptr_t)(out + 0x20), tgt, 16)) return;
    if (!Fin3(eye) || !Fin3(tgt)) return;
    bool moved = false;
    if (pos) {
        f[0] = tgt[0] - eye[0];
        f[1] = tgt[1] - eye[1];
        f[2] = tgt[2] - eye[2];
        len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (len > 1.0f) {
            f[0] /= len; f[1] /= len; f[2] /= len;
            /* right = forward x worldUp (horizontal), up = worldUp with the forward part removed. */
            r[0] = -f[2]; r[1] = 0.f; r[2] = f[0];
            len = sqrtf(r[0] * r[0] + r[2] * r[2]);
            if (len >= 0.01f) {
                r[0] /= len; r[2] /= len;
                u[0] = -f[0] * f[1]; u[1] = 1.f - f[1] * f[1]; u[2] = -f[2] * f[1];
                len = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
                if (len >= 0.01f) {
                    u[0] /= len; u[1] /= len; u[2] /= len;
                    d[0] = r[0] * g_offRight + u[0] * g_offUp;
                    d[1] = r[1] * g_offRight + u[1] * g_offUp;
                    d[2] = r[2] * g_offRight + u[2] * g_offUp;
                    OffsetCollide(eye, d);   /* GH #242: keep the offset eye out of floors/walls */
                    eye[0] += d[0]; eye[1] += d[1]; eye[2] += d[2];
                    tgt[0] += d[0]; tgt[1] += d[1]; tgt[2] += d[2];
                    moved = true;
                }
            }
        }
    }
    if (ang) {
        const float keep0 = eye[0], keep1 = eye[1], keep2 = eye[2];
        if (OrbitEye(eye, tgt, g_yaw, g_pitch)) moved = true;
        else { eye[0] = keep0; eye[1] = keep1; eye[2] = keep2; }
    }
    if (!moved) return;
    if (!Wr((uintptr_t)(out + 0x10), eye, 12)) return;
    if (pos && !Wr((uintptr_t)(out + 0x20), tgt, 12)) return;
    g_offEyeSeen[0] = eye[0];
    g_offEyeSeen[1] = eye[1];
    g_offEyeSeen[2] = eye[2];
    n = InterlockedIncrement(&g_outWrites);
    if (FirstOrNth(n, 3, 600))
        Log("OFFSET fire n=%ld out=%llx right %.1f up %.1f yaw %.1f pitch %.1f eye now %.1f %.1f %.1f",
            (long)n, (unsigned long long)(uintptr_t)out, g_offRight, g_offUp, g_yaw, g_pitch,
            eye[0], eye[1], eye[2]);
}

// 243ed0 is shared by many cameras: hook it only when the third-person camera update's call (2afc54, returns to 2afc59)
// is the one we know, and act only for that return address.
static int OutCallSiteKnown(uint64_t base) {
    uint8_t call[5];
    int32_t rel = 0;
    const uint32_t retRva = Grva(kOutRet);
    const uint32_t outRva = Grva(kOutFn);
    memset(call, 0, sizeof call);
    if (!retRva || !outRva || !Rd((uintptr_t)(base + Grva(kOutRet) - 5), call, 5)) {
        Log("OFFSET call site 2afc54 differs. %02X%02X%02X%02X%02X hook skipped", call[0], call[1], call[2], call[3], call[4]);
        PSkip_Off("CamKiProbe", "OFFSET call site", "CamOffsetRight");  // #163749
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if (call[0] != 0xE8 || (int64_t)retRva + (int64_t)rel != (int64_t)outRva) {
        Log("OFFSET call site 2afc54 differs. %02X%02X%02X%02X%02X hook skipped", call[0], call[1], call[2], call[3], call[4]);
        PSkip_Off("CamKiProbe", "OFFSET call site", "CamOffsetRight");  // #163749
        return 0;
    }
    g_outRetAbs = base + Grva(kOutRet);
    /* GH #242: no ray on an unknown build (Grva 0) -> the offset stays as before, without the floor check. */
    if (Grva(kRayFn) && Grva(kRayWorld)) {
        g_rayFn = reinterpret_cast<RayCastFn>(base + Grva(kRayFn));
        g_rayWorldAbs = base + Grva(kRayWorld);
    } else {
        Log("OFFSET collision ray not found on this build; the offset is not checked against the floor");
    }
    return 1;
}

// ---- hooks ----
static const uint8_t kOrbitHead[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18};
static const uint8_t kBlendHead[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18};
static const uint8_t kFovHead[14] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0x20, 0xFF, 0xFF, 0xFF};
static const uint8_t kOutHead[15] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x32, 0xC0, 0x41, 0x8A, 0xF8};

static CallHook g_orbitHook = {"ORBIT", "", kOrbitHead, sizeof kOrbitHead, OrbitTouch, nullptr,
    "ORBIT hook installed. rva 2b0e4c. An ORBIT fire line is the proof it ran. ctor is 3b4288, not this.", nullptr, 0};
static CallHook g_blendHook = {"BLEND", "", kBlendHead, sizeof kBlendHead, BlendTouch, nullptr,
    "BLEND hook installed. rva 9565e4 (last distance/lens blend before 2aeaa8 builds the eye offset at 2af0d2). A BLEND fire line is the proof it ran.",
    nullptr, 0};
static CallHook g_fovHook = {"FOV", "", kFovHead, sizeof kFovHead, FovTouch, nullptr,
    "FOV hook installed. rva 8dad94. A FOV fire line is the proof it ran.", nullptr, 0};
static CallHook g_outHook = {"OFFSET", " at 243ed0", kOutHead, sizeof kOutHead, OutTouch, OutCallSiteKnown,
    "OFFSET hook installed. rva 243ed0, acts only for the return 2afc59 (third-person output camera). An OFFSET fire line is the proof it moved the eye.",
    nullptr, 0};

// #178504: 2AC086 is the branch before both aim writers in 2AB9F8.
// camera+231 == 0 falls through to the blend stores (2AC126 / 2AC16A / 2AC1BA). Non-zero snaps at 2AC09F.
// Both writers chase the aim at [rbp-0x79]. This stub runs first. It calls LockScale only when camera+4D0
// is set. That byte is written at 2ABEBC from the result of gate 481290, which returns true only when
// character state +AE0 holds a target. Free look keeps +4D0 clear, so the stub replays the 14 stolen
// bytes and does not change the aim. Strength 100 leaves the aim. 0 copies the current aim over it,
// so the snap and the blend both chase where the camera already is.
static const uint32_t kLockGate = 0x2AC086;
static const uint8_t kLockHead[14] = {
    0x80, 0xBE, 0x31, 0x02, 0x00, 0x00, 0x00,  // cmp byte [rsi+231h], 0
    0x0F, 0x10, 0x86, 0x50, 0x02, 0x00, 0x00}; // movups xmm0, [rsi+250h]

static void LockScale(float* cur, float* desired) {
    int p = g_lockPct;
    if (p >= 100) return;
    if (p <= 0) {
        desired[0] = cur[0]; desired[1] = cur[1]; desired[2] = cur[2]; desired[3] = cur[3];
        return;
    }
    const float t = (float)p / 100.f;
    float out[4];
    for (int i = 0; i < 4; ++i) {
        const float a = cur[i], b = desired[i];
        if (!std::isfinite(a) || !std::isfinite(b)) return;
        out[i] = a + (b - a) * t;
    }
    for (int i = 0; i < 4; ++i) desired[i] = out[i];
}

static int InstallLockHook(uint64_t base) {
    static int tried = 0;
    if (!base || tried) return 0;
    tried = 1;
    if (!Grva(kLockGate)) {
        Log("LOCK gate 2AC086 not found on this build, hook skipped");
        PSkip_Off("CamKiProbe", "LOCK", nullptr);
        return 0;
    }
    uint8_t* site = (uint8_t*)(base + Grva(kLockGate));
    if (!HeadMatches("LOCK", " at 2AC086", site, kLockHead, sizeof kLockHead)) return 0;
    uint8_t* stub = AllocStub("LOCK", 128);
    if (!stub) return 0;
    memset(stub, 0, 128);
    // cmp [rsi+4D0]; je replay. Else align, LockScale(camera+250, [rbp-0x79]), restore rsp.
    // Replay the stolen cmp and movups so the je at 2AC099 still sees the flags, then jump to 2AC094.
    static const uint8_t kTpl[] = {
        0x80, 0xBE, 0xD0, 0x04, 0x00, 0x00, 0x00, 0x74, 0x2A,
        0x53, 0x48, 0x89, 0xE3, 0x48, 0x83, 0xE4, 0xF0, 0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8D, 0x8E, 0x50, 0x02, 0x00, 0x00,
        0x48, 0x8D, 0x95, 0x87, 0xFF, 0xFF, 0xFF,
        0x48, 0xB8, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0xFF, 0xD0,
        0x48, 0x89, 0xDC, 0x5B,
        0x80, 0xBE, 0x31, 0x02, 0x00, 0x00, 0x00,
        0x0F, 0x10, 0x86, 0x50, 0x02, 0x00, 0x00,
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,
        0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22};
    static_assert(sizeof kTpl == 79, "lock stub");
    memcpy(stub, kTpl, sizeof kTpl);
    const uint64_t fn = (uint64_t)(void*)LockScale;
    const uint64_t back = (uint64_t)(site + sizeof kLockHead);
    memcpy(stub + 37, &fn, 8);
    memcpy(stub + 71, &back, 8);
    if (!PatchJmp("LOCK", site, sizeof kLockHead, stub, 128)) return 0;
    Log("LOCK hook installed. rva 2AC086, scales the aim only while camera+4D0 is set. LockOnStrength %d. 0 leaves the aim, 100 is the game.", g_lockPct);
    return 1;
}

void InstallCameraHooks(uint64_t base) {
    InstallCallHook(g_orbitHook, base, kOrbitFn);
    InstallCallHook(g_blendHook, base, kBlendFn);
    InstallCallHook(g_fovHook, base, kFovFn);
    InstallCallHook(g_outHook, base, kOutFn);
    InstallLockHook(base);
}

// ---- heartbeat (read only) ----
// LogBoom's camera-manager reads: eye, +0x178, +0x458 and the last camera of the manager's list (split #162529).
// mgr and cam come by reference: the base re-reads them after every Rd (their address escaped), same code.
static __forceinline void BoomReadMgr(const uint64_t& mgr, float* eye, float& m178, float& m458, uint64_t& begin, uint64_t& end,
                                      uint64_t& cam) {
    Rd((uintptr_t)(mgr + 0x40), eye, 12);
    Rd((uintptr_t)(mgr + 0x178), &m178, 4);
    Rd((uintptr_t)(mgr + 0x458), &m458, 4);
    if (Rd((uintptr_t)(mgr + 8), &begin, 8) && Rd((uintptr_t)(mgr + 0x10), &end, 8)
        && end >= begin + 8 && (end - begin) <= 0x2000)
        Rd((uintptr_t)(end - 8), &cam, 8);
}

// a camera's +0xB0 and +0x40 floats, read only for a plausible pointer (split #162529; list and orbit camera)
static __forceinline void BoomCamFloats(const uint64_t& cam, float& b0, float& f40) {
    if (cam > 0x10000) {
        Rd((uintptr_t)(cam + 0x0b0), &b0, 4);
        Rd((uintptr_t)(cam + 0x40), &f40, 4);
    }
}

static void LogBoom(uint64_t base) {
    uint64_t actor = 0, mgr = 0, begin = 0, end = 0, cam = 0;
    float pos[4] = {0, 0, 0, 0};
    float eye[3] = {0, 0, 0};
    float b0 = 0.f, f40 = 0.f, m458 = 0.f, m178 = 0.f, ob0 = 0.f, of40 = 0.f;
    uint64_t ocam = g_orbitCamSeen;
    float dx, dy, dz, boom, horiz;
    if (!Player(base, &actor, pos)) {
        Log("BOOM no player");
        return;
    }
    if (!Grva(kCamMgr) || !Rd(base + Grva(kCamMgr), &mgr, 8) || mgr < 0x10000) {
        Log("BOOM no manager");
        return;
    }
    BoomReadMgr(mgr, eye, m178, m458, begin, end, cam);
    BoomCamFloats(cam, b0, f40);
    BoomCamFloats(ocam, ob0, of40);
    dx = eye[0] - pos[0];
    dy = eye[1] - pos[1];
    dz = eye[2] - pos[2];
    boom = sqrtf(dx * dx + dy * dy + dz * dz);
    horiz = sqrtf(dx * dx + dz * dz);
    Log("BOOM eye %.1f horiz %.1f height %.1f | list cam=%llx +B0 %.1f +40 %.4f | orbit cam=%llx +B0 %.1f +40 %.4f (%.1f deg) | mgr+178 %.4f mgr+458 %.4f",
        boom, horiz, dy, (unsigned long long)cam, b0, f40,
        (unsigned long long)ocam, ob0, of40, of40 * 57.29578f, m178, m458);
}

// LogChain split (#162594): the orbit camera's eye / target / collision points (12 bytes each)
static __forceinline void ChainReadPoints(uint64_t c, float* e10, float* t20, float* e270, float* p280, float* s310) {
    Rd((uintptr_t)(c + 0x10), e10, 12);
    Rd((uintptr_t)(c + 0x20), t20, 12);
    Rd((uintptr_t)(c + 0x270), e270, 12);
    Rd((uintptr_t)(c + 0x280), p280, 12);
    Rd((uintptr_t)(c + 0x310), s310, 12);
}

// the orbit camera's boom length, collision and mode fields (#162594)
static __forceinline void ChainReadFields(uint64_t c, float& b0, float& c344, float& f238, float& f23c, float& f364, int& i36c,
                                          uint8_t& b324, uint8_t& b340, uint8_t& b341, uint8_t& b231, uint8_t& b610) {
    Rd((uintptr_t)(c + 0xb0), &b0, 4);
    Rd((uintptr_t)(c + 0x344), &c344, 4);
    Rd((uintptr_t)(c + 0x238), &f238, 4);
    Rd((uintptr_t)(c + 0x23c), &f23c, 4);
    Rd((uintptr_t)(c + 0x364), &f364, 4);
    Rd((uintptr_t)(c + 0x36c), &i36c, 4);
    Rd((uintptr_t)(c + 0x324), &b324, 1);
    Rd((uintptr_t)(c + 0x340), &b340, 1);
    Rd((uintptr_t)(c + 0x341), &b341, 1);
    Rd((uintptr_t)(c + 0x231), &b231, 1);
    Rd((uintptr_t)(c + 0x610), &b610, 1);
}

// the camera manager's output eye and target (#162594); mgr by reference, its address goes to Rd
static __forceinline void ChainReadMgr(uint64_t base, uint64_t& mgr, float* me, float* mt) {
    if (Grva(kCamMgr) && Rd(base + Grva(kCamMgr), &mgr, 8) && mgr > 0x10000) {
        Rd((uintptr_t)(mgr + 0x40), me, 12);
        Rd((uintptr_t)(mgr + 0x50), mt, 12);
    }
}

/*
 * Read only. Where along 2aeaa8 the eye loses the +B0 length:
 *   d310 = |cam+310 - cam+280| smoothed direction point (2b0e4c) to pivot
 *   d270 = |cam+270 - cam+280| eye after collision 2acdc4 and framing 2afd70 (stored at 2aeaa8 end of that block)
 *   d10  = |cam+10 - cam+20|   eye after the per-frame limiter 8b4598
 *   dOut = |mgr+40 - mgr+50|   output camera eye to target
 * Collision state: +344 smoothed hit length, +340 hit byte, +341 any-hit byte, +324 hold byte.
 * Modes: +610 framing (2afd70), +238 lock blend, +23C limiter lerp, +364/+36C lock state, +231 snap.
 */
static void LogChain(uint64_t base) {
    uint64_t mgr = 0, c = g_orbitCamSeen;
    float e10[4] = {0}, t20[4] = {0}, e270[4] = {0}, p280[4] = {0}, s310[4] = {0}, me[4] = {0}, mt[4] = {0};
    float b0 = 0.f, c344 = 0.f, f238 = 0.f, f23c = 0.f, f364 = 0.f;
    uint8_t b324 = 0, b340 = 0, b341 = 0, b231 = 0, b610 = 0;
    int i36c = 0;
    if (c < 0x10000) {
        Log("CHAIN no orbit camera yet");
        return;
    }
    ChainReadPoints(c, e10, t20, e270, p280, s310);
    ChainReadFields(c, b0, c344, f238, f23c, f364, i36c, b324, b340, b341, b231, b610);
    ChainReadMgr(base, mgr, me, mt);
    Log("CHAIN blend calls=%ld writes=%ld pre+B0 %.1f", (long)g_blendCalls, (long)g_blendWrites, g_blendB0Seen);
    Log("CHAIN +B0 %.1f d310 %.1f d270 %.1f d10 %.1f dOut %.1f | +344 %.1f +340 %u +341 %u +324 %u | +610 %u +238 %.3f +23C %.3f +364 %.3f +36C %d +231 %u",
        b0, Dist3(s310, p280), Dist3(e270, p280), Dist3(e10, t20), Dist3(me, mt),
        c344, b340, b341, b324, b610, f238, f23c, f364, i36c, b231);
}

static void LogCamNow(void);  // #123844, below
void CameraHeartbeat(uint64_t base) {
    static LONG prevOrbit, prevFov;
    const LONG oc = g_orbitCalls, fc = g_fovCalls, ow = g_orbitWrites;
    // +2F8 is only read ("ini-off" until the first ORBIT call); the FOV hook only reads, so its write count is always 0
    Log("HOOK orbit calls=%ld (+%ld/10s) writes=%ld cam=%llx +2F8timer %s %.1f +B0 %s %.1f +40 %s %.4f | fov calls=%ld (+%ld/10s) writes=0 cam=%llx +178 %s %.4f +458 %s %.4f",
        (long)oc, (long)(oc - prevOrbit), (long)ow,
        (unsigned long long)g_orbitCamSeen, TouchWord(oc ? kTouchRead : kTouchIniOff), g_orbitTimerSeen,
        TouchWord(g_b0St), g_b0Seen, TouchWord(g_camFovSt), g_camFovSeen,
        (long)fc, (long)(fc - prevFov),
        (unsigned long long)g_fovCamSeen, TouchWord(g_fovSt), g_fovSeen,
        TouchWord(g_copyFovSt), g_copyFovSeen);
    Log("OFFSET calls=%ld writes=%ld set right %.1f up %.1f now right %.1f up %.1f eye %.1f %.1f %.1f",
        (long)g_outCalls, (long)g_outWrites, g_offRightSet, g_offUpSet, g_offRightSeen, g_offUpSeen,
        g_offEyeSeen[0], g_offEyeSeen[1], g_offEyeSeen[2]);
    LogBoom(base);
    LogChain(base);
    LogCamNow();  // #123844: the newest camera-history line
    prevOrbit = oc;
    prevFov = fc;
}

/* #123844: the camera history ring. The worker fills one CamRec a second; EF's report thread copies it out through
   Nioh3CamKiProbeCamLog (main.cpp) under the same lock. Reads only, through Rd (no write, no scan). */
static const int kCamRecCap = 30;
static CamRec g_camRec[kCamRecCap];
static int g_camRecHead, g_camRecN;
static SRWLOCK g_camRecLock = SRWLOCK_INIT;
static DWORD g_camRecLast;

void CamRecSample(uint64_t base) {
    CamRec r;
    uint64_t actor = 0, mgr = 0, begin = 0, end = 0, listCam = 0, oc = g_orbitCamSeen;
    float pos[4] = {0, 0, 0, 0}, fovRad = 0.f;
    uint8_t hit = 0, snap = 0, framing = 0;
    const DWORD now = GetTickCount();
    if ((DWORD)(now - g_camRecLast) < 1000) return;
    g_camRecLast = now;
    memset(&r, 0, sizeof r);
    r.tick = now;
    r.released = ScreenHold() ? 1 : 0;
    r.distSet = g_distOn ? g_distSet : 0.f;
    if (base && Player(base, &actor, pos)) {
        r.player = 1;
        memcpy(r.pos, pos, 12);
    }
    if (base && Grva(kCamMgr) && Rd(base + Grva(kCamMgr), &mgr, 8) && mgr > 0x10000) {
        Rd((uintptr_t)(mgr + 0x40), r.eye, 12);
        Rd((uintptr_t)(mgr + 0x50), r.tgt, 12);
        if (Rd((uintptr_t)(mgr + 8), &begin, 8) && Rd((uintptr_t)(mgr + 0x10), &end, 8)
            && end >= begin + 8 && (end - begin) <= 0x2000)
            Rd((uintptr_t)(end - 8), &listCam, 8);
    }
    if (oc > 0x10000) {
        r.orbit = 1;
        r.sameCam = (listCam == oc) ? 1 : 0;
        Rd((uintptr_t)(oc + 0xb0), &r.dist, 4);
        if (Rd((uintptr_t)(oc + 0x40), &fovRad, 4)) r.fovDeg = fovRad * 57.29578f;
        Rd((uintptr_t)(oc + 0x340), &hit, 1);
        Rd((uintptr_t)(oc + 0x344), &r.wallLen, 4);
        Rd((uintptr_t)(oc + 0x36c), &r.lock, 4);
        Rd((uintptr_t)(oc + 0x364), &r.lockBlend, 4);
        Rd((uintptr_t)(oc + 0x231), &snap, 1);
        Rd((uintptr_t)(oc + 0x610), &framing, 1);
        r.wallHit = hit ? 1 : 0;
        r.snap = snap ? 1 : 0;
        r.framing = framing ? 1 : 0;
    }
    if (!Fin3(r.eye)) memset(r.eye, 0, sizeof r.eye);
    if (!Fin3(r.tgt)) memset(r.tgt, 0, sizeof r.tgt);
    if (!Fin(r.dist)) r.dist = 0.f;
    if (!Fin(r.fovDeg)) r.fovDeg = 0.f;
    if (!Fin(r.wallLen)) r.wallLen = 0.f;
    if (!Fin(r.lockBlend)) r.lockBlend = 0.f;
    AcquireSRWLockExclusive(&g_camRecLock);
    g_camRec[g_camRecHead] = r;
    g_camRecHead = (g_camRecHead + 1) % kCamRecCap;
    if (g_camRecN < kCamRecCap) ++g_camRecN;
    ReleaseSRWLockExclusive(&g_camRecLock);
}

static void LogCamNow(void) {
    CamRec r;
    char line[512];
    int have;
    AcquireSRWLockShared(&g_camRecLock);
    have = g_camRecN > 0;
    if (have) r = g_camRec[(g_camRecHead + kCamRecCap - 1) % kCamRecCap];
    ReleaseSRWLockShared(&g_camRecLock);
    if (have && CamRecLine(&r, GetTickCount(), line, sizeof line) > 0) Log("%s", line);
}

int CamRecCopy(char* buf, int cap) {
    CamRec copy[kCamRecCap];
    int n, i, used = 0;
    const DWORD now = GetTickCount();
    if (!buf || cap < 2) return 0;
    buf[0] = 0;
    AcquireSRWLockShared(&g_camRecLock);
    n = g_camRecN;
    for (i = 0; i < n; ++i) copy[i] = g_camRec[(g_camRecHead + kCamRecCap - n + i) % kCamRecCap];
    ReleaseSRWLockShared(&g_camRecLock);
    for (i = 0; i < n; ++i) {
        int w;
        if (cap - used < 64) break;
        w = CamRecLine(&copy[i], now, buf + used, cap - used - 1);
        if (w <= 0) continue;
        used += w;
        buf[used++] = '\n';
        buf[used] = 0;
    }
    return used;
}
