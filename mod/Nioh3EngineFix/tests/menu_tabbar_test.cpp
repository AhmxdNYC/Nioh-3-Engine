#define main original_menu_harness_main
#include "menu_harness.cpp"
#undef main
// #44353: tab bar row at the top of every mod menu page (Home + the LB / RB tabs, the current one bracketed in gold).
static int Find(const char* t){for(size_t i=0;i<osd::drawnTexts.size();++i)if(osd::drawnTexts[i]==t)return (int)i;return -1;}
static int FindSub(const char* t){for(size_t i=0;i<osd::drawnTexts.size();++i)if(osd::drawnTexts[i].find(t)!=std::string::npos)return (int)i;return -1;}
static int FindTab(const char* label){
 std::string s(label);
 if(s.size()>=2&&s.front()=='['&&s.back()==']') s=" "+s.substr(1,s.size()-2)+" ";
 return Find(s.c_str());
}
static bool CurrentIs(const char* label){const int i=FindTab(label);return i>=0&&(osd::drawnTextColor[i]&0xFFFFFFu)==(menu_style::kAccent&0xFFFFFFu);}
static bool SubIs(const char* label){const int i=FindTab(label);return i>=0&&(osd::drawnTextColor[i]&0xFFFFFFu)==(menu::cCyan&0xFFFFFFu);}
int main() {
 using namespace menu;
 // pure layout: everything fits; overflow keeps the current tab with markers and stays inside the columns
 {const int lens[]={4,7,6,8,5};menu_nav::TabSeg s[8];bool l,r;
  CHECK(menu_nav::TabBar(lens,5,2,58,s,l,r)==5&&!l&&!r&&s[0].col==0&&s[1].col==7&&s[4].col+s[4].len<=58);
  for(int cur=0;cur<5;++cur)for(int cols=10;cols<=40;++cols){
   const int k=menu_nav::TabBar(lens,5,cur,cols,s,l,r);bool has=false;
   for(int i=0;i<k;++i){has|=s[i].tab==cur;if(i)CHECK(s[i].tab==s[i-1].tab+1&&s[i].col>=s[i-1].col+s[i-1].len);}
   CHECK(k>=1&&has&&l==(s[0].tab>0)&&r==(s[k-1].tab<4));
   if(k>1||lens[cur]+2+(l?2:0)+(r?2:0)<=cols)CHECK(s[k-1].col+s[k-1].len+(r?2:0)<=cols);}
  CHECK(menu_nav::TabBar(lens,5,4,20,s,l,r)>=1&&l&&!r);}
 savefiles::testAllowed=true;g_disabled=0;g_rematchSession=0;g_cfg.layout=0;g_rematchPage=false;
 Open("tabbar");CHECK(g_pages.page==pModsList&&CurrentTab()==kModsTabRow&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();CHECK(DrawImpl(1920,1080)>0);
 // Row 1 order: Mods -> Menu -> Optimize -> Report/Notes -> Hotkeys -> QoL & Visuals -> HUD & Meters -> Saves (no Home, no separate Notes tab)
 CHECK(CurrentIs("[Mods]")&&Find(" Home ")<0&&Find("[Home]")<0&&Find(" Notes ")<0&&Find(" Menu ")>=0&&Find(" Optimize ")>=0&&Find(" Report/Notes ")>=0&&Find(" Hotkeys ")>=0&&Find(" QoL & Visuals ")>=0);
 CHECK((osd::drawnTextColor[Find(" Menu ")]&0xFFFFFFu)==(cGray&0xFFFFFFu));
 CHECK(osd::drawnTextX[FindTab("[Mods]")]<osd::drawnTextX[Find(" Menu ")]&&osd::drawnTextX[Find(" Menu ")]<osd::drawnTextX[Find(" Optimize ")]&&osd::drawnTextX[Find(" Optimize ")]<osd::drawnTextX[Find(" Report/Notes ")]);
 CHECK(osd::drawnTextY[FindTab("[Mods]")]>osd::drawnTextY[0]);
 // RB -> Menu (1-level)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kMenuLayoutTabRow&&g_pages.page==pMenuLayout&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Menu]")&&FindSub("Menu side / dock")>=0&&FindSub("84 cols")>=0);
 // RB -> Optimize (2-level: Presets, CPU, GPU, Game, Frame Gen)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSettings&&HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();DrawImpl(1920,1080);
 CHECK(CurrentIs("[Optimize]")&&SubIs("[Presets]")&&Find(" CPU ")>=0&&Find(" GPU ")>=0&&Find(" Game ")>=0&&Find(" Frame Gen ")>=0);
 CHECK(osd::drawnTextY[FindTab("[Presets]")]>osd::drawnTextY[FindTab("[Optimize]")]);
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSCpu);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Optimize]")&&SubIs("[CPU]")&&Find(" Presets ")>=0);
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_pages.page==pSettings);
 // RB -> Report/Notes (merged Report / Patch Notes sub-tabs!)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kReportTabRow&&g_pages.page==pReportTab&&HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Report/Notes]")&&SubIs("[Report]")&&Find(" Patch Notes ")>=0&&FindSub("Report a problem")>=0&&FindSub("Share data")>=0);
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kPatchNotesRow&&g_pages.page==pPatchNotes);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Report/Notes]")&&SubIs("[Patch Notes]")&&Find(" Report ")>=0);
 // RB -> Hotkeys (active hotkeys grouped by mod)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kHotkeysTabRow&&g_pages.page==pHotkeys&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Hotkeys]")&&FindSub("Nioh 3 Engine Fix")>=0&&FindSub("Open in-game Mod Menu")>=0);
 // RB -> QoL & Visuals (Camera / Color Filter / Game HUD / QoL)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pCamera);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[QoL & Visuals]")&&SubIs("[Camera]")&&Find(" Color Filter ")>=0&&Find(" QoL ")>=0);
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_pages.page==pQolGeneral&&CurrentTab()==kQolTabRow);
 // LT from QoL -> Outfits (outfit mods Mod Forge turned on; none in the test folder: the empty-state row), RT back
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_pages.page==pOutfits&&CurrentTab()==kOutfitsTabRow);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(SubIs("[Outfits]")&&FindSub("No outfits")>=0);
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pQolGeneral&&CurrentTab()==kQolTabRow);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[QoL & Visuals]")&&SubIs("[QoL]")&&FindSub("Skip load tip")>=0&&FindSub("Particle amount")>=0);
 // RB -> HUD & Meters
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pOvFrameMeter);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1280,720);CHECK(CurrentIs("[HUD & Meters]")&&SubIs("[Frame Meter]")&&Find(" Controller ")>=0&&Find(" FPS ")>=0);
 // RB -> Saves -> wraps back to Mods
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kSaveFilesRow&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Saves]"));
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kModsTabRow&&g_pages.page==pModsList);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Mods]")&&FindSub("Nioh 3 Engine Fix")>=0&&FindSub("QoL & Visuals")>=0&&FindSub("Camera Customization")>=0);
 // Full lap in both directions visits every PackTab once and returns; Saves hidden when locked
 for(int allowed=0;allowed<2;++allowed){savefiles::testAllowed=allowed!=0;EnterFirstTab();
  PackTab packs[kMaxPacks];const int n=BuildPackTabs(packs,kMaxPacks);CHECK(n>=6);
  bool hasSaves=false;for(int i=0;i<n;++i)hasSaves|=packs[i].label=="Saves";CHECK(hasSaves==(allowed!=0));
  for(int dirn=0;dirn<2;++dirn){int visited[kMaxPacks]={};
   for(int i=0;i<n;++i){g_pressed=dirn?N_TAB_PREV:N_TAB_NEXT;OnPresentImpl();
    int pi=0,si=0;ActivePackSub(packs,n,pi,si);++visited[pi];
    CHECK(pi==(dirn?(n-1-i)%n:(i+1)%n));
    char want[40];snprintf(want,sizeof want,"[%s]",packs[pi].label.c_str());
    osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs(want));}
   for(int j=0;j<n;++j)CHECK(visited[j]==1);CHECK(g_pages.page==pModsList);}}
 savefiles::testAllowed=true;
 Close("tabbar");
 // Hosted Combat & Practice pack: Boss Matches (renamed from Boss), Training, Player + pixel-identical flat/Waiting/hosted layout
 namespace hf = host_fixture;
 hf::view={};hf::view.size=sizeof(hf::view);hf::view.version=rmb::kVersion;
 hf::view.session=7;hf::view.generation=1;hf::view.flags=rmb::HostedReady;hf::view.workerTickMs=Now();
 g_rematchApi={sizeof(rmb::Api),rmb::kVersion,rmb::kRequiredCapabilities,0,hf::Attach,hf::Detach,hf::Post,hf::Copy,hf::Covered};g_rematchSession=7;
 Open("hosted tabbar");
 // Jump to Optimize (2-level flat pack) so we compare 2-level flat vs 2-level Waiting vs 2-level hosted pixel-for-pixel!
 g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSettings);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawImpl(1920,1080)>0);
 CHECK(CurrentIs("[Optimize]")&&Find(" Mods ")>=0&&Find(" Menu ")>=0&&Find(" Report/Notes ")>=0&&Find(" Hotkeys ")>=0&&Find(" QoL & Visuals ")>=0);
 // Row 1 has [LB]..[RB] badges reserving 4 cols on left, so first tab is shifted right of tx; both flat and hosted match identically!
 const float flatTabX=osd::drawnTextX[Find(" Mods ")], flatTabY=osd::drawnTextY[FindTab("[Optimize]")];
 const float flatSubX=osd::drawnTextX[FindTab("[Presets]")], flatSubY=osd::drawnTextY[FindTab("[Presets]")];
 CHECK(flatTabX==flatSubX);  // Row 1 [LB] and Row 2 [LT] align both strips on the exact same inner column!
 const float flatTitleY=osd::drawnTextY[0], flatFooterY=osd::drawnTextY[Find("Switch tab")];
 Change(kPracticeRow,0);
 // Waiting state keeps exact same Pack + Sub-Tab + Footer coordinates (zero flash/jump!)
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 const int waitLead = Find("<") >= 0 ? Find("<") : Find(" Mods ");
 CHECK(CurrentIs("[Combat & Practice]")&&SubIs("[Training]")&&Find(" Boss Matches ")>=0&&Find(" Boss ")<0&&Find(" Player ")>=0);
 CHECK(waitLead>=0&&osd::drawnTextX[waitLead]==flatTabX&&osd::drawnTextY[waitLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 hf::Complete(true);CHECK(RefreshRematchHost(Now())&&g_rematchPage);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 CHECK(CurrentIs("[Combat & Practice]")&&SubIs("[Training]")&&Find(" Boss Matches ")>=0&&Find(" Player ")>=0);
 const int hostLead = Find("<") >= 0 ? Find("<") : Find(" Mods ");
 CHECK(hostLead>=0&&osd::drawnTextX[hostLead]==flatTabX&&osd::drawnTextY[hostLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY);
 CHECK(osd::drawnTextY[0]==flatTitleY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 // LT inside hosted Combat & Practice switches Training -> Boss Matches in place!
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_rematchPage&&g_hostTab==kRematchRow);
 hf::Complete(true);CHECK(RefreshRematchHost(Now()));
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Combat & Practice]")&&SubIs("[Boss Matches]"));
 // Docking Left + widening + moving Y moves BOTH DrawImpl and DrawRematchHost identically
 Change(kMenuDockRow,1);CHECK(g_cfg.panelDock==1);
 Change(kMenuWidthRow,1);CHECK(g_cfg.panelCols==88);
 Change(kMenuPosYRow,1);CHECK(g_cfg.panelPosY==5);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 const int hostLead2 = Find("<") >= 0 ? Find("<") : Find(" Mods ");
 const float leftHostX=osd::drawnTextX[hostLead2], leftHostY=osd::drawnTextY[hostLead2];
 CHECK(leftHostX<100.f&&leftHostY>flatTabY);
 g_rematchPage=false;EnterFirstTab();
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();
 CHECK(DrawImpl(1920,1080)>0);
 CHECK(osd::drawnTextX[FindTab("[Mods]")]==leftHostX&&osd::drawnTextY[FindTab("[Mods]")]==leftHostY);
 Change(kMenuResetRow,0);CHECK(g_cfg.panelDock==0&&g_cfg.panelCols==84&&g_cfg.panelPosX==0&&g_cfg.panelPosY==0&&g_cfg.panelHeightPct==66);
 g_rematchPage=true;
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1280,720)>0&&CurrentIs("[Combat & Practice]")&&SubIs("[Boss Matches]"));
 Close("hosted tabbar");
 // TASK #197309: a Mods/Foo/manifest.ini in a fake game folder becomes its own tab; rows read / write Foo.ini; [MenuNames] renames it
 {wchar_t tmp[MAX_PATH];GetTempPathW(MAX_PATH,tmp);std::wstring d=std::wstring(tmp)+L"n3modtabs_test\\";
  CreateDirectoryW(d.c_str(),nullptr);CreateDirectoryW((d+L"Mods").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\Foo").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\Bad").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\StyleMeter").c_str(),nullptr);
  DeleteFileW((d+L"Mods\\Foo\\Foo.ini").c_str());DeleteFileW((d+L"Nioh3Engine.ini").c_str());
  // GH #324 block below leaves loader-folder files; an interrupted earlier run must not add tabs to this check
  for(const wchar_t* f:{L"update/Nioh3SkillMod.asi",L"scripts/Nioh3SkillMod.asi",L"Nioh3SkillMod/SkillMod.yaml",L"scripts/Other.asi",L"scripts/Other.ini",L"update/Nioh3EngineFix.asi"})DeleteFileW((d+f).c_str());
  RemoveDirectoryW((d+L"update").c_str());RemoveDirectoryW((d+L"scripts").c_str());RemoveDirectoryW((d+L"Nioh3SkillMod").c_str());
  auto put=[](const std::wstring& p,const char* s){FILE* f=nullptr;if(_wfopen_s(&f,p.c_str(),L"wb")||!f)return false;fputs(s,f);fclose(f);return true;};
  CHECK(put(d+L"Mods\\Foo\\manifest.ini","[Mod]\nName=Foo\nVersion=0.3\nDll=Foo.dll\nDisplayName=Foo Mod\nTab=Foo Tab\n[Row]\nType=toggle\nLabel=Foo on\nSection=Foo\nKey=On\nDefault=1\n"
            "[Row]\nType=slider\nLabel=Foo size\nSection=Foo\nKey=Size\nDefault=50\nMin=0\nMax=100\nStep=5\nHelp=How big Foo is.\n"));
  // TASK #197409: a built-in's manifest (no rows: no tab) gives the Mods tab its DisplayName
  CHECK(put(d+L"Mods\\StyleMeter\\manifest.ini","[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\n"));
  CHECK(put(d+L"Mods\\Bad\\manifest.ini","[Mod]\nName=Bad\n"));  // no Dll: skipped, never a tab, never a crash
  WritePrivateProfileStringW(L"MenuNames",L"Foo",L"My Foo",(d+L"Nioh3Engine.ini").c_str());
  modtabs::g_dirOverride=d;modtabs::g_loaded=false;
  Open("mod tabs");
  int tabs[kMenuRowCap+1];const int n=TabRows(tabs);bool hasFoo=false,hasMods=false;
  for(int i=0;i<n;++i){hasFoo|=tabs[i]==kModTabFirst;hasMods|=tabs[i]==kModsTabRow;}
  // Per-mod tabs appear directly on Home & LB/RB strip (expanding with < > as needed), AND also inside Mods hub
  CHECK(hasFoo&&hasMods&&modtabs::TabCount()==1&&std::string(TabShort(kModTabFirst))=="My Foo");
  CHECK(tabs[n-1]==kPatchNotesRow);  // Notes stays the last tab
  g_sel=kModTabFirst;Change(kModTabFirst,0);CHECK(g_pages.page==pModPage&&CurrentTab()==kModTabFirst);
  int rows[kMenuRowCap];const int rn=PageRows(rows,true);bool r0=false,r1=false;for(int i=0;i<rn;++i){r0|=rows[i]==kModItemFirst;r1|=rows[i]==kModItemFirst+1;}
  CHECK(r0&&r1);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
  CHECK(CurrentIs("[My Foo]")&&FindSub("Foo size")>=0&&FindSub("< 50 >")>=0&&Find("ON")>=0);
  Change(kModItemFirst+1,1);Change(kModItemFirst+1,1);CHECK(GetPrivateProfileIntW(L"Foo",L"Size",-1,(d+L"Mods\\Foo\\Foo.ini").c_str())==60);
  Change(kModItemFirst,0);CHECK(GetPrivateProfileIntW(L"Foo",L"On",-1,(d+L"Mods\\Foo\\Foo.ini").c_str())==0);
  Change(kModItemFirst+1,0);CHECK(GetPrivateProfileIntW(L"Foo",L"Size",-1,(d+L"Mods\\Foo\\Foo.ini").c_str())==50);  // A = default
  for(int i=0;i<30;++i)Change(kModItemFirst+1,1);CHECK(modtabs::g_vals[1]==100);  // clamped at Max
  // Mods tab: user-facing packs grouped cleanly (internal helpers hidden); Foo listed with version; Left writes [Mods] Foo=0
  g_pages.Reset();g_sel=kModsTabRow;Change(kModsTabRow,0);CHECK(g_pages.page==pModsList&&CurrentTab()==kModsTabRow);
  int fi=-1;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="Foo")fi=i;
  CHECK(fi>=0&&modtabs::g_names.size()==16&&modtabs::g_vers[fi]=="0.3"&&modtabs::g_disp[fi]=="Foo Mod");
  {int si=-1,ci=-1,hi=-1;for(int i=0;i<(int)modtabs::g_names.size();++i){if(modtabs::g_names[i]=="StyleMeter")si=i;if(modtabs::g_names[i]=="CamKi")ci=i;if(modtabs::g_names[i]=="DarkRealm")hi=i;}
   CHECK(si>=0&&std::string(modtabs::Disp(si))=="Style Meter"&&ci>=0&&std::string(modtabs::Disp(ci))=="Camera Customization"&&hi<0);}
  Change(kModsOnFirst+fi,-1);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==0&&modtabs::g_on[fi]==0);
  Change(kModsOnFirst+fi,0);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==1);
  g_sel=kModsOnFirst;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&FindSub("Nioh 3 Engine Fix")>=0&&FindSub("QoL & Visuals")>=0&&Find("Camera Customization")>=0&&Find("StyleMeter")<0);
  g_sel=kModsOnFirst+fi;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&Find("Foo Mod")>=0&&Find("0.3")>=0&&FindSub("Restart")>=0);
  Close("mod tabs");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
  // TASK #197722: mods that are not ours and have no manifest get a live settings sub-menu inside Mods (community first)
  CreateDirectoryW((d+L"plugins").c_str(),nullptr);CreateDirectoryW((d+L"Nioh3ZedMod").c_str(),nullptr);
  const char* barIni="; Bar settings\r\n[General]\r\n; Master switch (1 = on, 0 = off)\r\nEnabled=1\r\nScale=0.50   ; inline\r\nKey=LAlt\r\n";
  const char* zedYaml="general:\n  writes: live   # live = apply; dry = log only\nitems:\n  extra_dodge: on   # CT 5 Extra dodge\n";
  CHECK(put(d+L"plugins/Bar.dll","MZ")&&put(d+L"plugins/Bar.ini",barIni)&&put(d+L"plugins/Parked.dll.shrine-off","MZ")&&put(d+L"plugins/Parked.ini","[A]\nOn=1\n"));
  CHECK(put(d+L"Nioh3ZedMod.asi","MZ")&&put(d+L"Nioh3ZedMod/ZedMod.yaml",zedYaml)&&put(d+L"Nioh3ZedMod/ZedMod.default.yaml","x: 1\n")&&put(d+L"Nioh3ZedMod/Other.yaml","y: 1\n"));
  CHECK(put(d+L"Nioh3BossRematch.asi","MZ")&&put(d+L"Nioh3BossRematch.ini","[A]\nOn=1\n"));  // ours (layout-1 leftover): never an automatic tab
  CHECK(put(d+L"shrine-names.json","{\n  \"plugins/Bar.dll\": \"Bar Nick\"\n}\n"));
  CHECK(put(d+L".shrine-packs.json","{\n  \"plugins/Bar.dll\": \"Custom Pack\",\n  \"Nioh3ZedMod.asi\": \"Custom Pack\"\n}\n"));
  modtabs::g_dirOverride=d;modtabs::g_loaded=false;
  Open("auto tabs");
  CHECK(modtabs::TabCount()==3&&modtabs::g_tabs[0].autoTab&&modtabs::g_tabs[1].autoTab&&!modtabs::g_tabs[2].autoTab);
  int zi=-1,bi=-1;for(int i=0;i<3;++i){if(modtabs::g_tabs[i].m.name=="Nioh3ZedMod")zi=i;if(modtabs::g_tabs[i].m.name=="Bar")bi=i;}
  CHECK(zi>=0&&bi>=0&&modtabs::g_tabs[bi].title=="Bar Nick"&&modtabs::g_tabs[zi].title=="Nioh3ZedMod");
  CHECK(modtabs::g_tabs[zi].file=="ZedMod.yaml");  // the related name, not the default template or Other.yaml
  // Custom Mod Forge pack (.shrine-packs.json) automatically groups Bar Nick + Nioh3ZedMod under one PackTab with LT/RT sub-tabs!
  {PackTab pks[kMaxPacks];const int pn=BuildPackTabs(pks,kMaxPacks);int cpi=-1;
   for(int i=0;i<pn;++i)if(pks[i].label=="Custom Pack")cpi=i;
   CHECK(cpi>=0&&pks[cpi].subCount==2);}
  g_pages.Reset();g_sel=kModTabFirst+bi;Change(kModTabFirst+bi,0);CHECK(g_pages.page==pModPage&&modtabs::TabCount()==3);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
  CHECK(CurrentIs("[Custom Pack]")&&SubIs("[Bar Nick]")&&Find(" Nioh3ZedMod ")>=0&&FindSub("General")>=0&&FindSub("Enabled")>=0&&FindSub("< 0.50 >")>=0&&FindSub("LAlt")>=0);
  auto rd=[](const std::wstring& p){std::string s;FILE* f=nullptr;if(_wfopen_s(&f,p.c_str(),L"rb")||!f)return s;char b[512];size_t n;while((n=fread(b,1,sizeof b,f))>0)s.append(b,n);fclose(f);return s;};
  Change(kModItemFirst+1,0);  // row 0 = [General] header, row 1 = Enabled: A flips it
  CHECK(rd(d+L"plugins/Bar.ini")==std::string(barIni).replace(std::string(barIni).find("Enabled=1")+8,1,"0"));
  Change(kModItemFirst+2,1);   // Scale 0.50 -> 0.51, inline comment kept
  CHECK(rd(d+L"plugins/Bar.ini").find("Scale=0.51   ; inline\r\n")!=std::string::npos);
  Change(kModItemFirst+3,1);   // text: read only, file unchanged
  CHECK(rd(d+L"plugins/Bar.ini").find("Key=LAlt\r\n")!=std::string::npos&&FindSub("LAlt")>=0);
  g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pModPage&&g_modTab==zi);  // RT inside Custom Pack -> Nioh3ZedMod!
  Change(kModItemFirst+1,1);   // writes: live -> dry (choices from its comment)
  Change(kModItemFirst+3,0);   // items header at 2, extra_dodge at 3: on -> off
  CHECK(rd(d+L"Nioh3ZedMod/ZedMod.yaml")=="general:\n  writes: dry   # live = apply; dry = log only\nitems:\n  extra_dodge: off   # CT 5 Extra dodge\n");
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&CurrentIs("[Custom Pack]")&&SubIs("[Nioh3ZedMod]")&&FindSub("Extra dodge")>=0&&FindSub("< dry >")>=0);
  for(const wchar_t* f:{L"plugins/Bar.dll",L"plugins/Bar.ini",L"plugins/Parked.dll.shrine-off",L"plugins/Parked.ini",L"Nioh3ZedMod.asi",L"Nioh3ZedMod/ZedMod.yaml",L"Nioh3ZedMod/ZedMod.default.yaml",L"Nioh3ZedMod/Other.yaml",L"Nioh3BossRematch.asi",L"Nioh3BossRematch.ini",L"shrine-names.json",L".shrine-packs.json"})DeleteFileW((d+f).c_str());
  RemoveDirectoryW((d+L"plugins").c_str());RemoveDirectoryW((d+L"Nioh3ZedMod").c_str());
  Close("auto tabs");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
  // GH #324: a community .asi in the ASI loader's update\ / scripts\ / plugins\ folder gets its tab too (Nioh3SkillMod.asi in
  // update\, settings in <game>\Nioh3SkillMod\); the same mod in two loader folders is one tab; our stale copies never are.
  CreateDirectoryW((d+L"update").c_str(),nullptr);CreateDirectoryW((d+L"scripts").c_str(),nullptr);CreateDirectoryW((d+L"Nioh3SkillMod").c_str(),nullptr);
  CHECK(put(d+L"update/Nioh3SkillMod.asi","MZ")&&put(d+L"scripts/Nioh3SkillMod.asi","MZ")&&put(d+L"Nioh3SkillMod/SkillMod.yaml",zedYaml));
  CHECK(put(d+L"scripts/Other.asi","MZ")&&put(d+L"scripts/Other.ini","[Main]\r\nEnabled=1\r\n")&&put(d+L"update/Nioh3EngineFix.asi","MZ"));
  modtabs::g_dirOverride=d;modtabs::g_loaded=false;
  Open("loader-folder tabs");
  {int sk=0,ot=0,ef=0;for(int i=0;i<modtabs::TabCount();++i){const auto& t=modtabs::g_tabs[i];
    if(t.m.name=="Nioh3SkillMod"){++sk;CHECK(t.autoTab&&t.module=="update/Nioh3SkillMod.asi"&&t.file=="SkillMod.yaml");}
    if(t.m.name=="Other"){++ot;CHECK(t.module=="scripts/Other.asi"&&t.file=="Other.ini");}
    if(t.m.name=="Nioh3EngineFix")++ef;}
   CHECK(sk==1&&ot==1&&ef==0);}
  for(const wchar_t* f:{L"update/Nioh3SkillMod.asi",L"scripts/Nioh3SkillMod.asi",L"Nioh3SkillMod/SkillMod.yaml",L"scripts/Other.asi",L"scripts/Other.ini",L"update/Nioh3EngineFix.asi"})DeleteFileW((d+f).c_str());
  RemoveDirectoryW((d+L"update").c_str());RemoveDirectoryW((d+L"scripts").c_str());RemoveDirectoryW((d+L"Nioh3SkillMod").c_str());
  Close("loader-folder tabs");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
  // Red Flag #5: IniIn=root manifest targeting Nioh3Training.ini resolves to Mods/Training/Nioh3Training.ini in Layout 2,
  // with backwards-compatible fallback to game root Nioh3Training.ini when only root exists.
  {n3m::Manifest trm;trm.name="DpsMeter";trm.folder="DpsMeter";trm.ini="Nioh3Training.ini";trm.iniRoot=true;
   CreateDirectoryW((d+L"Mods\\Training").c_str(),nullptr);
   DeleteFileW((d+L"Nioh3Training.ini").c_str());DeleteFileW((d+L"Mods\\Training\\Nioh3Training.ini").c_str());DeleteFileW((d+L"Mods\\Training\\Nioh3Training.dll").c_str());
   CHECK(modtabs::ResolveManifestIni(d,trm)==d+L"Nioh3Training.ini");  // neither exists, no Layout-2 DLL -> root
   CHECK(put(d+L"Mods\\Training\\Nioh3Training.dll","MZ"));
   CHECK(modtabs::ResolveManifestIni(d,trm)==d+L"Mods\\Training\\Nioh3Training.ini");  // fresh Layout-2 DLL -> Mods/Training
   CHECK(put(d+L"Nioh3Training.ini","[DpsMeter]\nOn=1\n"));
   CHECK(modtabs::ResolveManifestIni(d,trm)==d+L"Nioh3Training.ini");  // root fallback when Mods/Training ini absent
   CHECK(put(d+L"Mods\\Training\\Nioh3Training.ini","[DpsMeter]\nOn=0\n"));
   CHECK(modtabs::ResolveManifestIni(d,trm)==d+L"Mods\\Training\\Nioh3Training.ini");  // Layout-2 ini wins when present
   DeleteFileW((d+L"Nioh3Training.ini").c_str());DeleteFileW((d+L"Mods\\Training\\Nioh3Training.ini").c_str());DeleteFileW((d+L"Mods\\Training\\Nioh3Training.dll").c_str());
   RemoveDirectoryW((d+L"Mods\\Training").c_str());}
  // KB/M mouse click tests: Pack tab click, Sub-tab click, Flat row stepper click (< vs >), Wheel scroll, Right-click back, Hotkeys community scan
  {g_modality=MOD_KEY;Open("kbm mouse");
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   CHECK(Find("Q")>=0&&Find("E")>=0);  // Row 1 flanked by [Q]/[E] in keyboard modality
   // Click Optimize pack tab directly
   int optHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitPack&&g_hits[i].id==2){optHit=i;break;}
   CHECK(optHit>=0);
   CHECK(HandleMouse(g_hits[optHit].x+4.f,g_hits[optHit].y+4.f,true,false,0,true,Now()+10));
   CHECK(g_pages.page==pSettings&&HasSubTabs());
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   CHECK(Find("[")>=0&&Find("]")>=0);  // Row 2 flanked by [ / ] in keyboard modality
   // Click CPU sub-tab directly
   int cpuHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitSub&&g_hits[i].id==1){cpuHit=i;break;}
   CHECK(cpuHit>=0);
   CHECK(HandleMouse(g_hits[cpuHit].x+4.f,g_hits[cpuHit].y+4.f,true,false,0,true,Now()+20));
   CHECK(g_pages.page==pSCpu);
   // Click Menu pack tab, then click right half of Menu width stepper -> 84 -> 88 cols; left half -> 84 cols
   int menuHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitPack&&g_hits[i].id==1){menuHit=i;break;}
   CHECK(menuHit>=0&&HandleMouse(g_hits[menuHit].x+4.f,g_hits[menuHit].y+4.f,true,false,0,true,Now()+30)&&g_pages.page==pMenuLayout);
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   int wHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitFlatRow&&g_hits[i].id==kMenuWidthRow){wHit=i;break;}
   CHECK(wHit>=0&&g_hits[wHit].stepper&&g_cfg.panelCols==84);
   CHECK(HandleMouse(g_hits[wHit].valMidX+4.f,g_hits[wHit].y+4.f,true,false,0,true,Now()+40)&&g_cfg.panelCols==88);
   CHECK(HandleMouse(g_hits[wHit].valX+4.f,g_hits[wHit].y+4.f,true,false,0,true,Now()+50)&&g_cfg.panelCols==84);
   // Mouse wheel scrolls selection down/up
   const int sel0=g_sel;
   CHECK(HandleMouse(g_panelX+10.f,g_panelY+10.f,false,false,-1,false,Now()+60)&&g_sel!=sel0);
   CHECK(HandleMouse(g_panelX+10.f,g_panelY+10.f,false,false,+1,false,Now()+70)&&g_sel==sel0);
   // Hotkeys tab detects community SkillMod + ReShade active hotkeys and flags duplicate conflicts
   CreateDirectoryW((d+L"Nioh3SkillMod").c_str(),nullptr);
   CHECK(put(d+L"Nioh3SkillMod.asi","MZ")&&put(d+L"Nioh3SkillMod\\SkillMod.yaml","general:\n  menu_key: F5\n"));
   CHECK(put(d+L"ReShade64.dll","MZ")&&put(d+L"ReShade.ini","[INPUT]\nKeyOverlay=116,0,0,0\nKeyEffects=0,0,0,0\nKeyScreenshot=0,0,0,0\n")); // 116 = F5 conflict!
   modtabs::g_dirOverride=d;modtabs::g_loaded=false;
   int hkHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitPack&&g_hits[i].id==4){hkHit=i;break;}
   CHECK(hkHit>=0&&HandleMouse(g_hits[hkHit].x+4.f,g_hits[hkHit].y+4.f,true,false,0,true,Now()+80)&&g_pages.page==pHotkeys);
   bool hasSkill=false,hasReshade=false,hasConflict=false;
   for(const auto& e:hotkeys::g_entries){
    if(e.mod=="Nioh 3 Skill Mod"&&e.key=="F5")hasSkill=true;
    if(e.mod=="ReShade"&&e.key=="F5")hasReshade=true;
    if(e.conflict)hasConflict=true;
   }
   CHECK(hasSkill&&hasReshade&&hasConflict);
   for(const wchar_t* f:{L"Nioh3SkillMod.asi",L"Nioh3SkillMod\\SkillMod.yaml",L"ReShade64.dll",L"ReShade.ini"})DeleteFileW((d+f).c_str());
   RemoveDirectoryW((d+L"Nioh3SkillMod").c_str());
   modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
   Close("kbm mouse");g_modality=MOD_PAD;}}
  puts("PASS: tab bar row on flat and hosted pages, current tab bracketed in gold, LB/RB order, overflow window with < > markers");
}
