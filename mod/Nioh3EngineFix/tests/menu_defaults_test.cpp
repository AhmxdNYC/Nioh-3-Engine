#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
int main() {
 using namespace menu;
 for(int i=0;i<kConfigN;++i)g_configValues.values[(size_t)i]={kConfigSettings[i].initial,false};
 auto cfg=[](const char* section,const char* key){for(int i=0;i<kConfigN;++i)if(!strcmp(kConfigSettings[i].section,section)&&!strcmp(kConfigSettings[i].key,key))return i;return -1;};
 // Shipped values override obsolete catalog hints, including auto values.
 CHECK(!strcmp(DefaultConfigText(cfg("Patches","E1")),"1"));
 CHECK(!strcmp(DefaultConfigText(cfg("Menu","FrameGenToggle")),"0"));
 // GpuOpt Barriers: the menu default is the shipped ini value. #180459 meant to ship 0 (f8204e2b) but the ini still ships 2;
 // that open decision is listed in tools/fastrel/quarantine.json and test_catalog PENDING_DEFAULTS, not hidden here.
 CHECK(!strcmp(DefaultConfigText(cfg("GpuOpt","Barriers")),shipped_defaults::Get("GpuOpt","Barriers","?")));
 // Every page with resettable controls exposes exactly one reset; navigation/action pages expose none.
 int rows[kMenuRowCap];
 for(int layout=0;layout<2;++layout){g_cfg.layout=layout;
  for(int page=0;page<pCount;++page){g_pages.page=page;const int n=PageRows(rows,false);int resets=0;bool settings=false;
   for(int j=3;j<n;++j){settings|=ResettableRow(rows[j]);resets+=rows[j]==kResetPageRow||rows[j]==kVrsRowFirst+vrsmenu::kRowReset;}
   CHECK(resets<2);if(settings&&page!=pRoot)CHECK(resets==1);
  }
 }
 // A page reset applies its live overlay and persisted values without touching other pages.
 g_cfg.layout=0;g_pages.page=pOvController;
 const int pad=cfg("Menu","ControllerDisplay"),input=cfg("Menu","InputDisplay");CHECK(pad>=0&&input>=0);
 g_configValues.values[(size_t)pad]={"1",false};g_configValues.values[(size_t)input]={"1",false};
 Change(kResetPageRow,1);CHECK(!g_configValues.values[(size_t)pad].changed);
 Change(kResetPageRow,0);CHECK(g_configValues.values[(size_t)pad].changed&&g_configValues.values[(size_t)pad].text==DefaultConfigText(pad));
 CHECK(!g_configValues.values[(size_t)input].changed&&g_configValues.values[(size_t)input].text=="1");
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
