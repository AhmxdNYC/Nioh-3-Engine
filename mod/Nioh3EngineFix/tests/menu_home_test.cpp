#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
int main() {
 using namespace menu;
 // both packs on, as in a default install (pack off = its tab gone, menu/actions.h QolPackOn / HudPackOn)
 for(int i=0;i<kConfigN;++i)if(!strcmp(kConfigSettings[i].key,"GameMenuRepeat")||!strcmp(kConfigSettings[i].key,"InputDisplay"))g_configValues.values[(size_t)i].text="1";
 g_disabled=0;g_rematchSession=0;g_open=false;g_cfg.layout=0;g_cfg.holdMask=XINPUT_GAMEPAD_START;g_cfg.gesture=1;g_cfg.tapGapMs=300;g_cfg.tapWindowMs=900;
 for(auto& p:g_pad)p={};g_toggleReq=0;g_lastPresent=Now();
 auto feed=[](WORD buttons){XINPUT_STATE st{};st.Gamepad.wButtons=buttons;g_lastPresent=Now();PadFeed(0,&st,false);return st.Gamepad.wButtons;};
 for(int tap=0;tap<3;++tap){feed(XINPUT_GAMEPAD_START);feed(0);}
 CHECK(g_toggleReq==1); // closed-menu triple tap still requests opening
 g_toggleReq=0;Open("home test");EnterPage(pDisplay);EnterPage(pOvInput);
 // #44181: Start no longer returns to the first page; View / Create does
 CHECK(feed(XINPUT_GAMEPAD_START)==0);CHECK(!(g_pressed & N_HOME));feed(0);
 CHECK(!TryPadHome((uint32_t)InterlockedExchange(&g_pressed,0)));CHECK(g_pages.page==pOvInput);
 CHECK(feed(XINPUT_GAMEPAD_BACK)==0);CHECK(g_pressed & N_HOME);
 CHECK(TryPadHome((uint32_t)InterlockedExchange(&g_pressed,0)));
 CHECK(g_open && g_pages.page==pModsList);feed(0);
 for(int tap=0;tap<3;++tap){feed(XINPUT_GAMEPAD_START);feed(0);}
 CHECK(!g_toggleReq && g_pad[0].nTaps==0); // repeated Start never toggles closed
 g_pressed=0;g_rematchPage=true;g_rematchAwait=true;g_rematchView.flags=rmb::Editing;
 CHECK(TryPadHome(N_HOME));CHECK(g_open && !g_rematchPage && !g_rematchAwait && g_pages.page==pModsList);
 feed(0);CHECK(feed(XINPUT_GAMEPAD_Y)==0);CHECK(g_pressed & N_CLOSE);
 CHECK(TryPadClose((uint32_t)InterlockedExchange(&g_pressed,0),Now()));CHECK(!g_open);
 CHECK(!TryPadHome(N_HOME));
 g_cfg.gesture=0;Open("hold-mode home");EnterPage(pDisplay);
 feed(0);feed(XINPUT_GAMEPAD_BACK);CHECK(TryPadHome((uint32_t)InterlockedExchange(&g_pressed,0)));
 CHECK(g_open && g_pages.page==pModsList && !g_toggleReq && !g_pad[0].holdStart);
 feed(0);Close("hold-mode home");
 // #44232: bumpers are pack tabs, triggers are sub-tabs (pad); keyboard PgUp/PgDn keep jumping rows, [ / ] switch sub-tabs
 CHECK(PadNav(XINPUT_GAMEPAD_LEFT_SHOULDER)==N_TAB_PREV && PadNav(XINPUT_GAMEPAD_RIGHT_SHOULDER)==N_TAB_NEXT);
 CHECK(PadNav(B_LT)==N_SUB_PREV && PadNav(B_RT)==N_SUB_NEXT);
 CHECK(PadNav(XINPUT_GAMEPAD_START)==0 && PadNav(XINPUT_GAMEPAD_BACK)==N_HOME);
 CHECK(KeyNav(K_PAGEUP|K_PAGEDOWN)==(N_PAGEUP|N_PAGEDOWN));
 CHECK(KeyNav(K_SUB_PREV|K_SUB_NEXT)==(N_SUB_PREV|N_SUB_NEXT));
 CHECK(KeyNav(K_TAB_PREV|K_TAB_NEXT|K_HOME)==(N_TAB_PREV|N_TAB_NEXT|N_HOME));
 g_cfg.layout=0;g_rematchSession=0;g_rematchPage=false;g_rematchAwait=false;g_rematchView.flags=0;
 SavesTab(true);Open("tabs");CHECK(g_pages.page==pModsList);
 PackTab packs[kMaxPacks];const int np=BuildPackTabs(packs,kMaxPacks);
 CHECK(np==8 && packs[0].label=="Mods" && packs[1].label=="Menu" && packs[2].label=="Optimize" && packs[3].label=="Report/Notes" && packs[4].label=="Hotkeys" && packs[5].label=="QoL & Visuals" && packs[6].label=="HUD & Meters" && packs[7].label=="Saves");  // the Outfits tab comes with its own mod (menu_tabbar_test)
 CHECK(packs[3].subCount==2 && packs[3].subs[0]==kReportTabRow && packs[3].subs[1]==kPatchNotesRow);  // Report + Patch Notes merged
 SavesTab(false);{PackTab p2[kMaxPacks];CHECK(BuildPackTabs(p2,kMaxPacks)==7);}  // #79548: Saves leaves the strip while save actions are locked
 SavesTab(true);
 CHECK(CurrentTab()==kModsTabRow);
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pMenuLayout);  // Mods -RB-> Menu
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSettings);  // Menu -RB-> Optimize
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSCpu);  // Presets -RT-> CPU
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pReportTab);  // Optimize -RB-> Report
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pPatchNotes);  // Report -RT-> Patch Notes
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pHotkeys);  // Report -RB-> Hotkeys
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pOvHud && g_pages.depth==1);  // Hotkeys -RB-> QoL & Visuals (no CamKi / Color Filters here: their own pages, menu_tabbar_test)
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pQolGeneral && g_pages.depth==1);  // Game HUD -RT-> QoL
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pOvController && g_pages.depth==1);  // QoL & Visuals -RB-> HUD & Meters (no Outfits / Frame Meter mod here)
 g_pressed=N_TAB_PREV;OnPresentImpl();CHECK(g_pages.page==pQolGeneral && g_pages.depth==1);  // HUD & Meters -LB-> remembers QoL in QoL & Visuals!
 g_pressed=N_TAB_PREV|N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pQolGeneral); // both bumpers at once: nothing
 g_pressed=N_TAB_PREV;OnPresentImpl();CHECK(g_pages.page==pHotkeys);  // QoL & Visuals -LB-> Hotkeys!
 g_pressed=N_TAB_PREV;OnPresentImpl();CHECK(g_pages.page==pPatchNotes);  // Hotkeys -LB-> remembers Patch Notes in Report!
 g_pressed=N_TAB_PREV;OnPresentImpl();CHECK(g_pages.page==pSCpu);  // Report -LB-> remembers CPU in Optimize!
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_pages.page==pSettings);  // CPU -LT-> Presets
 CHECK(BuildPackTabs(packs,kMaxPacks)==8 && g_pages.page==pSettings);  // listing packs leaves the current page alone
 // Trigger hysteresis while open: light rest (80) ignored, firm pull (120) fires once, jitter (60->140) never double-fires, release (<40) rearms
 {auto feedTrig=[](BYTE lt,BYTE rt){XINPUT_STATE st{};st.Gamepad.bLeftTrigger=lt;st.Gamepad.bRightTrigger=rt;g_lastPresent=Now();PadFeed(0,&st,false);};
  g_pressed=0;feedTrig(0,0);
  feedTrig(0,80);CHECK(!(g_pressed & N_SUB_NEXT));
  feedTrig(0,120);CHECK((g_pressed & N_SUB_NEXT)!=0);g_pressed=0;
  feedTrig(0,60);CHECK(!(g_pressed & N_SUB_NEXT));
  feedTrig(0,140);CHECK(!(g_pressed & N_SUB_NEXT));
  feedTrig(0,20);CHECK(!(g_pressed & N_SUB_NEXT));
  feedTrig(0,120);CHECK((g_pressed & N_SUB_NEXT)!=0);g_pressed=0;
  feedTrig(0,0);}
 g_pages.Reset();g_rematchPage=true;g_hostTab=kSavesTabRow;CHECK(CurrentTab()==kSavesTabRow);g_rematchPage=false;
 g_pages.Reset();g_rematchPage=true;g_hostTab=kPracticeRow;CHECK(CurrentTab()==kPracticeRow);g_rematchPage=false;
 // GH #333 AiClock120 + [Debug] AssetLog rows are reachable in both layouts
 {auto cfg=[](const char* sec,const char* key){for(int i=0;i<kConfigN;++i)if(!strcmp(kConfigSettings[i].section,sec)&&!strcmp(kConfigSettings[i].key,key))return i;return -1;};
  auto at=[](int page,int id){const int sp=g_pages.page;g_pages.page=page;int rows[kMenuRowCap];const int n=PageRows(rows,false);g_pages.page=sp;
   for(int i=0;i<n;++i)if(rows[i]==id)return i;return -1;};
  const int ai=cfg("General","AiStepReal"),ap=cfg("General","AiApproachReal"),ac=cfg("General","AiClock120"),al=cfg("Debug","AssetLog");
  CHECK(ai>=0&&ap>=0&&ac>=0&&al>=0&&!strcmp(kConfigSettings[ac].initial,"0")&&!strcmp(kConfigSettings[al].initial,"0"));
  CHECK(!strcmp(kConfigSettings[al].choices,"0|1|2")&&!strcmp(kConfigOwner[al],"Diagnostics"));  // its texts and live switch: mod/diagnostics
  g_cfg.layout=0;  // default layout: Optimize > Game lists AiClock120 with the other enemy fixes; Report tab has AssetLog under Report a problem
  secs::g_bypass=true;  // check the placement of the original anchors; tabbar exercises the published section
  const int gs=at(pSGame,kSettingRow+ai);
  CHECK(gs>=0&&at(pSGame,kSettingRow+ap)==gs+1&&at(pSGame,kSettingRow+ac)==gs+2);
  CHECK(at(pSCpu,kSettingRow+ac)<0&&at(pSGpu,kSettingRow+ac)<0&&at(pFrameGen,kSettingRow+ac)<0);
  const int rr=at(pReportTab,kReportRow);
  CHECK(rr>=0&&at(pReportTab,kSettingRow+al)==rr+1&&at(pReportTab,kShareDataRow)==rr+2&&AssetLogSettingRow()==kSettingRow+al);
  g_cfg.layout=1;  // grouped layout: General / Debug and logging catalog pages, Report tab still has it
  CHECK(at(pCfgFirst+kConfigSettings[ac].group,kSettingRow+ac)>=0&&!strcmp(kConfigGroups[kConfigSettings[ac].group],"General"));
  CHECK(at(pCfgFirst+kConfigSettings[al].group,kSettingRow+al)>=0&&!strcmp(kConfigGroups[kConfigSettings[al].group],"Debug"));
  CHECK(at(pReportTab,kSettingRow+al)>=0);
  secs::g_bypass=false;
  g_cfg.layout=0;
  }
 Close("tabs");
 puts("PASS: GH #333 AiClock120 on Optimize > Game (layout 0) / General page (layout 1) + AssetLog row on Report tab / Debug page");
 puts("PASS: View home from nested/hosted pages, Start inert while open; LB/RB packs + LT/RT sub-tabs; triple-tap opening and Y close retained");
}
