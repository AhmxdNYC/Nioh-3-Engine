// Environment for the production FormHide=4 code (formhide4_offline.py). Declarations the fixture defines, plus neutral
// stubs for the systems FormHide4Tick calls that this test does not cover (press queue, steer, follow, crouch cancel, ...).
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <vector>
template<class T> bool Rd(uint64_t,T&);
bool Copy(void*,uint64_t,size_t); bool WrBytes(uint64_t,const void*,size_t);
void Log(const char*,...); uint64_t FkPlayer(); double Now();
uint64_t g_base; std::atomic<int> g_fhMode,g_fhPress; std::atomic<uint64_t> g_fs0CapChr; double g_fs0CapT;
struct { uint64_t actorGlobal; bool active; bool laGuard; } g_fhEnd;
int FormHideSealPresent(uint64_t,uint64_t);
void FormHideEndBegin(uint64_t,uint64_t); const char* FormHideEndReason(uint64_t,uint64_t,double);
bool FormPin(uint64_t,uint64_t); bool FhSealActTick(uint64_t,uint64_t,double,double);
unsigned PadButtons(void*,void*); bool FormHideCodeMatches(uint64_t,const uint8_t*,size_t);
bool InstallCallRetargetAt(uint8_t*,const char*,void*,void**,const char**);
#include "../press_queue.h"  // the real press queue (idle: nothing queued in this test)
// --- environment the production code reads; values are the bosslog.cpp defaults unless noted ---
uint64_t Qpc() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (uint64_t)q.QuadPart; }
inline uint32_t Grva(uint32_t rva) { return rva; }
inline uint64_t GameAt(uint64_t a) { return a; }  // identity Grva (production: base + Grva)
inline uint32_t ActorHiOff(uint32_t v202Off) { return v202Off; }  // sc_addon.h: the v2.02 layout (no DLC2 shift)
int g_pskipOff = 0; int PSkip_Off(const char*, const char*, const char*) { return ++g_pskipOff; }  // #163749 report line (FormHide4Install guards)
std::atomic<int> g_fh4Mask{0x7F};
std::atomic<uint32_t> g_fh4HideOff{0xB440}, g_fh4BlendOff{0xB444};  // forms_probes.inc defaults (the player's hide / blend fields)
pressq::State g_pressQ; std::atomic<bool> g_pickLearned{false}, g_pickOff{false}; std::atomic<double> g_pickT{-100}; std::atomic<uint32_t> g_pickCore{0};
struct PressSnap { std::vector<uint64_t> nodes; double t = -100; bool ok = false; uint64_t player = 0; float groundY = 0; } g_pressSnap;
bool PressSnapTake(double now) { g_pressSnap.t = now; return true; }
bool AliveAtPress(uint64_t) { return false; }
uint64_t PressPrimarySeal(double*) { return 0; }  // no pressed-core primary (primary_ghost_offline.py covers it)
bool NativeSealExitReady(uint64_t, double, uint64_t) { return true; }
std::atomic<uint64_t> g_fkSealChr{0}; std::atomic<uint32_t> g_fkSealDesc{0}, g_fkSealMotion{0}; double g_fkSealT = -1; float g_fkSealDist = -1.f;
std::atomic<int> g_scProbes{0}, g_sieLog{0}, g_pressSlot{0};
std::atomic<double> g_rtAcceptT{-100}, g_rtT0{-100}; double g_sealEdgeT = -100, g_formEndT = -100, g_throwDoneT = -100, g_throwCutT = -100; uint32_t g_throwCutAct = 0;
std::atomic<bool> g_orbHooked{false}; std::atomic<double> g_orbT{-100}; std::atomic<int> g_orbSpawnMs{1800}, g_formNeedUseMs{2200}, g_noSpawnEndMs{400}, g_sealCancelEndMs{600}, g_formNeedSealActMs{0};
std::atomic<int> g_fhDelayMs{0};  // [Spirit] FormHideDelayMs=0: begin on the trigger tick ("delay 0 = same tick, exactly as before")
bool UseConfirmedSince(double) { return true; }
double KnownTransformWaitUntil(double) { return -1; }  // no cold-transform wait
bool ScOn() { return true; } void ScUseGameStart(double) {} void ScUseEnd(const char*, double) {}
std::atomic<bool> g_fccEndReq{false};
struct FccState { double pressT = -100, cancelT = -100, watchUntil = -100, suppressUntil = -100; } g_fcc; void FccCoreTick(double) {}
std::atomic<double> g_ghostReqAt{0}, g_ghostT{0}, g_coverT{0}, g_sealShowAt{0}, g_ghostHideAt{0}; std::atomic<uint64_t> g_ghostReq{0}, g_ghostSeal{0}, g_ghostFadeSeal{0}, g_tailSeal{0};
std::atomic<uint64_t> g_fh4ForceEnd{0}; const char* g_fh4ForceWhy = "forced"; const char* g_fh4EndWhy = "";
struct PressGhost { uint64_t actor=0, root=0; uint32_t key=0; double at=0, hideAt=0; float fade=1, tail=2, base=1, ramp=0; int fadeMs=0; };
bool PressGhostGet(uint64_t, PressGhost&) { return false; } void PressGhostTick() {}
void GhostHideSeal(uint64_t) {} void GhostHideSealLive(uint64_t) {}
int g_despawns = 0; int SealQueueDespawn(uint64_t) { return ++g_despawns; }
bool FormSealExited(uint64_t) { return false; } void RetireFormSeals(uint64_t) {}
bool KeptExtra(uint64_t, uint64_t, float*) { return false; } void RememberKeptExtra(uint64_t, uint64_t, float) {} void ClearKeptExtras() {}
bool LaterSpawnReplacesLiveSeal(uint32_t, float) { return true; }
std::atomic<int> g_plFadeMs{250}, g_showFadeMs{250}; std::atomic<double> g_plFadeT0{0}; std::atomic<uint64_t> g_plFadeChr{0}; uint64_t g_plFadeRoot = 0; float g_plFadeK8 = 1.f, g_plFadeK6 = 1.f;
void PlayerFadeIn(uint64_t) {} void PlayerFadeOut(uint64_t) {}  // human #58173/#58205 fades: off in this test
void FormSizeApply(uint64_t, uint64_t) {} void FormSizeRestoreIfShrunk(uint64_t) {} void FormSizeForget(uint64_t) {}
std::atomic<int> g_fbStyleLive{1}, g_fbStyleQ{0}, g_styleFree{-1}, g_fbPressStyle{-1}, g_fbPressArm{-1}; int FbStyleNow() { return -1; }
std::atomic<bool> g_fbActive{false}; std::atomic<int> g_fbLS{1}; int g_fbLSIni = 1; void FormBlockSet(bool on) { g_fbActive.store(on); }
std::atomic<int> g_formSteerCm{10}, g_formSteerTravelCm{300}; bool FormSteerForCore(uint64_t) { return false; }
void FormSteerPoll(double) {} bool FormSteerTick(double) { return false; } void FormSteerHold(uint64_t, uint64_t, double) {}
int Fh4FollowDecide(double) { return 0; }  // pin mode: FormPin (fixture)
struct { uint64_t owner = 0; float y = 0; bool used = false; } g_followGround;  // follow_ground_offline.py tests the ground restore
void FormFollowGroundBegin(uint64_t) {} bool FormFollowGroundRestore(uint64_t) { return true; } bool FormFollowGroundTarget(uint64_t, float*) { return false; }
bool FormFollowWrite(uint64_t, const float*, bool* = nullptr) { return false; } bool FormFollow(uint64_t, uint64_t) { return true; }
void CoverStartSmoke(uint64_t, double) {}
double g_dbgCutSuppress = -1; static std::atomic<unsigned> g_formUseTick{0};
