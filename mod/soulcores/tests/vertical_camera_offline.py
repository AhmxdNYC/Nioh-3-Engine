from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess
root=Path(__file__).resolve().parent.parent
src=forms_src()
cam=(root.parent/'camki/camera.cpp').read_text()  # probe.cpp split by f58700fe; ApplySoulVertical lives in camera.cpp
pub=src[src.index('std::atomic<float> g_cameraVerticalTarget'):src.index('void FkSlot0Tick(')]
_a=cam.index('static bool ApplySoulVertical(');apply=cam[_a:cam.index('\n}\n',_a)+3]  # the whole production function, nothing else
pre=r'''
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include "../../../shared/soul_camera_vertical.h"
#include "../../sc_game_rvas.h"  // kCameraFollowFn/kCameraReleaseFn named in 0826d956
void Log(const char*,...){}
ULONGLONG ms=100;ULONGLONG TestMs(){return ms;}
#define GetTickCount64 TestMs
std::atomic<int> g_cameraFollowVertical{1};
std::atomic<int> g_cameraOnYokai{1};std::atomic<float> g_cameraSizeMax{3.f};float FormDrawnSize(uint64_t){return 0.f;}uint64_t g_soulSession=0;uint64_t g_base=0;inline uint32_t Grva(uint32_t){return 0;}inline uint64_t GameAt(uint64_t r){return r;}double Now(){return ms/1000.0;}
struct {uint64_t owner=123,seal=456;double capT=1;}g_fh4;
struct {uint64_t actorGlobal=1;}g_fhEnd;
float player[4]={10,100,20,1},seal[4]={30,100,40,1};bool valid=true;int writes=0,reads=0;uint32_t actorKey=0x12340;uint64_t actorRoot=0x123456;bool failPosition=false;
int FormHideSealPresent(uint64_t,uint64_t){return valid?1:0;}
bool Copy(void* out,uint64_t a,size_t n){++reads;if(a==456){memcpy(out,&actorKey,n);return true;}if(a==456+0x20){memcpy(out,&actorRoot,n);return true;}if(failPosition && a==456+0x110)return false;if(a==123+0x110)memcpy(out,player,n);else if(a==456+0x110)memcpy(out,seal,n);else return false;return true;}
bool Rd(uintptr_t a,void* p,size_t n){memcpy(p,(void*)a,n);return true;}
bool Wr(uintptr_t a,const void* p,size_t n){++writes;memcpy((void*)a,p,n);return true;}
bool Fin3(const float* p){return std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]);}
'''
main=(root/'sc_base.cpp').read_text()
safe=main[main.index('bool Copy('):main.index('bool WrU32(')].replace('bool Copy(', 'bool SafeCopy(')
post=r'''
int checks=0;void check(bool v){++checks;if(!v){printf("FAIL %d\n",checks);exit(1);}}
int main(){
 SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 soulcamera::Spring s;
 for(int i=0;i<120;++i){ms+=16;SoulCameraVerticalTick(123);check(s.Step(Nioh3SoulCores_CameraVerticalTarget(),1.f/60)==0);}
 seal[1]=300;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==200);
 seal[1]=106;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0); // TASK #136113: under 20 is the tiny hop
 seal[1]=300;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==200);
 float prev=0;for(int i=0;i<180;++i){float y=s.Step(200,1.f/60);check(y>=prev&&y<=200);prev=y;}check(std::fabs(s.y-200)<.01f);
 // Both eye and target shift along WORLD Y; x/z, distance and view direction preserved.
 alignas(float) unsigned char out[64]={};float eye[4]={10,30,40,1},tgt[4]={12,45,80,1};
 memcpy(out+0x10,eye,16);memcpy(out+0x20,tgt,16);check(ApplySoulVertical(out,s.y));
 float e[4],t[4];memcpy(e,out+0x10,16);memcpy(t,out+0x20,16);
 check(e[0]==10&&e[2]==40&&t[0]==12&&t[2]==80&&std::fabs((t[1]-e[1])-15)<.001f);
 int before=writes;check(!ApplySoulVertical(out,0)&&writes==before);
 // Exit returns smoothly and exactly to zero; no player or seal write occurred.
 g_fh4.owner=0;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 prev=s.y;for(int i=0;i<120;++i){float y=s.Step(0,1.f/60,false);check(y<=prev&&y>=0);prev=y;}check(s.y==0&&player[1]==100&&seal[1]==300);
 // New session at a different height rebases; grounded travel down a slope adds no double movement.
 g_fh4.owner=123;g_fh4.capT=2;player[1]=seal[1]=500;SoulCameraVerticalTick(123);
 player[1]=seal[1]=450;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 seal[1]=350;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==-100);
 seal[1]=10000;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==9550);
 seal[1]=-10000;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==-10450);
 ms+=251;check(Nioh3SoulCores_CameraVerticalTarget()==0);
 g_cameraFollowVertical=0;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 g_cameraFollowVertical=1;valid=false;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 valid=true;seal[1]=std::numeric_limits<float>::quiet_NaN();SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);
 soulcamera::Spring a,b;for(int i=0;i<180;++i)a.Step(200,1.f/60);for(int i=0;i<90;++i)b.Step(200,1.f/30);
 check(std::fabs(a.y-b.y)<.001f);check(std::isfinite(a.Step(NAN,.016f)));
 // Full initial height, tall rise and steady unity gain (no 400 cap).
 g_fh4.owner=123;g_fh4.capT=3;player[1]=100;seal[1]=2100;SoulCameraVerticalTick(123);
 check(Nioh3SoulCores_CameraVerticalTarget()==2000);
 soulcamera::Spring tall;for(int i=0;i<180;++i)tall.Step(2000,1.f/60);
 check(std::fabs(tall.y-2000)<100);
 for(int i=0;i<44;++i)tall.Step(0,1.f/60,false);
 check(std::fabs(tall.y)<.01f);

 // Commit 93d20f9d: enter follows the spring at once (0.06 s half-life, no 0.7 s enter blend); the 0.20 s
 // smootherstep is the release only. Bounds below are the analytic maxima of those curves, not loose caps.
 const float kOmega=1.67834699f/.06f,kE=2.718281828f;
 auto riseStep=[&](float amp,float dt){return amp*kOmega/kE*dt*1.001f+.01f;};       // critically damped max |dy|/frame
 auto fallStep=[&](float amp,float dt){return amp*1.875f/.20f*dt*1.001f+.01f;};     // smootherstep max |dy|/frame
 soulcamera::Spring blend;float last=0,peak=0;
 for(int i=0;i<180;++i){float y=blend.Step(2000,1.f/60,true,7);if(i==0)check(y>0&&y<=riseStep(2000,1.f/60));peak=(std::max)(peak,std::fabs(y-last));check(y>=last);last=y;check(y>=0&&y<=2000);}
 printf("enter max step %.3f / 2000 at 60Hz (bound %.3f)\n",peak,riseStep(2000,1.f/60));check(peak<=riseStep(2000,1.f/60));check(std::fabs(last-2000)<.01f);
 peak=0;
 for(int i=0;i<13;++i){float y=blend.Step(0,1.f/60,false,0);if(i==0)check(y==last);peak=(std::max)(peak,std::fabs(y-last));check(y<=last);last=y;check(y>=0&&y<=2000);}
 printf("exit max step %.3f / 2000 at 60Hz (bound %.3f)\n",peak,fallStep(2000,1.f/60));check(last==0&&peak<=fallStep(2000,1.f/60));
 check(!blend.blending&&blend.filtered==0&&blend.filterVelocity==0); // release finished in 0.20 s and cleared the filter
 // A 0.30 s rise reaches at least 70% of a short 120-unit jump (the bug 93d20f9d fixed: about 15%).
 {soulcamera::Spring rise;float top=0;for(int i=0;i<18;++i)top=(std::max)(top,rise.Step(120,1.f/60,true,1));check(top>=84);}
 blend.Step(-1500,1.f/60,true,8);for(int i=0;i<10;++i)blend.Step(-1500,1.f/60,true,8);
 last=blend.y;blend.Step(0,1.f/60,false);check(blend.y==last);
 for(int i=0;i<6;++i)blend.Step(0,1.f/60,false);
 // Enter during a release starts from the current applied offset and velocity: no jump beyond one spring frame.
 {float v0=blend.v;last=blend.y;blend.Step(1200,1.f/60,true,9);
  check(blend.y>last&&blend.y-last<=std::fabs(v0)/60+riseStep(1200-last,1.f/60));}
 // Same-active session replacement also begins from current applied offset.
 {float v0=blend.v;last=blend.y;blend.Step(3000,1.f/60,true,10);
  check(blend.y>last&&blend.y-last<=std::fabs(v0)/60+riseStep(3000-last,1.f/60));}

 // Dynamic tracking is continuous at steady-state target steps, not only handovers.
 soulcamera::Spring track;for(int i=0;i<240;++i)track.Step(200,.016f,true,1);
 float baseline=track.y;track.Step(1200,.016f,true,1);check(std::fabs(track.y-baseline)<.01f);
 track.Step(200,.016f,true,1);check(std::fabs(track.y-baseline)<.01f); // rejected one-frame spike
 float dynamicPeak=0;last=track.y;
 for(int i=0;i<240;++i){float yy=track.Step(600,.016f,true,1);dynamicPeak=(std::max)(dynamicPeak,std::fabs(yy-last));last=yy;}
 check(std::fabs(track.y-600)<.01f);check(dynamicPeak<=riseStep(400,.016f));
 printf("400-unit sustained step max %.3f at 62.5Hz; isolated 1000-unit spike rejected\n",dynamicPeak);
 track.Step(-200,.016f,true,1);track.Step(-200,.016f,true,1);
 float velocity=track.v;last=track.y;track.Step(0,.016f,false);check(track.y==last&&std::fabs(track.v-velocity)<.001f);
 for(int i=0;i<60;++i)track.Step(0,.016f,false);check(track.y==0&&track.v==0);
 // Actual spring half-response: one 0.06 s step from rest halves the error (exact update).
 soulcamera::Spring half;for(int i=0;i<120;++i)half.Step(0,1.f/60,true,1);
 for(int i=0;i<6;++i)half.Step(40,.01f,true,1);check(std::fabs(half.y-20)<.001f); // 0.06 s half-life
 // Actor disappears mid-enter: producer does not dereference absent storage;
 // consumer finishes its exit using numeric state only.
 g_fh4.capT=20;g_fh4.owner=123;valid=true;seal[1]=1500;SoulCameraVerticalTick(123);
 soulcamera::Spring freed;for(int i=0;i<10;++i)freed.Step(Nioh3SoulCores_CameraVerticalTarget(),1.f/60,true,20);
 valid=false;int savedReads=reads;SoulCameraVerticalTick(123);check(reads==savedReads);
 float atExit=freed.y;freed.Step(0,1.f/60,false);check(freed.y==atExit);
 for(int i=0;i<44;++i){SoulCameraVerticalTick(123);freed.Step(0,1.f/60,false);}
 check(reads==savedReads&&freed.y==0);
 // Present-but-recycled identity must never supply a position to this session.
 valid=true;g_fh4.capT=21;SoulCameraVerticalTick(123);actorKey+=16;SoulCameraVerticalTick(123);
 check(Nioh3SoulCores_CameraVerticalTarget()==0);savedReads=reads;SoulCameraVerticalTick(123);check(reads==savedReads);
 g_fh4.capT=22;failPosition=true;SoulCameraVerticalTick(123);check(Nioh3SoulCores_CameraVerticalTarget()==0);

 // Exercise the production SEH copier on actually released storage.
 void* page=VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);check(page!=nullptr);
 float copy=0;*(float*)page=123;check(SafeCopy(&copy,(uint64_t)page,4)&&copy==123);
 check(VirtualFree(page,0,MEM_RELEASE)!=0);check(!SafeCopy(&copy,(uint64_t)page,4));
 printf("vertical camera target/export/spring/output: %d checks PASS\n",checks);
}
'''
out=root/'build/vertical-camera-test';out.mkdir(parents=True,exist_ok=True)
unit=out/'test.cpp';unit.write_text(pre+safe+pub+apply+post)
setup=Path('tools/msvc/setup_x64.bat');exe=out/'test.exe'
cmd=f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /W4 /Fo"{out / "test.obj"}" /Fe"{exe}" "{unit}"'
r=subprocess.run('cmd /s /c "'+cmd+'"',capture_output=True,text=True);print(r.stdout,end='');print(r.stderr,end='');r.check_returncode()
subprocess.run([str(exe)],check=True,timeout=30)
