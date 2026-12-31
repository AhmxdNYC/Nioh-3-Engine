#define main original_menu_harness_main
#include "menu_harness.cpp"
#include "../src/menu_shipped_defaults.h"
#undef main
int main() {
 using namespace menu;
 for(int i=0;i<places::kRowN;++i)if(const int id=places::IdForIdx(i);places::OwnedBy(id,"Menu"))places::Own(id)={places::DefOf(id)->initial,false};
 CHECK(host_fixture::Core()&&EngineFixRowsUp());
 // Shipped values override obsolete catalog hints, including auto values: a reset of an Engine Fix setting, by its section's row
 auto toShipped=[](const char* section,const char* key,const char* other,const char* want){
  const int id=places::Row(section,key),row=places::Shown(id);
  CHECK(places::OwnedBy(id,"EngineFix")&&secs::Resettable(row));
  CHECK(secs::SetValue(row,other)&&places::Raw(id)==other);
  CHECK(secs::Reset(row)&&places::Raw(id)==want);return 0;};
 if(toShipped("Patches","E1","1","0"))return 1;
 if(toShipped("Menu","FrameGenToggle","1","0"))return 1;
 // GpuOpt Barriers: the menu default is the shipped ini value. #180459 meant to ship 0 (f8204e2b) but the ini still ships 2;
 // that open decision is listed in tools/fastrel/quarantine.json and test_catalog PENDING_DEFAULTS, not hidden here.
 {const char* want=shipped_defaults::Get("GpuOpt","Barriers","?");CHECK(strcmp(want,"?"));if(toShipped("GpuOpt","Barriers",strcmp(want,"1")?"1":"0",want))return 1;}
 // Every page with resettable controls exposes exactly one reset; navigation/action pages expose none.
 int rows[kMenuRowCap];
 for(int layout=0;layout<2;++layout){g_cfg.layout=layout;
  for(int page=0;page<pCount;++page){g_pages.page=page;const int n=PageRows(rows,false);int resets=0;bool settings=false;
   for(int j=3;j<n;++j){settings|=ResettableRow(rows[j]);resets+=rows[j]==kResetPageRow;}
   CHECK(resets<2);if(settings&&page!=pRoot)CHECK(resets==1);
  }
 }
 // A page reset applies its live overlay and persisted values without touching other pages.
 g_cfg.layout=0;g_pages.page=pOvController;
 const int pad=places::Row("Menu","ControllerDisplay"),input=places::Row("Menu","InputDisplay");CHECK(places::OwnedBy(pad,"Menu")&&places::OwnedBy(input,"Menu"));
 places::Own(pad)={"1",false};places::Own(input)={"1",false};
 Change(kResetPageRow,1);CHECK(!places::Own(pad).changed);
 Change(kResetPageRow,0);CHECK(places::Own(pad).changed&&places::Own(pad).text==shipped_defaults::Get("Menu","ControllerDisplay","?"));
 CHECK(!places::Own(input).changed&&places::Own(input).text=="1");
 // The same button on a page of Engine Fix's rows: its section resets them, and no row of another page
 {g_pages.page=pAdvanced;const int game=places::Row("General","HoldKeyGap"),other=places::Row("Patches","VRR");const std::string was=places::Raw(game);
  CHECK(was==shipped_defaults::Get("General","HoldKeyGap","?"));
  CHECK(secs::SetValue(places::Shown(game),was=="0"?"1":"0")&&secs::SetValue(places::Shown(other),"0")&&places::Raw(game)!=was);
  Change(kResetPageRow,0);CHECK(places::Raw(game)==was&&places::Raw(other)=="0");
  CHECK(secs::Reset(places::Shown(other)));}
 g_pages.page=pOvFps;osd::Overlay().fpsCounter=1;Change(kResetPageRow,0);
 CHECK(osd::Overlay().fpsCounter==atoi(shipped_defaults::Get("Overlay","FpsCounter","0")));
 // 2.0.28: no sky / Training rows in EngineFix any more (the Weather and Training mods own them)
 // batch B: the Frame Meter page (and its reset) is the Frame Meter mod's own (page.FrameMeter); EngineFix has none
 // Training / Player: provider-only tabs now (page.Training / page.Training.Player, F-tr); Boss Rematch's OpenPlayer / ResumePlayer
 // bridge route is gone, so the old bridge checks here are retired. menu_tabbar_test drives the Training providers.
 // Optional genuine EngineFix render dump for offline visual review (not game evidence).
 char* dump=nullptr;size_t len=0;if(!_dupenv_s(&dump,&len,"N3_MENU_DEFAULTS_DUMP")&&dump){
  g_rematchPage=false;g_rematchAwait=false;g_pages.Reset();EnterPage(pDisplay);g_sel=kResetPageRow;
  osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnRects.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextScale.clear();const float scale=DrawImpl(1920,1080);
  FILE* f=nullptr;if(!fopen_s(&f,dump,"w")&&f){fprintf(f,"S %g %d %d\n",scale,osd::kGlyphW,osd::kGlyphH);
   for(const auto& r:osd::drawnRects)fprintf(f,"R %g %g %g %g %08X\n",r.x,r.y,r.w,r.h,r.color);
   for(size_t i=0;i<osd::drawnTexts.size();++i)fprintf(f,"T %g %g %g %08X %s\n",osd::drawnTextX[i],osd::drawnTextY[i],osd::drawnTextScale[i],osd::drawnTextColor[i],osd::drawnTexts[i].c_str());fclose(f);}
 }free(dump);
 puts("PASS: page-scoped shipped defaults, all pages, persistence, live values, unrelated settings retained");
}
