"""Compile production BR fight-event ownership (roster phases through Training's "training" service, events recorded) offline."""
from pathlib import Path
import subprocess, sys, tempfile
root=Path(__file__).resolve().parents[3]
s=(root/'mod/boss_rematch/bosslog.cpp').read_text()
def fn(sig):
 a=s.index(sig); b=s.index('{',a); e=b+1; depth=1
 while depth:
  depth+=(s[e]=='{')-(s[e]=='}');e+=1
 return s[a:e]
# Verify notifications cannot be bypassed by the ownership guard, and preserve ordering.
begin=fn('void HkBegin('); end=fn('void HkEnd(')
assert begin.count('NativePhase(1);')==1 and begin.index('NativePhase(1);')<begin.index('MaybeStart(')
assert end.count('NativePhase(2);')==1 and end.index('NativePhase(2);')<end.index('g_clearWin.store(1)')<end.index('MaybeEnd()')
# d98feb37f (G-br, audit #12): fight start / end / confirmed clear go out as Core ctx events (bosslog::FightEvent); Training's
# FightMark / FightToken / SessionActive exports are no longer called. Recorded here instead of sent; the roster-pending
# suppression is Training's "training" service (boss_rematch/training_svc.h), bound here against a fake Core.
code=r'''
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include "@MFCTX@"
#include "@BIND@"
static const Nioh3CoreApi* FakeCore();
#define N3ToolCore FakeCore
#include "@TRSVC@"
#undef N3ToolCore
static bool pending, module=true, available=true, phaseAvailable=true;
static int phaseCalls,lastNativePhase;
static int starts,ends,phase,confirms;
static uint32_t runningMission=77;
int Pending(){return pending;}
void Phase(int p){++phaseCalls;lastNativePhase=p;pending=p==2;}
static bool core=true;
// module = Training loaded and published; available / phaseAvailable = that entry is filled
const void* SvcGet(const char*n,uint32_t min,uint32_t*size){
 static N3TrainingSvc t;
 if(strcmp(n,N3_TRAINING_SVC)||min>1||!module)return nullptr;
 t={N3_SVC_HDR(N3TrainingSvc,1),available?Pending:nullptr,phaseAvailable?Phase:nullptr};
 *size=t.hdr.size;return &t;
}
static const Nioh3CoreApi* FakeCore(){static Nioh3CoreApi c;c.version=4;c.size=sizeof c;c.svc_get=SvcGet;return core?&c:nullptr;}
namespace bosslog {
std::atomic<int> g_logOwn{0},g_clearWin{0};std::atomic<uint64_t>g_logToken{0};std::atomic<uint32_t>g_logMission{0};
std::atomic<bool>g_active{true};std::atomic<double>g_endAt{0};
uint32_t RunningLogMission(){return runningMission;}
void FightEvent(int p,uint32_t mission,uint32_t){assert(mission==runningMission);if(p==N3MF_START)++starts;else if(p==N3MF_CONFIRM)++confirms;else{assert(p==N3MF_WIN||p==N3MF_QUIT);++ends;phase=p;}}
@PENDING@
@PHASE@
@START@
@END@
}
namespace fight {double Now(){return 1;}
@CONFIRM@
}
void reset(){runningMission=77;pending=false;module=available=true;starts=ends=confirms=phase=0;bosslog::g_logOwn=0;bosslog::g_logToken=0;bosslog::g_logMission=0;bosslog::g_clearWin=0;}
int main(){
 reset();bosslog::NativePhase(2);assert(phaseCalls==1&&lastNativePhase==2&&bosslog::RosterPending());
 bosslog::NativePhase(1);assert(phaseCalls==2&&lastNativePhase==1&&!bosslog::RosterPending());
 phaseAvailable=false;bosslog::NativePhase(2);assert(phaseCalls==2);phaseAvailable=true;
 module=false;bosslog::NativePhase(2);assert(phaseCalls==2);module=true;core=false;bosslog::NativePhase(2);assert(phaseCalls==2&&!bosslog::RosterPending());core=true;

 reset();pending=true;bosslog::MaybeStart(1);assert(starts==1&&bosslog::g_logToken==1);
 bosslog::MaybeStart(2);assert(starts==1&&bosslog::g_logToken==1&&bosslog::g_logMission==77); // next roster phase: same fight
 bosslog::g_clearWin=1;bosslog::MaybeEnd();assert(!ends&&bosslog::g_logOwn==1&&bosslog::g_clearWin==1); // intermediate end suppressed
 fight::ConfirmNativeWin(77);assert(!confirms&&bosslog::g_logToken==1); // pending roster keeps the token
 pending=false;bosslog::MaybeEnd();assert(ends==1&&phase==N3MF_WIN&&bosslog::g_logOwn==0);
 bosslog::MaybeEnd();assert(ends==1);fight::ConfirmNativeWin(77);assert(confirms==1);fight::ConfirmNativeWin(77);assert(confirms==1);
 reset();pending=true;bosslog::MaybeStart(1);runningMission=88;
 bosslog::MaybeStart(2);assert(starts==2&&bosslog::g_logMission==88); // a different mission is a new fight
 reset();bosslog::MaybeStart(1);bosslog::g_clearWin=1;bosslog::MaybeEnd();assert(starts==1&&ends==1&&phase==N3MF_WIN);
 reset();bosslog::MaybeStart(1);bosslog::MaybeEnd();assert(ends==1&&phase==N3MF_QUIT);
 reset();pending=true;bosslog::MaybeStart(1);pending=false;bosslog::MaybeEnd();assert(ends==1&&phase==N3MF_QUIT); // the recorder turns it into a loss
 reset();available=false;pending=true;assert(!bosslog::RosterPending());bosslog::MaybeStart(1);bosslog::g_clearWin=1;bosslog::MaybeEnd();assert(starts==1&&ends==1&&phase==N3MF_WIN);
 reset();module=false;assert(!bosslog::RosterPending());bosslog::MaybeStart(1);assert(starts==1); // no Training: events still published
 puts("PASS BR roster ownership: first/repeated phase, suppressed end/clear, one final result, new mission, single, quit, missing entry/Training/Core");
}
'''.replace('@BIND@',(root/'mod/common/tool_bind.h').as_posix()).replace('@TRSVC@',(root/'mod/boss_rematch/training_svc.h').as_posix()).replace('@MFCTX@',(root/'mod/shared/match_fight_ctx_calc.h').as_posix())
for key,sig in [('PHASE','void NativePhase('),('PENDING','bool RosterPending('),('START','void MaybeStart('),('END','void MaybeEnd('),('CONFIRM','void ConfirmNativeWin(')]:code=code.replace('@'+key+'@',fn(sig))
with tempfile.TemporaryDirectory() as d:
 p=Path(d);src=p/'test.cpp';exe=p/'test.exe';src.write_text(code)
 subprocess.run([sys.executable,'-m','ziglang','c++','-std=c++17','-O2','-UNDEBUG',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
