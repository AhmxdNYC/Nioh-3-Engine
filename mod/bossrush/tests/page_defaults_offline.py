"""Actual BR page-reset dispatch, scoped values and shipped-INI defaults; no game."""
from pathlib import Path
import subprocess, os, re
root=Path(__file__).resolve().parents[1]
repo=root.parents[1]
code=r'''#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <tuple>
#include <cassert>
#include "practice/practice_stats.h"
#include "boss_vitals/boss_vitals.h"
#include <cstddef>
#include "n3engine/src/core_api.h"
#include "common/fight_options.h"
int fightResets=0;bool fightOk=true;bool FightReset(){++fightResets;return fightOk;}
constexpr int uSettingFirst=5,kConfigGroupN=6,uPlayer=909,uFightOpts=908,uBossVitals=930,uBoss=940,uMoves=901,uMoveCat=915,uSoulTune=950,uScOverlay=951,uStyle=960,uPlayerStats=961,uBossKi=962,uSoulCores=963,uWeapons=970,uRematch=902,uGate=900,uPracticeHub=906,uTools=905,uActions=2;
// Dojo staged start (#89329): Actions page resets Full climb/Final wave only for a row with staged waves.
int g_uiBoss=4,stagedAsk=-1;bool staged=false;volatile int g_stagedFinal=0;void StagedFinalSet(int v){g_stagedFinal=v;}constexpr int kItPageDefaults=-69;
bool RowStaged(int row,uint16_t*,uint16_t*,uint32_t*){stagedAsk=row;return staged;}
struct {int page=0;} g_uiPages;char g_msg[512];int g_bvSlot=2,g_bossSlot=3,g_moveCat=1;
namespace setting_ui {enum class Kind {Choice,Number,Manual};}
struct Def {const char* section;const char* key;int group;setting_ui::Kind kind;const char* initial;};
// B8: a live row (ShowAll), an ini-only row, a startup row (BossLog) and a removed on/off switch ([General] Enabled)
Def kConfigSettings[]={{"Rematch","ShowAll",0,setting_ui::Kind::Choice,"1"},{"Rematch","Catalog",0,setting_ui::Kind::Manual,"ship-path"},
                       {"Debug","BossLog",1,setting_ui::Kind::Choice,"0"},{"General","Enabled",1,setting_ui::Kind::Choice,"1"},
                       {"Rematch","KeepGearInArenas",2,setting_ui::Kind::Choice,"1"}};  // the Trips tool's own key
const char* const kConfigOwner[]={"","","","","Trips"};
constexpr int kConfigN=5;
struct Value {std::string text;bool changed=false;};struct {Value values[5];}g_configValues;
int keepGear=-1,keepSets=0;int BrTripsKeepGear(){return keepGear;}bool BrTripsKeepGearSet(int on){++keepSets;keepGear=on;return true;}
#include "bossrush/one/menu/owned_rows.h"
#include "bossrush/one/menu/menu_rules_calc.h"
int applied=0;bool ApplyLiveSetting(int i){if(brmenu::LiveOf(kConfigSettings[i].section,kConfigSettings[i].key)<0)return false;++applied;return true;}
int saves=0;void SaveUiSettings(){++saves;}
std::vector<std::tuple<int,int,int,int>> calls;
bool available=true,failStat=false;int mode=2,g_stSec=7;bool waves=false;uint32_t activeChr=123;
int stats[PS_N],vitals[4];
bool PstAvailable(){return available;}int PstSet(int id,int val){calls.emplace_back(1,id,val,1);stats[id]=val;return failStat?-1:val;}
bool BvAvailable(){return available;}int BvSet(int slot,int id,int val){calls.emplace_back(2,slot,id,val);vitals[id]=val;return val;}
uint32_t SlotChr(int){return activeChr;}uint32_t MoveBoss(){return activeChr;}int GateMode(){return mode;}
bool BossFightItemsAvailable(){return available;}bool WavesGateNow(){return waves;}int SpawnedCount(){return activeChr?1:0;}
int PfzCall(int v){calls.emplace_back(13,v,0,0);return v;}
int timerSet(int ms,int idle){calls.emplace_back(14,ms,idle,0);return 0;}
void BossGone(){strcpy_s(g_msg,"gone");}
int playerSet(int v,int persist){calls.emplace_back(3,v,persist,0);return v;}
void deathSet(int a,int b,int c,int p){calls.emplace_back(4,a,b,c);assert(p==1);}
void nofinSet(int v,int p){calls.emplace_back(5,v,p,0);}
int tuneSet(int id,int v,int p){calls.emplace_back(6,id,v,p);return v;}
int lastSet(uint32_t chr,int v){calls.emplace_back(7,(int)chr,v,0);return -1;}
int stanceSet(int slot,int idle){calls.emplace_back(8,slot,idle,0);return 1;}
int aggroSet(int slot,int on){calls.emplace_back(9,slot,on,0);return on;}
int gapSet(uint32_t chr,int ms,int p){calls.emplace_back(10,(int)chr,ms,p);return ms;}
int allowSet(uint32_t chr,uint32_t id,int on,int p){calls.emplace_back(11,(int)chr,(int)id,on);assert(p==1);return 1;}
int repeatSet(uint32_t chr,uint32_t id,int on){calls.emplace_back(12,(int)chr,(int)id,on);return 1;}
void* TrainingExport(const char* s){
 if(!available)return nullptr;
 #define EXP(n,f) if(!strcmp(s,"Nioh3Training_" n))return reinterpret_cast<void*>(&f)
 EXP("SetPlayerCantDie",playerSet);EXP("SetDeathCfg",deathSet);EXP("SetNoFinisher",nofinSet);EXP("SetTuning",tuneSet);
 EXP("SetRepeatLast",lastSet);EXP("SetSlotStance",stanceSet);EXP("SetSlotAggro",aggroSet);EXP("SetRepeatGapChr",gapSet);
 EXP("PracticeFreeze",PfzCall);EXP("StanceTimer",timerSet);
 EXP("SetMoveAllowed",allowSet);EXP("SetMoveRepeat",repeatSet);
 return nullptr;
}
int styleSets=0;  // 2.0.28: no Style meter page here any more (Style Meter tab)
// S25: no soul core pages here any more (Nioh3SoulCores.dll draws its own tab and resets its own pages)
struct N3Move {uint32_t chr,id;int cat,allowed;bool repeat,sequence;};
N3Move kN3Moves[]={{123,10,1,0,true,false},{123,11,2,0,true,false},{999,12,1,0,true,false},{123,0,1,0,true,false},{123,13,1,1,false,true}};
constexpr int N3_MOVE_COUNT=5,kMcSeq=99;
bool N3MoveProtected(uint32_t id){return id==0;}int N3MoveCat(const N3Move* m){return m->cat;}
bool MoveRepeating(const N3Move& m){return m.repeat;}int MoveAllowed(const N3Move& m){return m.allowed;}
bool SeqHead(uint32_t chr,uint32_t id){for(auto&m:kN3Moves)if(m.chr==chr&&m.id==id)return m.sequence;return false;}
// B8: no ControllerFeaturesSaved / Save stubs: the Player page reset no longer touches EngineFix's controller setting (it would not compile)
#include "bossrush/one/menu/page_defaults_menu.h"
int checks=0;void check(bool b){++checks;if(!b){printf("FAIL %d\n",checks);exit(1);}}
bool has(int a,int b,int c,int d){for(auto&v:calls)if(v==std::make_tuple(a,b,c,d))return true;return false;}
void reset(int page){g_uiPages.page=page;calls.clear();available=true;failStat=false;activeChr=123;mode=2;waves=false;for(auto&v:stats)v=777;for(auto&v:vitals)v=777;}
int main(){
 // G-br (114526d38): Fight options / Boss Matches / the Return gate have no Training rows to reset any more: Training's tab owns them
 for(int page:{uFightOpts,uRematch,uGate})for(int m:{1,2}){reset(page);mode=m;check(!PageHasDefaults(page)&&!ResetPageDefaults()&&calls.empty());}
 check(!PageHasDefaults(uSoulTune)&&!PageHasDefaults(uScOverlay)&&!PageHasDefaults(uSoulCores));  // S25: Soul Cores tab
 // F-tr: the Training / Player pages (and their defaults) are Training's own tabs (training/menu/tr_pages.h): never Boss Rematch's
 for(int page:{uPlayer,uBossVitals,uBoss,uMoves,uMoveCat,uPlayerStats,uBossKi,uPracticeHub,uTools}){reset(page);check(!PageHasDefaults(page)&&!ResetPageDefaults()&&calls.empty());}
 // 2.0.28 (user): Style meter (960) and Extra weapon slots (970) are not Boss Rematch pages: their own tabs
 check(!PageHasDefaults(uStyle)&&!PageHasDefaults(uWeapons));
 for(int page=0;page<6;++page)check(PageHasDefaults(uSettingFirst+page));
 for(int page:{0,1,2,3,900,903,904,907})check(!PageHasDefaults(page));
 reset(0);check(!ResetPageDefaults()&&calls.empty());
 reset(fightopt::kPage);check(PageHasDefaults(fightopt::kPage)&&ResetPageDefaults()&&fightResets==1&&calls.empty());fightOk=false;check(!ResetPageDefaults()&&strstr(g_msg,"Training"));
 reset(uSoulCores);check(!ResetPageDefaults()&&calls.empty());
 reset(uStyle);check(!ResetPageDefaults()&&calls.empty()&&styleSets==0);
 reset(uSoulTune);check(!ResetPageDefaults()&&calls.empty());
 reset(uScOverlay);check(!ResetPageDefaults()&&calls.empty());
 reset(uWeapons);check(!ResetPageDefaults()&&calls.empty());
 reset(uGate);waves=true;check(!PageHasDefaults(uGate)&&!ResetPageDefaults()&&calls.empty());
 reset(uActions);staged=true;g_stagedFinal=1;check(PageHasDefaults(uActions)&&stagedAsk==g_uiBoss&&ResetPageDefaults()&&g_stagedFinal==0&&calls.empty());
 reset(uActions);staged=false;g_stagedFinal=1;check(!PageHasDefaults(uActions)&&!ResetPageDefaults()&&g_stagedFinal==1);
 reset(uSettingFirst);for(auto&v:g_configValues.values)v={"custom",false};check(ResetPageDefaults()&&saves==1);
 check(g_configValues.values[0].text=="1"&&g_configValues.values[0].changed);check(g_configValues.values[1].text=="custom"&&!g_configValues.values[1].changed);check(g_configValues.values[2].text=="custom"&&!g_configValues.values[2].changed);
 check(applied==1&&strstr(g_msg,"applied")&&!strstr(g_msg,"restart"));  // B8: the live row took effect at once, nothing to restart
 reset(uSettingFirst+1);for(auto&v:g_configValues.values)v={"custom",false};check(ResetPageDefaults()&&saves==2);
 check(g_configValues.values[2].text=="0"&&g_configValues.values[2].changed&&applied==1&&strstr(g_msg,"restart"));
 check(g_configValues.values[3].text=="custom"&&!g_configValues.values[3].changed);  // B8: the removed [General] Enabled is never reset (never written)
 // the Trips tool's key: its value comes from and goes to the tool; this mod's save never sees it ("changed" stays false)
 Value& kg=g_configValues.values[4];
 keepGear=0;OwnedRead();check(OwnedRow(4)&&!OwnedRow(0)&&OwnedListed(4)&&kg.text=="0"&&!kg.changed);
 check(OwnedSet(4,"1")&&keepGear==1&&kg.text=="1"&&!kg.changed);check(!OwnedSet(4,"1")&&keepSets==1);
 keepGear=0;OwnedRead();reset(uSettingFirst+2);check(ResetPageDefaults()&&keepGear==1&&kg.text=="1"&&!kg.changed&&strstr(g_msg,"restart"));
 keepGear=-1;keepSets=0;OwnedRead();check(!OwnedListed(4)&&!OwnedSet(4,"0")&&keepSets==0&&kg.text=="1");  // no tool / an older one: no row, nothing written
 printf("BR page defaults dispatch: %d checks PASS\n",checks);
}
'''
out=root/'build/page-defaults-test';out.mkdir(parents=True,exist_ok=True)
unit=out/'test.cpp';unit.write_text(code)
setup=Path(os.environ.get('N3_MSVC_SETUP','tools/msvc/setup_x64.bat'));exe=out/'test.exe'
cmd=f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /W4 /I"{root.parent}" /Fo"{out / "test.obj"}" /Fe"{exe}" "{unit}"'
r=subprocess.run('cmd /s /c "'+cmd+'"',capture_output=True,text=True);print(r.stdout+r.stderr);r.check_returncode()
subprocess.run([str(exe)],check=True,timeout=30)
# Lock reset constants to shipped files, so updating shipping values requires updating reset behavior.
def ini_values(path):
 section='';out={}
 for line in path.read_text().splitlines():
  line=line.strip()
  if line.startswith('['):section=line[1:-1]
  elif '=' in line and not line.startswith(';'):
   key,val=line.split('=',1);out[(section,key.strip())]=val.strip()
 return out
tr=ini_values(repo/'mod/Nioh3Training/Nioh3Training.ini')
for key,value in {'PlayerCantDie':'0','BossLoot':'0','DeathBlowRequired':'1','CutsceneOnKill':'0','KiBreakNoFinisher':'0','FinisherKillTimeoutMs':'6000','KiBreakHp0WindowMs':'1000'}.items():
 assert tr['Summon',key]==value,(key,tr['Summon',key],value)
assert tr['Training','RepeatGapMs']=='1000' and tr['Training','BossAggro']=='0'
print('9 shipped defaults cross-checks PASS')

# S25: the soul-core shipped-default cross-checks moved with the code: mod/soulcores/tests/sc_shipped_defaults_offline.py
