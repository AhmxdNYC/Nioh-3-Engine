"""Actual BR page-reset dispatch, scoped values and shipped-INI defaults; no game."""
from pathlib import Path
import subprocess, os, re
root=Path(__file__).resolve().parents[1]
repo=root.parents[1]
code=r'''#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
constexpr int uSettingFirst=5,kConfigGroupN=6,uActions=7000,uRematch=902,uGate=900,uPlayer=909,uSoulCores=963;
// Dojo staged start (#89329): the Actions page has its one setting only for a row with staged waves.
int g_uiBoss=4,stagedAsk=-1;bool staged=false;int g_stagedFinal=0;void StagedFinalSet(int v){g_stagedFinal=v;}int StagedFinal(){return g_stagedFinal;}
bool RowStaged(int row,uint16_t*,uint16_t*,uint32_t*){stagedAsk=row;return staged;}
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
wchar_t g_ini[MAX_PATH];const wchar_t* IniPath(){return g_ini;}
#include "bossrush/one/menu/owned_rows.h"
#include "bossrush/one/menu/menu_rules_calc.h"
int applied=0;bool ApplyLiveSetting(int i){if(brmenu::LiveOf(kConfigSettings[i].section,kConfigSettings[i].key)<0)return false;++applied;return true;}
int saves=0;void SaveUiSettings(){++saves;}
#include "bossrush/one/menu/page_defaults_menu.h"
int checks=0;void check(bool b){++checks;if(!b){printf("FAIL %d\n",checks);exit(1);}}
void custom(){for(auto&v:g_configValues.values)v={"custom",false};}
int num(const wchar_t* s,const wchar_t* k){return GetPrivateProfileIntW(s,k,-1,g_ini);}
int main(){
 // the settings pages, one by one; nothing else: no travel, fight or gate page, no page of another mod
 for(int page=0;page<6;++page)check(OnePageDiffer(uSettingFirst+page)>=0);
 for(int page:{1,2,3,uRematch,uGate,uPlayer,uSoulCores,uSettingFirst+6})check(OnePageDiffer(page)==-1);
 staged=true;g_stagedFinal=1;check(OnePageDiffer(uActions)==1&&stagedAsk==g_uiBoss&&!OnePageReset(uActions)&&g_stagedFinal==0&&OnePageDiffer(uActions)==0);
 staged=false;check(OnePageDiffer(uActions)==-1);
 custom();check(OnePageDiffer(uSettingFirst)==1&&!OnePageReset(uSettingFirst)&&saves==1);
 check(g_configValues.values[0].text=="1"&&g_configValues.values[0].changed);check(g_configValues.values[1].text=="custom"&&!g_configValues.values[1].changed);check(g_configValues.values[2].text=="custom"&&!g_configValues.values[2].changed);
 check(applied==1&&OnePageDiffer(uSettingFirst)==0);  // B8: the live row took effect at once
 custom();check(OnePageDiffer(uSettingFirst+1)==1&&!OnePageReset(uSettingFirst+1)&&saves==2);
 check(g_configValues.values[2].text=="0"&&g_configValues.values[2].changed&&applied==1);
 check(g_configValues.values[3].text=="custom"&&!g_configValues.values[3].changed);  // B8: the removed [General] Enabled is never reset (never written)
 // the Trips tool's key: its value comes from and goes to the tool; this mod's save never sees it ("changed" stays false)
 Value& kg=g_configValues.values[4];
 keepGear=0;OwnedRead();check(OwnedRow(4)&&!OwnedRow(0)&&OwnedListed(4)&&kg.text=="0"&&!kg.changed);
 check(OwnedSet(4,"1")&&keepGear==1&&kg.text=="1"&&!kg.changed);check(!OwnedSet(4,"1")&&keepSets==1);
 keepGear=0;OwnedRead();check(OnePageDiffer(uSettingFirst+2)==1&&!OnePageReset(uSettingFirst+2)&&keepGear==1&&kg.text=="1"&&!kg.changed);
 keepGear=-1;keepSets=0;OwnedRead();check(!OwnedListed(4)&&!OwnedSet(4,"0")&&keepSets==0&&kg.text=="1");  // no tool / an older one: no row, nothing written
 // the whole mod: from and to the ini, on any thread; the open page's own values are not touched, nor are other keys, the removed switch and the Trips tool's key
 GetTempPathW(MAX_PATH,g_ini);wcscat_s(g_ini,(L"br_defaults_"+std::to_wstring(GetCurrentProcessId())+L".ini").c_str());
 check(OnePageDiffer(0)==0);  // no file = all shipped
 for(auto k:{L"ShowAll",L"KeepGearInArenas",L"Catalog"})WritePrivateProfileStringW(L"Rematch",k,L"0",g_ini);
 WritePrivateProfileStringW(L"Debug",L"BossLog",L"1",g_ini);WritePrivateProfileStringW(L"General",L"Enabled",L"0",g_ini);
 custom();saves=0;check(OnePageDiffer(0)==2&&!OnePageReset(0)&&OnePageDiffer(0)==0&&!saves&&g_configValues.values[0].text=="custom");
 check(num(L"Rematch",L"ShowAll")==1&&num(L"Debug",L"BossLog")==0&&num(L"Rematch",L"KeepGearInArenas")==0&&num(L"Rematch",L"Catalog")==0&&num(L"General",L"Enabled")==0);
 DeleteFileW(g_ini);
 printf("BR page defaults: %d checks PASS\n",checks);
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
