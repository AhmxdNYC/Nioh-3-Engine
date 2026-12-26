"""Training's field teleport brings the camera: the real FieldArriveTick (training/training_field.h) and common/put_camera.h on a made-up game."""
import subprocess, sys, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
s=(root/'training'/'training_field.h').read_text(encoding='utf-8')
a=s.index('static struct { volatile LONG armed;');b=s.index('// user #14309',a)
field=s[a:b].replace('#include "../common/stage_cells.h"','//')
putcam=(root/'common'/'put_camera.h').read_text(encoding='utf-8').replace('#pragma once','').replace('#include "player_put.h"','').replace('#include "scene_read.h"','')
hold=(root/'training'/'field_hold.h').read_text(encoding='utf-8').replace('#pragma once','')
pre=r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
typedef unsigned long DWORD; typedef long LONG;
#define Log(...) ((void)0)
#define StageLog(x) ((void)0)
static LONG InterlockedExchange(volatile LONG*p,LONG v){LONG o=*p;*p=v;return o;}
static volatile LONG g_field_hold; static DWORD tick=1000; static DWORD GetTickCount(void){return tick;}
static uint8_t state[5]; static const uint8_t* GameState(void){return state;} static int PlayerChar(void){return 1;}
static float pos[3]; static int PlayerPos(float o[4]){memcpy(o,pos,12);o[3]=0;return 1;}
static int Warp(float x,float y,float z,float yaw,int full){(void)yaw;(void)full;pos[0]=x;pos[1]=y;pos[2]=z;return 1;}
static uint32_t cellNow=5; static int star,summons; static uint32_t MainCellId(void){return cellNow;} static int CellStarOf(uint32_t c){(void)c;return star;}
static uint8_t res[0x300]; static uint64_t ResEntry(uint32_t c){(void)c;res[0x2c8]=1;return (uint64_t)(uintptr_t)res;} static void ResRequest(uint32_t c){(void)c;} static void PoolAdd(uint32_t c){(void)c;}
static int g_sp_slot_next; static int SlotFree(void){return 0;} static int SummonStart(const char*t,float d){(void)t;(void)d;++summons;return 1;}
// the camera: the old one follows at 50 units a tick, a reset builds a new one behind him in the next tick
#define EXCEPTION_EXECUTE_HANDLER 1
#define __try if(1)
#define __except(x) else
static uintptr_t B; static uint8_t camMgr[0x80]; static int resets,camNew,scene; static uint64_t camAt;
static uint32_t Grva(uint32_t r){return r;}
static int GrRd64(uint32_t r,uint64_t*o){assert(r==0x4751490);*o=camAt;return 1;}
#define N3_PLAYER_PUT_H
static int N3CameraReset(void){++resets;camNew=1;return 1;}
static int N3EventSceneCheck(void){return 1;} static int N3EventScene(void){return scene;}
#define EYE ((float*)(camMgr+0x40))
static void CamFrame(void){float d[3]={pos[0]-580-EYE[0],pos[1]+250-EYE[1],pos[2]-EYE[2]},l=sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
 if(camNew||l<=50){EYE[0]=pos[0]-580;EYE[1]=pos[1]+250;EYE[2]=pos[2];camNew=0;}else for(int i=0;i<3;++i)EYE[i]+=d[i]/l*50;}
static void CamAt(void){camAt=(uint64_t)(uintptr_t)camMgr;camNew=1;CamFrame();resets=scene=0;}
"""
main=r"""
static void Go(float x){memset((void*)&g_fa,0,sizeof g_fa);memset(&g_pc,0,sizeof g_pc);g_fa.x=x;g_fa.chr=9;g_fa.armed=1;cellNow=5;star=0;CamAt();FieldArriveTick();}
static void Frames(int n){for(int i=0;i<n;++i){CamFrame();tick+=16;PcTick();FieldArriveTick();}}
int main(void){
 Go(100000);assert(pos[0]==100000&&resets==1&&PcBusy());Frames(1);assert(PcFar()<PC_NEAR&&!PcBusy()&&resets==1);  // 1000 m away: with him in the next frame, and the hold does not ask again
 cellNow=6;star=1;Frames(40);assert(summons==1&&!g_fa.on&&resets==1);
 Go(0);cellNow=5;Frames(10);assert(resets==1);Frames(1400);assert(!g_fa.on);  // no ground in 20 s: home, 1000 m again
 pos[0]=0;Go(100000);Frames(1400);assert(!g_fa.on&&pos[0]==0&&resets==2&&PcFar()<PC_NEAR);
 pos[0]=0;Go(2000);assert(pos[0]==2000&&!resets&&!PcBusy());  // 20 m: the camera stays as it is
 pos[0]=0;Go(-1);memset((void*)&g_fa,0,sizeof g_fa);CamAt();scene=1;g_fa.x=100000;g_fa.armed=1;FieldArriveTick();Frames(60);assert(!resets&&PcBusy());scene=0;Frames(40);assert(resets==1&&!PcBusy());  // an event scene is waited for
 puts("PASS field_camera_test");return 0;
}
"""
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    p=Path(d);(p/'f.c').write_text(pre+putcam+hold+field+main,encoding='utf-8')
    subprocess.run([sys.executable,'-m','ziglang','cc','-O1','-UNDEBUG',str(p/'f.c'),'-o',str(p/'f.exe')],check=True)
    subprocess.run([str(p/'f.exe')],check=True)
