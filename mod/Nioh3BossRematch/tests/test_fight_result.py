"""Actual native-clear observer + save-veto (the confirm goes out as a ctx fight event), no game."""
from pathlib import Path
import subprocess, tempfile, os
ROOT=Path(__file__).resolve().parents[3]
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import pick, with_readers  # noqa: E402
def function(path, sig):
 s=(ROOT/path).read_text(); a=s.index(sig); b=s.index('{',a); depth=1; e=b+1
 while depth:
  depth+=(s[e]=='{')-(s[e]=='}'); e+=1
 return s[a:e]
hk=function('mod/boss_rematch/bosslog.cpp','void HkEnd(')
assert hk.index('g_clearWin.store(1)')<hk.index('MaybeEnd()'),'script boss-mode end must record a win before the fight is closed'
# d98feb37f (G-br, audit #12): Boss Rematch no longer writes Training's fight log; a confirmed native clear is published as a Core ctx
# event (bosslog::FightEvent(N3MF_CONFIRM, mission, 0)) and the recorder owns the row. Here: the actual ConfirmNativeWin + VetoClear,
# with FightEvent recorded instead of sent.
code=r'''#include <windows.h>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include "shared/match_fight_ctx_calc.h"
double clockNow=1; uint32_t running=123; int confirms=0; uint32_t confirmedMission=0; bool pending=false;
namespace bosslog {
bool RosterPending() { return pending; }
std::atomic<uint64_t> g_logToken{0}; std::atomic<uint32_t> g_logMission{0};
std::atomic<bool> g_active{true}; std::atomic<double> g_endAt{0}; std::atomic<int> g_clearWin{0};
void FightEvent(int phase, uint32_t mission, uint32_t) { assert(phase==N3MF_CONFIRM); ++confirms; confirmedMission=mission; }
}
namespace fight { double Now() { return clockNow; }
@CONFIRM@
}
std::atomic<uint32_t> g_unbeaten{0}; std::atomic<int> g_unbeatenVetoes{0};
uint64_t G_MS=100; uint32_t g_runningMission=0;
template<class T> bool Rd(uint64_t at,T& value) { value=static_cast<T>(at==G_MS ? 200 : at==208 ? 300 : running); return true; }
void Log(const char*,...) {}
@VETO@
void start() {
 bosslog::g_logToken=1; bosslog::g_logMission=123; bosslog::g_clearWin=0;
 bosslog::g_active=true; bosslog::g_endAt=0; clockNow=1; running=123; g_unbeaten=0; confirms=0; confirmedMission=0; pending=false;
}
int main() {
 start(); assert(!VetoClear(0)); assert(confirms==1&&confirmedMission==123&&bosslog::g_clearWin==1&&bosslog::g_logToken==0); // normal native clear
 assert(!VetoClear(0)); assert(confirms==1); // token spent: one confirm per attempt
 start(); g_unbeaten=123; assert(VetoClear(0)); assert(confirms==1); assert(g_unbeatenVetoes==1); // observed, still vetoed
 start(); bosslog::g_active=false; bosslog::g_endAt=1; clockNow=15; assert(!VetoClear(0)); assert(confirms==1); // late clear inside the 20 s grace
 start(); running=456; assert(!VetoClear(0)); assert(confirms==0&&bosslog::g_logToken==1); // unrelated mission
 start(); bosslog::g_logToken=0; assert(!VetoClear(0)); assert(confirms==0); // no open attempt (explicit return / stale token)
 start(); bosslog::g_active=false; bosslog::g_endAt=1; clockNow=22; assert(!VetoClear(0)); assert(confirms==0); // grace expired
 start(); pending=true; assert(!VetoClear(0)); assert(confirms==0&&bosslog::g_logToken==1); // roster pending keeps the token
 puts("8 native outcome scenarios PASS (clear, once, veto, late clear, mission, token, timeout, roster pending)");
}
'''
code=code.replace('@CONFIRM@',function('mod/boss_rematch/bosslog.cpp','void ConfirmNativeWin(')).replace('@VETO@',pick('VetoClear'))
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp); src=d/'test.cpp'; exe=d/'test.exe';src.write_text(with_readers(code))
 setup=os.environ['N3_MSVC_SETUP']
 cmd=f'call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /W4 /WX /I"{ROOT / "mod"}" /Fo"{d / "test.obj"}" /Fe"{exe}" "{src}"'
 r=subprocess.run('cmd /d /s /c "'+cmd+'"',capture_output=True,text=True);assert r.returncode==0,r.stdout+r.stderr
 r=subprocess.run([str(exe)],capture_output=True,text=True);print(r.stdout);assert r.returncode==0,r.stderr
