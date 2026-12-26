"""Offline regression for the real native-entry handshake and return hook; no game."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
tr = training_source()

def function(src, signature):
    start = src.index(signature)
    begin = src.index("{", start)
    depth = 1
    end = begin + 1
    while depth:
        depth += (src[end] == "{") - (src[end] == "}")
        end += 1
    return src[start:end]

assert "now - g_en.tWarp >= (g_en.moved ? 15000u : 30000u)" in tr
assert "dx * dx + dy * dy + dz * dz" in function(tr, "static __attribute__((noinline)) void MonTick(")

stub = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#define N3T_API
#define __builtin_return_address(x) ((void*)0x1234)
static uintptr_t B;
struct Row { uint32_t mission; const char* id; } row{123, "test"};
struct { int active, confirmed, route; Row* row; } g_en;
static void EntryCoverBegin(Row* r) { (void)r; }
static void EntryCoverEnd(const char* why) { (void)why; }
static void KeepGearRefused(void) {}
struct { int active; } g_sp, g_tr;
struct { int active, respawnAt; } g_vf;
static int dropped; static void TripsGateDrop(const char* o) { dropped += !strcmp(o, "Training"); }
#define TR_GATE "Training"
struct { int active, want; } g_rh;
struct { int valid; } g_home;
static int g_gate_again;
static int stopped, finished, used, returned, masked, alive=1;
static const uint32_t* passed; static uint8_t flag;
static void Log(const char*, ...) {}
static void TrainStop(const char*) { ++stopped; g_tr.active=0; }
static int PlayerDeadNow() { return 0; }
enum { FL_LOSS, FL_QUIT };
static int FightFinish(int) { ++finished; return 1; }
static int GateBossAlive() { return alive; }
static int GateUse() { ++used; return 1; }
static void Mask(int,int) { ++masked; }
static auto p_osdMask = Mask;
static void RealReturn(const uint32_t* p, uint8_t f) { ++returned; passed=p; flag=f; }
static auto o_reqret=RealReturn;
"""
stub += r"""
using DWORD = unsigned long;
struct { uint32_t placement, chr; int world; } g_ar;
static uint64_t wrapper[4], record[2], target=0x10000, player=0x20000, tracked;
static int world=1, live=1, deleted;
static DWORD tick=1000;
static int CurWorld() { return world; }
static uint64_t FindWrapper(uint32_t) { return (uint64_t)wrapper; }
static int Rd64(uint64_t a, uint64_t* out) { memcpy(out,(void*)a,8); return 1; }
static uint64_t PlayerChar() { return player; }
static int InSp(uint64_t a) { return a==tracked; }
static int Actors(uint64_t* out,int) { if(live) { out[0]=target; return 1; } return 0; }
static DWORD GetTickCount() { tick+=1000; return tick; }
static uintptr_t Grva(uintptr_t x) { return x; }
static void DeleteActor(uint64_t a) { assert(a==target); ++deleted; }
"""
# c600c1086 (Trips C1a): the arena place engine moved verbatim to the Trips tool; its delete is common/boss_spawn.h ActorDelete
trips = (ROOT / "mod/tools/trips/trips_place.h").read_text(encoding="utf-8")
stub += "static void ActorDelete(uint64_t a) { DeleteActor(a); }\n"
stub += function(trips, "static int ArenaNativeDuplicateOf(")
stub += function(trips, "static int ArenaNativeDuplicate(")
stub += function(tr, "N3T_API int Nioh3Training_NativeEntryRoute(")
stub += function(tr, "N3T_API void Nioh3Training_NativeEntryResult(")
# the hook itself is the Trips tool's (tools/trips/trips_gate_box.h, trips_gate_test.c); it asks this first and lets the game's exit through on 1
stub += function(tr, "static int TpHostMissionExit(")
stub += r"""
int main() {
    g_en={1,0,1,&row};
    assert(Nioh3Training_NativeEntryRoute(123)==1);
    assert(Nioh3Training_NativeEntryRoute(999)==0);
    Nioh3Training_NativeEntryResult(999,1); assert(!g_en.confirmed);
    Nioh3Training_NativeEntryResult(123,1); assert(g_en.confirmed);
    g_en.active=0; g_en.route=2; // completion must not give the destination away
    assert(Nioh3Training_NativeEntryRoute(123)==2);
    for (int route: {1,2,3,4,5}) {
        g_en={1,1,route,&row}; g_tr.active=1;
        g_sp.active=1; g_vf={1,1}; g_rh.want=1; g_home.valid=1; g_gate_again=1;
        assert(TpHostMissionExit()==1);
        assert(!g_en.active && !g_en.confirmed && !g_en.route);
        assert(!g_sp.active && !g_vf.active && !g_vf.respawnAt && !g_tr.active);
        assert(!g_gate_again);
        assert(!g_rh.want && !g_home.valid);
    }
    assert(stopped==5 && masked==5 && dropped==5);
    g_en={0,1,2,&row}; g_tr.active=0;
    assert(TpHostMissionExit()==1 && finished==1);
    g_en={1,0,1,&row}; Nioh3Training_NativeEntryResult(123,0);
    assert(!g_en.active && !g_en.confirmed && !g_en.route);
    g_tr.active=1; assert(!TpHostMissionExit() && g_tr.active && dropped==6); // no native fight: nothing to clean, the tool decides
    B=(uintptr_t)&DeleteActor-0x2BF7E8;
    g_ar={77,88,1}; wrapper[0]=target; wrapper[3]=(uint64_t)record;
    ((uint32_t*)record)[0]=77; ((uint32_t*)record)[1]=88;
    tracked=target; assert(!ArenaNativeDuplicate() && !deleted); // never delete our dynamic actor
    tracked=0; player=target; assert(!ArenaNativeDuplicate() && !deleted);
    player=0x20000; world=2; assert(!ArenaNativeDuplicate() && !deleted);
    world=1; ((uint32_t*)record)[0]=99; assert(!ArenaNativeDuplicate() && !deleted);
    ((uint32_t*)record)[0]=77; ((uint32_t*)record)[1]=99; assert(!ArenaNativeDuplicate() && !deleted);
    ((uint32_t*)record)[1]=88; live=0; assert(!ArenaNativeDuplicate() && !deleted);
    live=1; assert(ArenaNativeDuplicate() && deleted==1); // exact live native placement only
    puts("PASS: exact-placement dedupe rejects tracked/player/wrong-world/wrong-record/stale actors");
    puts("PASS: ownership handshake, all five native-route exits, cleanup, ordinary Training return");
}
"""
stub = "#include <initializer_list>\n#include <cmath>\n" + stub
with tempfile.TemporaryDirectory(prefix="n3-native-exit-") as folder:
    path = Path(folder)
    source = path / "test.cpp"
    exe = path / "test.exe"
    source.write_text(stub)
    if shutil.which("cl"):
        subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17", str(source), f"/Fe{exe}"], cwd=path, check=True)
    else:  # #98173: no MSVC on PATH, use zig c++ like the other Training tests
        subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-UNDEBUG", str(source), "-o", str(exe)], cwd=path, check=True)
    subprocess.run([str(exe)], cwd=path, check=True)
print("PASS: 30-second fallback and 3D distance source checks")
