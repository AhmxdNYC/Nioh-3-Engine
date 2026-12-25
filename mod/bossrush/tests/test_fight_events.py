"""Compile the production fight events of Boss Rematch (start, end, confirmed clear) offline; the events are recorded."""
from pathlib import Path
import subprocess, sys, tempfile
root=Path(__file__).resolve().parents[3]
s=(root/'mod/bossrush/one/bosslog.cpp').read_text()
def fn(sig):
 a=s.index(sig); b=s.index('{',a); e=b+1; depth=1
 while depth:
  depth+=(s[e]=='{')-(s[e]=='}');e+=1
 return s[a:e]
begin=fn('void HkBegin('); end=fn('void HkEnd(')
assert 'MaybeStart(' in begin and end.index('g_clearWin.store(1)')<end.index('MaybeEnd()')
code=r'''
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include "@MFCTX@"
static int starts,ends,phase,confirms;
static uint32_t runningMission=77;
namespace bosslog {
std::atomic<int> g_logOwn{0},g_clearWin{0};std::atomic<uint64_t>g_logToken{0};std::atomic<uint32_t>g_logMission{0};
std::atomic<bool>g_active{true};std::atomic<double>g_endAt{0};
uint32_t RunningLogMission(){return runningMission;}
void FightEvent(int p,uint32_t mission,uint32_t){assert(mission==runningMission);if(p==N3MF_START)++starts;else if(p==N3MF_CONFIRM)++confirms;else{assert(p==N3MF_WIN||p==N3MF_QUIT);++ends;phase=p;}}
@START@
@END@
}
namespace fight {double Now(){return 1;}
@CONFIRM@
}
void reset(){runningMission=77;starts=ends=confirms=phase=0;bosslog::g_logOwn=0;bosslog::g_logToken=0;bosslog::g_logMission=0;bosslog::g_clearWin=0;}
int main(){
 reset();bosslog::MaybeStart(1);assert(starts==1&&bosslog::g_logToken==1&&bosslog::g_logMission==77);
 bosslog::g_clearWin=1;bosslog::MaybeEnd();assert(ends==1&&phase==N3MF_WIN&&bosslog::g_logOwn==0);
 bosslog::MaybeEnd();assert(ends==1);fight::ConfirmNativeWin(77);assert(confirms==1);fight::ConfirmNativeWin(77);assert(confirms==1); // one result per fight
 reset();bosslog::MaybeStart(1);runningMission=88;bosslog::MaybeStart(2);assert(starts==2&&bosslog::g_logMission==88); // a different mission is a new fight
 reset();bosslog::MaybeStart(1);bosslog::MaybeEnd();assert(ends==1&&phase==N3MF_QUIT); // the recorder turns it into a loss
 puts("PASS BR fight events: start, win, one final result, new mission, quit");
}
'''.replace('@MFCTX@',(root/'mod/shared/match_fight_ctx_calc.h').as_posix())
for key,sig in [('START','void MaybeStart('),('END','void MaybeEnd('),('CONFIRM','void ConfirmNativeWin(')]:code=code.replace('@'+key+'@',fn(sig))
with tempfile.TemporaryDirectory() as d:
 p=Path(d);src=p/'test.cpp';exe=p/'test.exe';src.write_text(code)
 subprocess.run([sys.executable,'-m','ziglang','c++','-std=c++17','-O2','-UNDEBUG',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
