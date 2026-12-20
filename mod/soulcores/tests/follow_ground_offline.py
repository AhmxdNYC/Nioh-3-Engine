from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess
root=Path(__file__).resolve().parent.parent
src=forms_src('utf-8')
helper=src[src.index('struct FormFollowGroundState'):src.index('// FormFollow helpers (split #164023)')]  # #164023: FfFaceCheckLog sits above FormFollow; the excerpt below stops before its call
follow=src[src.index('bool FormFollow(uint64_t'):src.index('    float m[12] = {}, sm[12] = {};',src.index('bool FormFollow(uint64_t'))]+'return true;}\n'
restore=src[src.index('void Fh4Restore(uint64_t'):src.index('bool Fh4ClampRoot(')]
_b=src.index('static bool FormFollowGroundBody() {');body=src[_b:src.index('\n}\n',_b)+3]  # real body-height read (human #140988), defined after g_fh4 in forms.cpp
RVAS_H = '#include "' + (root / 'sc_game_rvas.h').as_posix() + '"\n'  # named RVAs the cut code uses (rewrite M10 P7)
pre=RVAS_H + r'''
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
struct {uint64_t player=0;double t=-100;float groundY=0;} g_pressSnap;
double Now(){return 10;}
float playerPos[4]={10,13674,20,1},sealPos[4]={30,13951,40,1};
float warpLift=0;
bool readable=true,warpOk=true,writeOk=true,blocked=true;int warps=0,writes=0,present=1;
uint64_t currentPlayer=123,g_base=0;std::atomic<int> g_fhWarp{1};
struct {uint64_t actorGlobal=1;bool active=true;} g_fhEnd;
struct {uint64_t owner=0,seal=0,root=0;float multiplier=1,fade=1,blend=0;uint8_t hide=0;bool steer=false,steerAtkNoted=false;float steerD=0,steerRootD=0;} g_fh4;  // fields Fh4Restore reads (Fh4State)
std::atomic<int> g_fbLS{1},g_formSteerCm{10},g_formSteerTravelCm{300};int g_fbLSIni=1;  // human #130495 stick re-block on restore
bool FormSteerForCore(uint64_t){return false;}
int PSkip_Off(const char*,const char*,const char*){return 0;}  // #163749 note; FormFollow only calls it with no actor table

std::atomic<bool> g_fh4Fault{false};
uint64_t FkPlayer(){return currentPlayer;}uint64_t Grva(uint64_t a){return a;}
uint64_t GameAt(uint64_t a){return a;}bool GrvaRel(uint64_t,uint64_t){return true;}  // identity Grva; production: base + Grva, both ends found
std::atomic<uint32_t> g_fh4HideOff{0xB440},g_fh4BlendOff{0xB444};  // forms_probes.inc defaults (the player's hide / blend fields)
void Log(const char*,...){}void FormBlockSet(bool b){blocked=b;}
bool FormHideCodeMatches(uint64_t,const uint8_t*,size_t){return false;}
int FormHideSealPresent(uint64_t,uint64_t){return present;}
bool Copy(void* out,uint64_t a,size_t n){if(!readable)return false;if(a==123+0x110){memcpy(out,playerPos,n);return true;}if(a==456+0x110){memcpy(out,sealPos,n);return true;}return false;}
bool FormPinWarpCall(uint64_t p,const float* pos){++warps;if(!warpOk||p!=123)return false;memcpy(playerPos,pos,16);playerPos[1]+=warpLift;return true;}
bool WrBytes(uint64_t a,const void* p,size_t n){++writes;if(!writeOk||a!=123+0x110)return false;memcpy(playerPos,p,n);return true;}
template<class T>bool Rd(uint64_t a,T& v){if(a==123+0x20){uint64_t rootValue=1000;v=(T)rootValue;return true;}v=(T)0;return true;}
template<class T>bool Fh4Set(uint64_t,T){return true;}
'''
# helper declares these; the yokai body (FormSteerBodyPos) is a controllable buffer: bodyOk=false = not readable now
mid='uint64_t ActorTableGlobal(){return g_fhEnd.actorGlobal;}\nfloat bodyPos[4]={30,13674,40,1};bool bodyOk=false;int bodyReads=0;static bool FormSteerBodyPos(uint64_t seal,float* p){++bodyReads;if(!bodyOk||seal!=456)return false;memcpy(p,bodyPos,16);return true;}\n'
post=r'''
int checks=0;void check(bool b){++checks;if(!b){printf("FAIL %d\n",checks);exit(1);}}
void reset(){g_pressSnap={};warpLift=0;playerPos[0]=10;playerPos[1]=13674;playerPos[2]=20;playerPos[3]=1;sealPos[0]=30;sealPos[1]=13951;sealPos[2]=40;sealPos[3]=1;readable=warpOk=writeOk=true;warps=writes=0;currentPlayer=123;present=1;g_fhWarp=1;g_fh4={};g_fh4.owner=123;g_fh4.seal=456;g_fh4.root=1000;g_fhEnd.active=true;g_fh4Fault=false;bodyOk=false;bodyPos[0]=30;bodyPos[1]=13674;bodyPos[2]=40;bodyPos[3]=1;FormFollowGroundBegin(123);}
void body(float y){bodyOk=true;bodyPos[1]=y;}
int main(){
 // Follow ceiling = the press's start height (no live yokai body read).
 reset();check(FormFollow(123,456));check(playerPos[1]==13674&&playerPos[0]==30&&playerPos[2]==40);check(sealPos[1]==13951);
 for(float y:{13674.f,13750.f,13951.f,14252.f}){sealPos[1]=y;check(FormFollow(123,456)&&playerPos[1]==13674);}
 Fh4Restore(123);check(!g_fh4.owner&&!g_followGround.owner&&!blocked&&playerPos[1]==13674);
 // human #140988: with the yokai body readable the ceiling is the higher of start and body height.
 reset();body(14000);sealPos[1]=14252;check(FormFollow(123,456)&&playerPos[1]==14000);
 reset();body(13000);sealPos[1]=14252;check(FormFollow(123,456)&&playerPos[1]==13674);
 // Following can descend. Exit puts the player on the yokai body's height NOW (human #141230/#141250).
 reset();sealPos[1]=13600;check(FormFollow(123,456)&&playerPos[1]==13600);Fh4Restore(123);check(playerPos[1]==13600&&!g_fh4.owner); // no body read: left where the game put them
 reset();sealPos[1]=13400;check(FormFollow(123,456)&&playerPos[1]==13400);body(13674);Fh4Restore(123);check(playerPos[1]==13674&&!g_fh4.owner);
 reset();g_fhWarp=0;check(FormFollow(123,456)&&warps==0&&writes==1&&playerPos[1]==13674);
 reset();warpOk=false;check(FormFollow(123,456)&&warps==1&&writes==1&&playerPos[1]==13674);
 reset();warpOk=writeOk=false;check(!FormFollow(123,456)&&!g_followGround.used&&playerPos[1]==13674);
 // Any exit uses actual Fh4Restore; correct an elevated residual to the body height without changing X/Z.
 reset();g_followGround.used=true;playerPos[1]=14252;body(13674);Fh4Restore(123);check(playerPos[1]==13674&&playerPos[0]==10&&playerPos[2]==20&&!g_fh4.owner);
 reset();g_followGround.used=true;playerPos[1]=14252;Fh4Restore(123);check(playerPos[1]==14252&&warps==0&&writes==0&&!g_fh4.owner); // no body: no height of ours
 // Failed restore write keeps the backup for a retry; input is released either way.
 reset();g_followGround.used=true;playerPos[1]=13951;body(13674);warpOk=writeOk=false;Fh4Restore(123);check(g_fh4Fault&&g_fh4.owner==123&&g_followGround.owner==123&&!blocked);
 warpOk=true;Fh4Restore(123);check(playerPos[1]==13674&&!g_fh4.owner);
 reset();playerPos[1]=13951;body(13674);Fh4Restore(123);check(playerPos[1]==13951&&warps==0&&writes==0); // non-follow Doji untouched
 reset();g_followGround.used=true;playerPos[1]=13951;body(13674);currentPlayer=999;Fh4Restore(999);check(warps==0&&writes==0); // replacement player never warped
 // Live 05:07:16 (BR b44165d0): a body Y read earlier must not pull the player into the ground after the seal is gone.
 reset();sealPos[1]=13400;body(13500);check(FormFollow(123,456)&&g_followGround.bodyHave);bodyOk=false;playerPos[1]=13951;
 {int w=writes,wp=warps;Fh4Restore(123);check(playerPos[1]==13951&&writes==w&&warps==wp&&!g_fh4.owner);}
 reset();readable=false;FormFollowGroundBegin(123);readable=true;check(!FormFollow(123,456)&&warps==0&&writes==0);
 reset();sealPos[1]=std::numeric_limits<float>::quiet_NaN();check(!FormFollow(123,456)&&warps==0&&writes==0);
 reset();present=0;check(!FormFollow(123,456)&&warps==0&&writes==0);
 reset();float hold[4]={55,14252,77,1};check(FormFollowGroundTarget(123,hold)&&hold[1]==13674&&hold[0]==55&&hold[2]==77);
 check(!FormFollowGroundTarget(999,hold));
 // TASK #136113: an end difference of 80 or less is the camera bump: left alone, no write.
 reset();playerPos[1]=21792;FormFollowGroundBegin(123);g_followGround.used=true;playerPos[1]=21784;body(21792);Fh4Restore(123);
 check(playerPos[1]==21784&&writes==0&&warps==0&&!g_fh4.owner);FormFollowGroundBegin(123);check(g_followGround.y==21784);
 reset();g_pressSnap.player=123;g_pressSnap.t=9;g_pressSnap.groundY=21792;playerPos[1]=21784.4f;FormFollowGroundBegin(123);
 check(g_followGround.y==21792);g_followGround.used=true;body(21792);Fh4Restore(123);check(playerPos[1]==21784.4f&&writes==0);
 reset();g_followGround.used=true;body(13674);playerPos[1]=13674+80;Fh4Restore(123);check(playerPos[1]==13674+80&&writes==0);
 reset();g_followGround.used=true;body(13674);playerPos[1]=13674+81;Fh4Restore(123);check(playerPos[1]==13674);
 reset();g_pressSnap.player=999;g_pressSnap.t=9;g_pressSnap.groundY=1;FormFollowGroundBegin(123);check(g_followGround.y==13674);
 reset();g_pressSnap.player=123;g_pressSnap.t=.5;g_pressSnap.groundY=1;FormFollowGroundBegin(123);check(g_followGround.y==13674);

 // #82480: native warp succeeds but raises Y for collision resolution; verify and clamp its result.
 reset();warpLift=23;check(FormFollow(123,456)&&playerPos[1]==13674&&writes==1);
 g_followGround.used=true;playerPos[1]=13800;body(13674);check(FormFollowGroundRestore(123)&&playerPos[1]==13674);
 // #82594: two nearby presses at different heights each retain their own snapshot and restore to their own body.
 reset();
 for(float startY:{21792.f,21815.f,21772.f,21804.f}) {
  playerPos[1]=startY;g_pressSnap.player=123;g_pressSnap.t=9;g_pressSnap.groundY=startY;bodyOk=false;
  FormFollowGroundBegin(123);check(g_followGround.y==startY);
  warpLift=15;sealPos[1]=startY+100;
  for(int frame=0;frame<3;++frame)check(FormFollow(123,456)&&playerPos[1]==startY);
  playerPos[1]=startY-200;g_fh4.owner=123;g_fh4.seal=456;g_fh4.root=1000;body(startY);Fh4Restore(123);
  check(playerPos[1]==startY&&!g_followGround.owner);
 }
 // human #130495: a form that steered (stick freed) blocks the stick again on restore; one that did not leaves it alone.
 reset();g_fh4.steer=true;g_fbLS=0;g_fbLSIni=1;Fh4Restore(123);check(g_fbLS==1&&!g_fh4.owner&&!g_fh4.steer);
 reset();g_fbLS=0;Fh4Restore(123);check(g_fbLS==0);g_fbLS=1;
 printf("FormFollow ground ceiling and actual restore: %d checks PASS (offline)\n",checks);
}
'''
out=root/'build/follow-ground-test';out.mkdir(parents=True,exist_ok=True);unit=out/'ground.cpp';unit.write_text(pre+helper+mid+body+follow+restore+post,encoding='utf-8')
setup=Path('tools/msvc/setup_x64.bat');exe=out/'ground.exe'
cmd=f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /W4 /Fo"{out / "ground.obj"}" /Fe"{exe}" "{unit}"'
r=subprocess.run('cmd /s /c "'+cmd+'"',capture_output=True,text=True);print(r.stdout,end='');print(r.stderr,end='');r.check_returncode()
subprocess.run([str(exe)],check=True,timeout=30)
