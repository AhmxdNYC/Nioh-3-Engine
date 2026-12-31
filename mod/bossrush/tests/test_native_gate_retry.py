"""Execute production delayed native retry with an owned-return state fixture."""
from pathlib import Path
import subprocess,sys,tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import has, pick, with_readers  # noqa: E402
code=r'''
#include <atomic>
#include <cstdint>
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstdarg>
#include <cstring>
#include <string>
using ULONGLONG=uint64_t;
struct Snap{bool queueBusy=false;};
constexpr int aNone=0,aActive=1,aReturning=2,aQuarantined=3,kIdle=0,kReqEmaki=4,kReqFight=6;
struct Row{bool waves=false;}; std::vector<Row> g_rows(8);
namespace rcore{inline bool WavesRow(const Row& r){return r.waves;}}
int lastKind;
int g_nativeAgainRow; ULONGLONG g_nativeAgainAt;
uint64_t g_nativeAgainSequence,g_nativeAgainEpoch,g_attemptSequence;
std::atomic<uint64_t> g_requestEpoch;
std::atomic<int> g_attemptPhase,g_state,g_req;
int g_pend,posts,lastRow; bool sessionLost,blocked,hidden;
std::vector<std::string> logs; void Log(const char* f,...){char b[512];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);logs.push_back(b);}
int Count(const char* k){int n=0;for(auto& l:logs)n+=strstr(l.c_str(),k)!=nullptr;return n;}
const char* SessionGate(const Snap&){return sessionLost?"lost":nullptr;}
const char* Gates(const Snap& q,bool){return blocked?"blocked":q.queueBusy?"mission queue busy":hidden?"in a boss fight":nullptr;}
void Post(uint32_t kind,int row,const char*){assert(kind==kReqFight||kind==kReqEmaki);posts++;lastRow=row;lastKind=(int)kind;g_requestEpoch++;g_req=kind;}
@BODY@
void reset(){g_nativeAgainRow=7;g_nativeAgainAt=100;g_nativeAgainSequence=g_attemptSequence=12;
 g_nativeAgainEpoch=g_requestEpoch=3;g_attemptPhase=aReturning;g_state=2;g_req=g_pend=posts=0;sessionLost=blocked=hidden=false;}
int main(){Snap s;
 reset();NativeGateRetryTick(s,200);assert(!posts&&g_nativeAgainRow==7);
 g_attemptPhase=aNone;NativeGateRetryTick(s,201);assert(!posts); // restoration has not gone idle
 g_state=kIdle;blocked=true;NativeGateRetryTick(s,202);assert(!posts); // fight/load gate still blocks
 blocked=false;NativeGateRetryTick(s,203);assert(!posts); // crash #78: home just came up, settle window starts
 NativeGateRetryTick(s,5202);assert(!posts); // 4999 ms: still settling
 blocked=true;NativeGateRetryTick(s,5203);assert(!posts); // a gate closes again: the window restarts
 blocked=false;NativeGateRetryTick(s,5204);NativeGateRetryTick(s,10203);assert(!posts);
 NativeGateRetryTick(s,10204);assert(posts==1&&lastRow==7&&lastKind==kReqFight&&g_nativeAgainRow==-1);
 NativeGateRetryTick(s,10205);assert(posts==1);
 for(int k=0;k<5;k++){reset();if(k==0)g_requestEpoch++;if(k==1)g_attemptSequence++;if(k==2)g_attemptPhase=aQuarantined;
 if(k==3)sessionLost=true;if(k==4)g_nativeAgainAt=50; // fresh press: busyAt is keyed on the press time (#105462)
 NativeGateRetryTick(s,k==4?120051:200);assert(!posts&&g_nativeAgainRow==-1);}
 reset();g_attemptPhase=aNone;g_state=kIdle;g_req=1;NativeGateRetryTick(s,200);assert(!posts);
 g_req=0;g_pend=1;NativeGateRetryTick(s,201);assert(!posts);
 reset();g_rows[7].waves=true;g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,203);assert(!posts);
 NativeGateRetryTick(s,5203);assert(posts==1&&lastRow==7&&lastKind==kReqEmaki); // a Waves row retries as the scroll Fight now
 reset();g_nativeAgainAt=9000;g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,9100);NativeGateRetryTick(s,14099);assert(!posts); // a new retry gets its own window
 NativeGateRetryTick(s,14100);assert(posts==1);
 // #105916: one uninterrupted window = one 'home is up' line; an interrupted window logs why and the restart is window 2
 reset();logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);NativeGateRetryTick(s,5299);NativeGateRetryTick(s,5300);
 assert(posts==1&&Count("home is up")==1&&Count("window 1, 200 ms after the press")==1&&Count("settle interrupted")==0);
 reset();g_nativeAgainAt=200;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);blocked=true;NativeGateRetryTick(s,2100);NativeGateRetryTick(s,2200);
 assert(!posts&&Count("settle interrupted after 1800 ms (blocked)")==1); // logged once, not per busy tick
 blocked=false;NativeGateRetryTick(s,11000);assert(Count("home is up")==2&&Count("window 2, 10800 ms after the press")==1);
 NativeGateRetryTick(s,15999);assert(!posts);NativeGateRetryTick(s,16000);assert(posts==1); // the full 5 s runs once more, from the new clear
 reset();g_nativeAgainAt=150;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);g_pend=1;NativeGateRetryTick(s,400);
 assert(Count("settle interrupted after 100 ms (request pending)")==1);
 reset();g_nativeAgainAt=120;logs.clear();g_state=kIdle;NativeGateRetryTick(s,300);assert(Count("settle interrupted")==0&&Count("home is up")==0); // busy before any window: no line
 // #106167 (Ally #106152): the 10 s mission queue cooldown inside a window keeps the settle clock; the request waits for the queue
 reset();g_nativeAgainAt=210;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);
 s.queueBusy=true;NativeGateRetryTick(s,1065);NativeGateRetryTick(s,5300);NativeGateRetryTick(s,11064);
 assert(!posts&&Count("settle interrupted")==0&&Count("mission queue cooldown 765 ms into settle window 1")==1); // logged once
 s.queueBusy=false;NativeGateRetryTick(s,11065);assert(posts==1&&lastRow==7&&Count("home is up")==1);
 assert(Count("mission queue free after 10000 ms of cooldown; window 1 has settled 10765 ms")==1); // was: window 2 + another full 5 s
 // the queue frees before 5 s: the window still needs its full 5 s from home up
 reset();g_nativeAgainAt=220;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);
 s.queueBusy=true;NativeGateRetryTick(s,1000);s.queueBusy=false;NativeGateRetryTick(s,2000);NativeGateRetryTick(s,5299);assert(!posts);
 NativeGateRetryTick(s,5300);assert(posts==1);
 // a gate hidden behind the queue reason (boss fight) is a real interruption with its own name
 reset();g_nativeAgainAt=230;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);
 s.queueBusy=true;hidden=true;NativeGateRetryTick(s,1065);assert(Count("settle interrupted after 765 ms (in a boss fight)")==1&&Count("cooldown")==0);
 hidden=false;NativeGateRetryTick(s,2000);assert(Count("home is up")==1); // queue still busy, window closed: no new window yet
 s.queueBusy=false;NativeGateRetryTick(s,12000);assert(Count("window 2, 11770 ms after the press, home was busy 10935 ms")==1);
 NativeGateRetryTick(s,16999);assert(!posts);NativeGateRetryTick(s,17000);assert(posts==1);
 // other gates still restart at once, even mid-cooldown
 reset();g_nativeAgainAt=240;logs.clear();g_attemptPhase=aNone;g_state=kIdle;NativeGateRetryTick(s,300);s.queueBusy=true;NativeGateRetryTick(s,400);
 blocked=true;NativeGateRetryTick(s,500);assert(Count("settle interrupted after 200 ms (blocked)")==1);
 blocked=false;s.queueBusy=false;NativeGateRetryTick(s,600);assert(Count("window 2")==1);NativeGateRetryTick(s,5599);assert(!posts);NativeGateRetryTick(s,5600);assert(posts==1);
 // queue busy before any window opens is not a window
 reset();g_nativeAgainAt=250;logs.clear();g_attemptPhase=aNone;g_state=kIdle;s.queueBusy=true;NativeGateRetryTick(s,300);NativeGateRetryTick(s,9000);
 assert(!posts&&Count("home is up")==0&&Count("cooldown")==0);s.queueBusy=false;NativeGateRetryTick(s,10000);NativeGateRetryTick(s,15000);assert(posts==1);
 puts("PASS native gate retry: #106167 queue cooldown keeps the settle clock, complete return only, normal gates, 5 s settle after home is up (#78), once, new action/attempt/session/quarantine/timeout cancellation, busy requests");
}
'''.replace('@BODY@','#ifndef _MSC_VER\n#define __forceinline inline\n#endif\n'+pick('NgrHomeUp NativeGateRetryTick'))  # #163783: settle-window open block -> NgrHomeUp
# Actions must use guarded return, and game thread revalidates identity before arming retry.
assert has('Post(kReqExit, -1, "native Proceed gate")')
assert has('if (!AgainAskTrips(row, item == kItFightAgainNow ? "directly" : "through the shrine")) Post(kReqNativeAgain, row, "native Proceed gate");')
assert has('if (g_againAskRow.load() < 0 || !BrTripsAgainTake()) return;')  # the Trips tool says when
assert has('Attempt().row != row') and has('Rows()[(size_t)row].missionId != NativeGateMission()')
assert has('if (!rc && kind == kReqNativeAgain)')
with tempfile.TemporaryDirectory() as d:
 p=Path(d);src=p/'test.cpp';exe=p/'test.exe';src.write_text(with_readers(code))
 subprocess.run([sys.executable,'-m','ziglang','c++','-std=c++17','-O2','-UNDEBUG',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
