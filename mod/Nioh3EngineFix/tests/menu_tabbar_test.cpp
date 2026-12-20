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
static int FindLead(){for(size_t i=0;i<osd::drawnTexts.size();++i)if(osd::drawnTexts[i].size()>1&&osd::drawnTexts[i][0]=='<'&&isdigit((unsigned char)osd::drawnTexts[i][1]))return (int)i;return Find(" Mods ");}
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
 // test8: 3-column markers for counts ("<12" / "12>") keep the same guarantees
 {int lens[40];for(int i=0;i<40;++i)lens[i]=4+(i*7)%15;menu_nav::TabSeg s[40];bool l,r;
  for(int cols:{20,34,50,76,96})for(int cur=0;cur<40;++cur){const int k=menu_nav::TabBar(lens,40,cur,cols,s,l,r,3);bool has=false;
   for(int i=0;i<k;++i)has|=s[i].tab==cur;CHECK(k>=1&&has&&l==(s[0].tab>0)&&r==(s[k-1].tab<39));
   CHECK(!l||s[0].col==3);if(k>1)CHECK(s[k-1].col+s[k-1].len+(r?3:0)<=cols);}}
 // test8: [Menu] TabOrder / TabHidden rules (menu/taborder.h)
 {using namespace taborder;const std::string L[]={"Mods","Menu","Optimize","Outfits","Saves"};int ix[8];
  CHECK(Arrange(L,5,"","",false,ix)==5&&ix[0]==0&&ix[1]==1&&ix[2]==2&&ix[3]==3&&ix[4]==4);
  // saved order first (unknown "Gone" skipped); the rest keep their place after their default predecessor
  CHECK(Arrange(L,5,"Outfits|Mods|Gone","",false,ix)==5&&ix[0]==3&&ix[1]==4&&ix[2]==0&&ix[3]==1&&ix[4]==2);
  CHECK(Arrange(L,5,"","Optimize|menu",false,ix)==4&&ix[0]==0&&ix[1]==1&&ix[2]==3&&ix[3]==4);  // Menu can't be hidden
  CHECK(Arrange(L,5,"","Optimize",true,ix)==5);
  CHECK(Split(" a | b||A |")==std::vector<std::string>({"a","b"})&&Join({"a","x|y","b"})=="a|b");
  CHECK(Move({"a","b","c"},"c",1)=="a|b|c"&&Move({"a","b","c"},"b",-1)=="b|a|c"&&Move({"a","b","c"},"a",-1)=="a|b|c");
  CHECK(Toggle("","Menu")==""&&Toggle("x","Menu")=="x"&&Toggle("x","y")=="x|y"&&Toggle("x|y","X")=="y");
  CHECK(Hidden("Hotkeys","hotkeys")&&!Hidden("Menu","Menu"));
  CHECK(Rename("Mods|combat & practice|Saves","Combat & Practice","Combat & Gameplay")=="Mods|Combat & Gameplay|Saves");
  CHECK(Rename("Combat & Practice|Combat & Gameplay","Combat & Practice","Combat & Gameplay")=="Combat & Gameplay"&&Rename("","a","b")=="");}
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
 // LT walks the QoL & Visuals sub-tabs back to QoL; Outfits is no longer one of them (test8: its own top tab)
 for(int i=0;i<8&&CurrentTab()!=kQolTabRow;++i){g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(CurrentTab()!=kOutfitsTabRow);}
 CHECK(g_pages.page==pQolGeneral&&CurrentTab()==kQolTabRow);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[QoL & Visuals]")&&SubIs("[QoL]")&&FindSub("Skip load tip")>=0&&Find(" Particles ")>=0);  // particle rows: the Particles sub-tab
 // test8: RB -> Outfits, its own top tab (no sub-tabs; none in the test folder: the empty-state row)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pOutfits&&CurrentTab()==kOutfitsTabRow&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Outfits]")&&FindSub("No outfits")>=0);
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
 // test8: the Mod Menu page reorders / hides top tabs live (Left/Right = earlier/later, A = hide/show, reset row)
 {g_cfg.tabOrder.clear();g_cfg.tabHidden.clear();EnterFirstTab();
  auto labels=[](bool all){PackTab p[kMaxPacks];const int n=all?BuildAllPackTabs(p,kMaxPacks):BuildPackTabs(p,kMaxPacks);std::vector<std::string> v;for(int i=0;i<n;++i)v.push_back(p[i].label);return v;};
  auto at=[&](const char* l){const auto v=labels(true);for(size_t i=0;i<v.size();++i)if(v[i]==l)return (int)i;return -1;};
  const auto def=labels(true);CHECK(def.size()>=9&&def[0]=="Mods"&&at("Outfits")==at("QoL & Visuals")+1&&at("HUD & Meters")==at("Outfits")+1);
  g_pages.Reset();EnterPage(pMenuLayout);
  int rows[kMenuRowCap];const int nr=PageRows(rows,true);int tabRows=0;bool reset=false;
  for(int i=0;i<nr;++i){tabRows+=rows[i]>=kTabOrderRowFirst&&rows[i]<kTabOrderRowFirst+kTabOrderRowMax;reset|=rows[i]==kTabOrderResetRow;}
  CHECK(tabRows==(int)def.size()&&reset);
  g_sel=kTabOrderRowFirst+at("Outfits");
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("Top tabs")>=0&&FindSub(". Outfits")>=0&&FindSub("always shown")>=0);
  for(int i=at("Outfits");i>0;--i){Change(kTabOrderRowFirst+i,-1);CHECK(g_sel==kTabOrderRowFirst+i-1);}
  Change(kTabOrderRowFirst,-1);  // already first: stays
  auto vis=labels(false);CHECK(vis[0]=="Outfits"&&vis[1]=="Mods"&&vis.size()==def.size()&&g_cfg.tabOrder.rfind("Outfits|Mods|Menu",0)==0);
  Change(kTabOrderRowFirst+at("Outfits"),1);vis=labels(false);CHECK(vis[0]=="Mods"&&vis[1]=="Outfits");
  Change(kTabOrderRowFirst+at("Outfits"),-1);
  // the menu opens on the player's first tab; the strip draws it first and current
  EnterFirstTab();CHECK(CurrentTab()==kOutfitsTabRow);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();DrawImpl(1920,1080);
  CHECK(CurrentIs("[Outfits]")&&Find(" Mods ")>=0&&osd::drawnTextX[FindTab("[Outfits]")]<osd::drawnTextX[Find(" Mods ")]);
  // hide Hotkeys and Mods; Menu refuses to hide
  g_pages.Reset();EnterPage(pMenuLayout);
  Change(kTabOrderRowFirst+at("Hotkeys"),0);Change(kTabOrderRowFirst+at("Mods"),0);Change(kTabOrderRowFirst+at("Menu"),0);
  vis=labels(false);CHECK(vis.size()==def.size()-2&&labels(true).size()==def.size());
  for(const auto& v:vis)CHECK(v!="Hotkeys"&&v!="Mods");
  bool hasMenu=false;for(const auto& v:vis)hasMenu|=v=="Menu";CHECK(hasMenu&&g_cfg.tabHidden=="Hotkeys|Mods");
  g_sel=kTabOrderRowFirst+at("Hotkeys");osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(FindSub("hidden")>=0);
  // RB lap: every shown tab once, hidden ones never
  {EnterFirstTab();PackTab packs[kMaxPacks];const int n=BuildPackTabs(packs,kMaxPacks);int visited[kMaxPacks]={};
   for(int i=0;i<n;++i){g_pressed=N_TAB_NEXT;OnPresentImpl();int pi=0,si=0;ActivePackSub(packs,n,pi,si);++visited[pi];
    CHECK(CurrentTab()!=kHotkeysTabRow&&CurrentTab()!=kModsTabRow);}
   for(int j=0;j<n;++j)CHECK(visited[j]==1);CHECK(CurrentTab()==kOutfitsTabRow);}
  // showing a tab again
  Change(kTabOrderRowFirst+at("Mods"),0);CHECK(g_cfg.tabHidden=="Hotkeys"&&labels(false).size()==def.size()-1);
  // overflow at every size: 4K, 1440p, 1080p, 800p handheld, 720p; narrowest and widest panel. The current tab is
  // always drawn whole, inside the panel, with "<n" / "n>" counts that add up to the tabs off screen.
  {g_cfg.tabHidden.clear();g_cfg.tabOrder.clear();
   PackTab packs[kMaxPacks];const int n=BuildPackTabs(packs,kMaxPacks);
   const int res[][2]={{3840,2160},{2560,1440},{1920,1080},{1280,800},{1280,720}};
   for(int cols:{58,84,104})for(const auto& r:res)for(int t=0;t<n;++t){
    g_cfg.panelCols=cols;EnterFirstTab();for(int s2=0;s2<t;++s2){g_pressed=N_TAB_NEXT;OnPresentImpl();}
    int pi=0,si=0;ActivePackSub(packs,n,pi,si);CHECK(pi==t);
    osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();CHECK(DrawImpl(r[0],r[1])>0);
    char want[40];snprintf(want,sizeof want,"[%s]",packs[t].label.c_str());CHECK(CurrentIs(want));
    int shown=0,left=0,right=0;float minX=1e9f,maxX=-1e9f;
    for(int j=0;j<n;++j){const int f=FindTab((" "+packs[j].label+" ").c_str());if(f>=0&&osd::drawnTextY[f]==osd::drawnTextY[FindTab(want)]){++shown;minX=std::min(minX,osd::drawnTextX[f]);maxX=std::max(maxX,osd::drawnTextX[f]);}}
    for(size_t j=0;j<osd::drawnTexts.size();++j){const std::string& d=osd::drawnTexts[j];if(osd::drawnTextY[j]!=osd::drawnTextY[FindTab(want)]||d.size()<2)continue;
     if(d[0]=='<'&&isdigit((unsigned char)d[1]))left=atoi(d.c_str()+1);if(d.back()=='>'&&isdigit((unsigned char)d[0]))right=atoi(d.c_str());}
    CHECK(shown>=1&&shown+left+right==n);CHECK(minX>=0.f&&maxX<(float)r[0]);}
   g_cfg.panelCols=84;}
  // long custom labels are shortened, never pushed off screen
  {const int lens[]={60,60,60};menu_nav::TabSeg sg[3];bool l,r;const int k=menu_nav::TabBar(lens,3,1,50,sg,l,r,3);CHECK(k==1&&l&&r&&sg[0].tab==1);}
  Change(kTabOrderResetRow,0);CHECK(g_cfg.tabOrder.empty()&&g_cfg.tabHidden.empty()&&labels(false)==def);
  EnterFirstTab();CHECK(CurrentTab()==kModsTabRow);}
 Close("tabbar");
 // test8: reopen where the player left (tab, sub-tab, page, row); first open / gone tab / RememberPosition=0 -> first tab
 {g_cfg.rememberPos=1;g_spot=MenuSpot{};g_cfg.tabOrder.clear();g_cfg.tabHidden.clear();savefiles::testAllowed=true;
  auto reopen=[](){g_toggleSrc=1;g_toggleAt=(LONG64)Now();g_toggleReq=1;OnPresentImpl();};  // the real open shortcut path
  reopen();CHECK(g_open&&CurrentTab()==kModsTabRow);  // first open of the session
  g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSCpu);
  int rows[kMenuRowCap];int nr=PageRows(rows,true);CHECK(nr>=3);g_sel=rows[2];const int cpuSel=g_sel;
  reopen();CHECK(!g_open);reopen();CHECK(g_open&&g_pages.page==pSCpu&&g_sel==cpuSel&&CurrentTab()==kPageRow+pSCpu);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Optimize]")&&SubIs("[CPU]"));
  // a row deep in the Mod Menu page
  OpenTabDest(kMenuLayoutTabRow,"t");g_sel=kTabOrderRowFirst+3;Close("t");Open("t");CHECK(g_pages.page==pMenuLayout&&g_sel==kTabOrderRowFirst+3);
  // a deeper page of a tab (Patch Notes -> one release)
  OpenTabDest(kPatchNotesRow,"t");nr=PageRows(rows,true);int rel=-1;for(int i=0;i<nr;++i)if(rows[i]>=kPatchRelFirst&&rows[i]<kPatchRelFirst+kPatchRelMax){rel=rows[i];break;}
  CHECK(rel>=0);g_sel=rel;Change(rel,0);CHECK(g_pages.page==pPatchRelease);const int depth=g_pages.depth;
  Close("t");Open("t");CHECK(g_pages.page==pPatchRelease&&g_pages.depth==depth&&CurrentTab()==kPatchNotesRow);
  // the remembered tab is gone now -> the first tab
  OpenTabDest(kSaveFilesRow,"t");CHECK(CurrentTab()==kSaveFilesRow);Close("t");savefiles::testAllowed=false;Open("t");CHECK(CurrentTab()==kModsTabRow);savefiles::testAllowed=true;
  OpenTabDest(kHotkeysTabRow,"t");Close("t");g_cfg.tabHidden="Hotkeys";Open("t");CHECK(CurrentTab()==kModsTabRow);g_cfg.tabHidden.clear();
  g_spot.valid=true;g_spot.hosted=true;g_spot.dest=kPracticeRow;g_rematchSession=0;Close("t");g_spot.dest=kPracticeRow;g_spot.hosted=true;
  Open("t");CHECK(CurrentTab()==kModsTabRow&&!g_rematchPage);  // Combat & Gameplay outside Training
  // custom order: the first open lands on the player's first tab
  Close("t");g_spot=MenuSpot{};g_cfg.tabOrder="Outfits|Mods";Open("t");CHECK(CurrentTab()==kOutfitsTabRow);
  {PackTab pk[kMaxPacks];BuildPackTabs(pk,kMaxPacks);g_pressed=N_TAB_NEXT;OnPresentImpl();const int second=CurrentTab();
   bool inSecond=false;for(int j=0;j<pk[1].subCount;++j)inSecond|=pk[1].subs[j]==second;CHECK(inSecond&&second!=kOutfitsTabRow);
   Close("t");Open("t");CHECK(CurrentTab()==second);}  // reopen: where it was
  // RememberPosition=0: always the first tab
  g_cfg.rememberPos=0;OpenTabDest(kHotkeysTabRow,"t");Close("t");Open("t");CHECK(CurrentTab()==kOutfitsTabRow);
  Close("t");g_cfg.tabOrder.clear();g_cfg.rememberPos=0;g_spot=MenuSpot{};}
 // Hosted Combat & Gameplay pack: Boss Matches (renamed from Boss), Training, Player + pixel-identical flat/Waiting/hosted layout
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
 const int waitLead = FindLead();
 CHECK(CurrentIs("[Combat & Gameplay]")&&SubIs("[Training]")&&Find(" Boss Matches ")>=0&&Find(" Boss ")<0&&Find(" Player ")>=0);
 CHECK(waitLead>=0&&osd::drawnTextX[waitLead]==flatTabX&&osd::drawnTextY[waitLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 hf::Complete(true);CHECK(RefreshRematchHost(Now())&&g_rematchPage);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 CHECK(CurrentIs("[Combat & Gameplay]")&&SubIs("[Training]")&&Find(" Boss Matches ")>=0&&Find(" Player ")>=0);
 const int hostLead = FindLead();
 CHECK(hostLead>=0&&osd::drawnTextX[hostLead]==flatTabX&&osd::drawnTextY[hostLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY);
 CHECK(osd::drawnTextY[0]==flatTitleY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 // LT inside hosted Combat & Gameplay switches Training -> Boss Matches in place!
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_rematchPage&&g_hostTab==kRematchRow);
 hf::Complete(true);CHECK(RefreshRematchHost(Now()));
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Combat & Gameplay]")&&SubIs("[Boss Matches]"));
 // Docking Left + widening + moving Y moves BOTH DrawImpl and DrawRematchHost identically
 Change(kMenuDockRow,1);CHECK(g_cfg.panelDock==1);
 Change(kMenuWidthRow,1);CHECK(g_cfg.panelCols==88);
 Change(kMenuPosYRow,1);CHECK(g_cfg.panelPosY==5);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 const int hostLead2 = FindLead();
 const float leftHostX=osd::drawnTextX[hostLead2], leftHostY=osd::drawnTextY[hostLead2];
 CHECK(leftHostX<100.f&&leftHostY>flatTabY);
 g_rematchPage=false;EnterFirstTab();
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();
 CHECK(DrawImpl(1920,1080)>0);
 CHECK(osd::drawnTextX[FindTab("[Mods]")]==leftHostX&&osd::drawnTextY[FindTab("[Mods]")]==leftHostY);
 Change(kMenuResetRow,0);CHECK(g_cfg.panelDock==0&&g_cfg.panelCols==84&&g_cfg.panelPosX==0&&g_cfg.panelPosY==0&&g_cfg.panelHeightPct==66);
 g_rematchPage=true;
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1280,720)>0&&CurrentIs("[Combat & Gameplay]")&&SubIs("[Boss Matches]"));
 Close("hosted tabbar");
 // Boss Rush: its own top tab right after Combat & Gameplay (hosted by Nioh3BossRematch), one sub-tab, works with TabOrder / TabHidden
 {auto labels=[](bool all){PackTab p[kMaxPacks];const int n=all?BuildAllPackTabs(p,kMaxPacks):BuildPackTabs(p,kMaxPacks);std::vector<std::string> v;for(int i=0;i<n;++i)v.push_back(p[i].label);return v;};
  auto at=[](const std::vector<std::string>& v,const char* l){for(size_t i=0;i<v.size();++i)if(v[i]==l)return (int)i;return -1;};
  {const auto v=labels(false);const int br=at(v,"Boss Rush"),cp=at(v,"Combat & Gameplay");CHECK(br>=0&&cp>=0&&br==cp+1);}
  {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="Boss Rush")CHECK(p[i].subCount==1&&p[i].subs[0]==kBossRushRow);}
  CHECK(IsHostedRow(kBossRushRow)&&IsTabRow(kBossRushRow)&&std::string(TabName(kBossRushRow))=="Boss Rush"&&std::string(TabShort(kBossRushRow))=="Boss Rush");
  {char lab[32];RowLabel(kBossRushRow,lab,sizeof lab);CHECK(std::string(lab)=="Boss Rush");}
  {rmb::Action o=rmb::OpenMenu,r=rmb::OpenMenu;HostedActions(kBossRushRow,o,r);CHECK(o==rmb::OpenBossRush&&r==rmb::ResumeBossRush&&rmb::ValidAction(rmb::ResumeBossRush)&&!rmb::ValidAction(rmb::ResumeBossRush+1));}
  // A on the tab opens the hosted page; LB from Boss Rush goes back to Combat & Gameplay in place, RB returns
  Open("boss rush");Change(kBossRushRow,0);CHECK(hf::posted==rmb::OpenBossRush&&g_rematchPage&&g_hostTab==kBossRushRow&&CurrentTab()==kBossRushRow&&!HasSubTabs());
  hf::Complete(true);CHECK(RefreshRematchHost(Now()));
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Boss Rush]"));
  g_pressed=N_TAB_PREV;OnPresentImpl();CHECK(g_rematchPage&&g_hostTab!=kBossRushRow);
  {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int pi=0,si=0;ActivePackSub(p,n,pi,si);CHECK(p[pi].label=="Combat & Gameplay");}
  hf::Complete(true);CHECK(RefreshRematchHost(Now()));
  g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_rematchPage&&g_hostTab==kBossRushRow&&(hf::posted==rmb::ResumeBossRush||hf::posted==rmb::OpenBossRush));
  Close("boss rush");
  // TabOrder puts it first; TabHidden takes it off the strip but the Mod Menu page still lists it
  g_cfg.tabOrder="Boss Rush|Mods";CHECK(labels(false).front()=="Boss Rush");
  g_cfg.tabOrder.clear();g_cfg.tabHidden="boss rush";CHECK(at(labels(false),"Boss Rush")<0&&at(labels(true),"Boss Rush")>=0);
  g_cfg.tabHidden.clear();
  // no Nioh3BossRematch session: no Boss Rush tab
  g_rematchSession=0;CHECK(at(labels(true),"Boss Rush")<0);g_rematchSession=7;}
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
  CHECK(fi>=0&&modtabs::g_names.size()==17&&modtabs::g_vers[fi]=="0.3"&&modtabs::g_disp[fi]=="Foo Mod");
  {int si=-1,ci=-1,hi=-1;for(int i=0;i<(int)modtabs::g_names.size();++i){if(modtabs::g_names[i]=="StyleMeter")si=i;if(modtabs::g_names[i]=="CamKi")ci=i;if(modtabs::g_names[i]=="DarkRealm")hi=i;}
   CHECK(si>=0&&std::string(modtabs::Disp(si))=="Style Meter"&&ci>=0&&std::string(modtabs::Disp(ci))=="Camera Customization"&&hi<0);}
  Change(kModsOnFirst+fi,-1);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==0&&modtabs::g_on[fi]==0);
  Change(kModsOnFirst+fi,0);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==1);
  g_sel=kModsOnFirst;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&FindSub("Nioh 3 Engine Fix")>=0&&FindSub("QoL & Visuals")>=0&&Find("Camera Customization")>=0&&Find("StyleMeter")<0);
  g_sel=kModsOnFirst+fi;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&Find("Foo Mod")>=0&&Find("0.3")>=0&&FindSub("Restart")>=0);
  // human 2026-12-19: the Mods page is the meters' only on/off. Style Meter not loaded in this test: "not loaded", a toggle writes [Mods] only
  {int si=-1;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="StyleMeter")si=i;
   CHECK(si>=0&&MeterModsRow(si)&&!MeterLoaded(si)&&MeterSetOn(si,-2)==-1&&!MeterModsRow(fi));
   g_sel=kModsOnFirst+si;modtabs::g_note[0]=0;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(FindSub("not loaded")>=0);CHECK(FindSub("Mod Forge")>=0);
   Change(kModsOnFirst+si,-1);CHECK(GetPrivateProfileIntW(L"Mods",L"StyleMeter",-1,(d+L"Nioh3Engine.ini").c_str())==0&&strstr(modtabs::g_note,"not loaded this session"));
   Change(kModsOnFirst+si,1);CHECK(GetPrivateProfileIntW(L"Mods",L"StyleMeter",-1,(d+L"Nioh3Engine.ini").c_str())==1&&strstr(modtabs::g_note,"It loads at the next start"));}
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
 {// grouped Outfits tab: Full sets, then Head .. Legs (pieces + Original), then Other; A folds a section; long lists keep the selection
  Open("outfits");EnterPage(pOutfits);CHECK(g_pages.page==pOutfits);
  const char* tsv="outfit\talice\tAlice\tF\tr\t\t0df9:11111111,2b2f:22222222\tlooks-checked\t\n"
                  "outfit\tyorha\tYoRHa\tFM\tr\t\t2b2f:33333333,09a9:44444444\tlooks-checked\t\n"
                  "outfit\told\tOld\tF\tr\t1:0df9\n";  // an older line: no look column -> Other
  outfits::g_count=outfits::ParseList(tsv,outfits::g_list,outfits::kMaxOutfits,&outfits::g_unsafe);
  int rows[kMenuRowCap];int n=PageRows(rows,true);
  CHECK(outfits::g_count==3&&n==4+3+4+2+2+3+2);
  CHECK(rows[0]==kOutfitSecFirst&&rows[1]==kOutfitRowFirst&&rows[2]==kOutfitRowFirst+1&&rows[3]==kOutfitOrigRow&&rows[4]==kOutfitSecFirst+1&&
        rows[5]==kOutfitPieceFirst&&rows[6]==kOutfitSlotOrigFirst&&rows[n-1]==kOutfitPieceFirst+5*kOutfitRowMax+2);
  g_sel=rows[0];osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);
  CHECK(FindSub("Full sets (2)")>=0&&FindSub("Alice (2 pieces)")>=0&&FindSub("Alice - Head")>=0&&FindSub("YoRHa - Body")>=0&&FindSub("Alice - Body")>=0&&
        FindSub("Original look (every piece)")>=0&&FindSub("Arms (0)")>=0&&FindSub("rows 1-")>=0);
  g_sel=rows[n-1];osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);  // the list scrolls to the last row
  CHECK(FindSub("YoRHa - Legs")>=0&&FindSub("Original Legs")>=0&&FindSub("Other (1)")>=0&&Find("Old")>=0);
  g_sel=rows[0];
  Move(1);CHECK(g_sel==kOutfitRowFirst);
  Change(kOutfitSecFirst,0);CHECK(outfits::g_collapsed[0]&&PageRows(rows,true)==n-3&&rows[1]==kOutfitSecFirst+1);
  Change(kOutfitSecFirst,1);CHECK(!outfits::g_collapsed[0]&&PageRows(rows,true)==n);
  Change(kOutfitSecFirst,-1);CHECK(outfits::g_collapsed[0]);Change(kOutfitSecFirst,0);CHECK(!outfits::g_collapsed[0]);
  // picks without the game's tables / not offered / unchecked: refused, nothing queued, no crash
  Change(kOutfitPieceFirst+1*kOutfitRowMax+1,0);CHECK(outfits::g_pending==0&&strstr(outfits::g_status,"item tables were not found"));
  Change(kOutfitPieceFirst+2*kOutfitRowMax+0,0);CHECK(outfits::g_pending==0&&strstr(outfits::g_status,"did not offer"));
  Change(kOutfitPieceFirst+5*kOutfitRowMax+2,0);CHECK(outfits::g_pending==0&&strstr(outfits::g_status,"start Nioh 3 Mod Forge"));
  Change(kOutfitRowFirst+1,0);CHECK(outfits::g_pending==0);
  Change(kOutfitSlotOrigFirst+1,0);CHECK(outfits::g_pending==1);outfits::Drop("");CHECK(outfits::g_pending==0&&outfits::g_queue.n==0);
  // 24 outfits x 5 pieces would pass the 128 drawn rows: only the selection's section stays open
  std::string big;for(int i=0;i<outfits::kMaxOutfits;++i)big+="outfit\ts"+std::to_string(i)+"\tS"+std::to_string(i)+"\tF\tr\t\t0df9:1,2b2f:2,07b7:3,403b:4,09a9:5\tlooks-checked\t\n";
  outfits::g_count=outfits::ParseList(big.c_str(),outfits::g_list,outfits::kMaxOutfits,&outfits::g_unsafe);
  g_sel=kOutfitSecFirst+3;n=PageRows(rows,true);CHECK(outfits::g_count==24&&n==6+25);
  g_sel=kOutfitPieceFirst+2*kOutfitRowMax+23;n=PageRows(rows,true);bool has=false;for(int i=0;i<n;++i)has|=rows[i]==g_sel;CHECK(has&&n==31);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(Find("S23 - Arms")>=0);
  Move(1);CHECK(g_sel==kOutfitSlotOrigFirst+2);Move(1);CHECK(g_sel==kOutfitSecFirst+4);Move(1);CHECK(g_sel==kOutfitPieceFirst+3*kOutfitRowMax);
  outfits::g_count=0;Close("outfits");}
  puts("PASS: tab bar row on flat and hosted pages, current tab bracketed in gold, LB/RB order, overflow window with < > markers");
}
