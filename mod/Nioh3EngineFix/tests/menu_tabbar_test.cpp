#include <algorithm>
#include <vector>
// page sections: the fake section (fake_section.c) owns [General] FullRate120 in this test
#define N3_SECTIONS_TEST_OWNED {"General", "FullRate120", 1},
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
// the GameState tool's section: one row, edited in the ini only (the real one: mod/tools/gamestate, tested there)
namespace gsrow {
using namespace menu;
int Count(uint32_t* n){*n=1;return N3SEC_OK;}
int Row(uint32_t i,N3SectionRow* o,uint32_t){if(i)return N3SEC_NO_ROW;o->key=1;snprintf(o->label,sizeof o->label,"Pause hint flags");snprintf(o->anchor,sizeof o->anchor,"Menu.PauseHintFlags");return N3SEC_OK;}
int Change(uint32_t,int32_t,char*,uint32_t){return N3SEC_OK;}
const N3SectionProvider provider={N3_SVC_HDR(N3SectionProvider,N3_SECTIONS_VERSION),"GameState","EngineFix.Game",N3SEC_CAP_STAYS,0,Count,Row,Change,nullptr};}
// a mod's section with 200 rows, built like any v3 provider
namespace bigsec {
using namespace menu;
int g_on[200],g_off=0,g_commits=0;
int Count(uint32_t* n){*n=200;return N3SEC_OK;}
int Row(uint32_t i,N3SectionRow* o,uint32_t bytes){
 if(i>=200||bytes<sizeof(N3SectionRowV3))return N3SEC_BAD_ARG;
 o->key=i+1;o->flags=N3SEC_ROW_RESET|((int)i+1==g_off?N3SEC_ROW_DISABLED:0u);
 snprintf(o->label,sizeof o->label,"new row %u",i+1);snprintf(o->value,sizeof o->value,"%s",g_on[i]?"ON":"OFF");snprintf(o->what,sizeof o->what,"short");
 auto* w=reinterpret_cast<N3SectionRowV3*>(o);w->kind=N3SEC_KIND_SWITCH;snprintf(w->raw,sizeof w->raw,"%d",g_on[i]);return N3SEC_OK;}
int Change(uint32_t k,int32_t,char*,uint32_t){if(!k||k>200)return N3SEC_NO_ROW;g_on[k-1]^=1;return N3SEC_OK;}
int Help(uint32_t k,N3SectionHelp* h,uint32_t){snprintf(h->what,sizeof h->what,"long help %u",k);return N3SEC_OK;}
int Set(uint32_t k,const char* raw,char*,uint32_t){if(strcmp(raw,"0")&&strcmp(raw,"1"))return N3SEC_BAD_ARG;g_on[k-1]=raw[0]=='1';return N3SEC_OK;}
int Commit(){++g_commits;return N3SEC_OK;}
const N3SectionProvider kTable={N3_SVC_HDR(N3SectionProvider,N3_SECTIONS_VERSION),"NewMod","EngineFix.Game",N3SEC_CAP_LARGE,0,Count,Row,Change,nullptr,nullptr,Help,nullptr,Set,Commit,nullptr,nullptr};
}
// one row of the loader's module table
namespace modrows {
N3ModuleInfo row={sizeof(N3ModuleInfo),N3MOD_KIND_MOD,0,N3MOD_FAILED,0,0,nullptr,"","",L"",L"",L"",L"",L"",0,0,"",0,0};
int32_t Count(){return 1;}
const N3ModuleInfo* Get(int32_t i,uint32_t need){return i==0&&need<=sizeof row?&row:nullptr;}
const N3ModulesApi table={N3_SVC_HDR(N3ModulesApi,N3_MODULES_VERSION),Count,Get};
}
int main() {
 using namespace menu;
 // both packs on, as in a default install (pack off = its tab gone, menu/actions.h QolPackOn / HudPackOn)
 for(const char* key:{"GameMenuRepeat","InputDisplay"})places::Own(places::Row("Menu",key)).text="1";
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
  CHECK(Arrange(L,5,"","","Menu",false,ix)==5&&ix[0]==0&&ix[1]==1&&ix[2]==2&&ix[3]==3&&ix[4]==4);
  // saved order first (unknown "Gone" skipped); the rest keep their place after their default predecessor
  CHECK(Arrange(L,5,"Outfits|Mods|Gone","","Menu",false,ix)==5&&ix[0]==3&&ix[1]==4&&ix[2]==0&&ix[3]==1&&ix[4]==2);
  CHECK(Arrange(L,5,"","Optimize|menu","Menu",false,ix)==4&&ix[0]==0&&ix[1]==1&&ix[2]==3&&ix[3]==4);  // Menu can't be hidden
  CHECK(Arrange(L,5,"","Optimize","Menu",true,ix)==5);
  CHECK(Split(" a | b||A |")==std::vector<std::string>({"a","b"})&&Join({"a","x|y","b"})=="a|b");
  CHECK(Move({"a","b","c"},"c",1)=="a|b|c"&&Move({"a","b","c"},"b",-1)=="b|a|c"&&Move({"a","b","c"},"a",-1)=="a|b|c");
  CHECK(Toggle("","Menu","Menu")==""&&Toggle("x","Menu","Menu")=="x"&&Toggle("x","y","Menu")=="x|y"&&Toggle("x|y","X","Menu")=="y");
  CHECK(Hidden("Hotkeys","hotkeys","Menu")&&!Hidden("Menu","Menu","Menu"));
  CHECK(Rename("Mods|combat & practice|Saves","Combat & Practice","Combat & Gameplay")=="Mods|Combat & Gameplay|Saves");
  CHECK(Rename("Combat & Practice|Combat & Gameplay","Combat & Practice","Combat & Gameplay")=="Combat & Gameplay"&&Rename("","a","b")=="");
  // the renames so far: Modes takes the place of the first of its two old tabs, and is hidden only when both were
  CHECK(CarryOver("Training|Mods|HUD & Meters|Bosses|Combat & Practice",false,modtabs::g_data.Renamed())=="Modes|Mods|Overlays|Combat & Gameplay");
  CHECK(CarryOver("hud & meters|Bosses|Training",true,modtabs::g_data.Renamed())=="Overlays|Modes"&&CarryOver("Bosses|Saves",true,modtabs::g_data.Renamed())=="Saves"&&CarryOver("Modes|Saves",true,modtabs::g_data.Renamed())=="Modes|Saves"&&CarryOver("",true,modtabs::g_data.Renamed())=="");}
 SavesTab(true);g_disabled=0;g_rematchSession=0;g_cfg.layout=0;g_rematchPage=false;
 Open("tabbar");CHECK(g_pages.page==pModsList&&CurrentTab()==kModsTabRow&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();CHECK(DrawImpl(1920,1080)>0);
 // Row 1 order: Mods -> Menu -> Engine Fix -> Report & Notes -> Hotkeys -> QoL & Visuals -> Overlays -> Saves (no Home, no separate Notes tab)
 CHECK(CurrentIs("[Mods]")&&Find(" Home ")<0&&Find("[Home]")<0&&Find(" Notes ")<0&&Find(" Menu ")>=0&&Find(" Engine Fix ")>=0&&Find(" Report & Notes ")>=0&&Find(" Hotkeys ")>=0&&Find(" QoL & Visuals ")>=0);
 CHECK((osd::drawnTextColor[Find(" Menu ")]&0xFFFFFFu)==(cGray&0xFFFFFFu));
 CHECK(osd::drawnTextX[FindTab("[Mods]")]<osd::drawnTextX[Find(" Menu ")]&&osd::drawnTextX[Find(" Menu ")]<osd::drawnTextX[Find(" Engine Fix ")]&&osd::drawnTextX[Find(" Engine Fix ")]<osd::drawnTextX[Find(" Report & Notes ")]);
 CHECK(osd::drawnTextY[FindTab("[Mods]")]>osd::drawnTextY[0]);
 // RB -> Menu (1-level)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kMenuLayoutTabRow&&g_pages.page==pMenuLayout&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Menu]")&&FindSub("Menu side / dock")>=0&&FindSub("84 cols")>=0);
 // RB -> Engine Fix (2-level: Main, Advanced)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSettings&&HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();DrawImpl(1920,1080);
 CHECK(CurrentIs("[Engine Fix]")&&SubIs("[Main]")&&Find(" Advanced ")>=0&&Find(" CPU ")<0);
 CHECK(osd::drawnTextY[Find(" Advanced ")]>osd::drawnTextY[FindTab("[Engine Fix]")]);
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pAdvanced);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Engine Fix]")&&SubIs("[Advanced]")&&Find(" Main ")>=0);
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_pages.page==pSettings);
 // RB -> Report & Notes (merged Report / Patch Notes sub-tabs!)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kReportTabRow&&g_pages.page==pReportTab&&HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Report & Notes]")&&SubIs("[Report]")&&Find(" Patch Notes ")>=0&&FindSub("Report a problem")>=0&&FindSub("Share data")>=0);
 g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kPatchNotesRow&&g_pages.page==pPatchNotes);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Report & Notes]")&&SubIs("[Patch Notes]")&&Find(" Report ")>=0);
 // RB -> Hotkeys (active hotkeys grouped by mod)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kHotkeysTabRow&&g_pages.page==pHotkeys&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Hotkeys]")&&FindSub("Mod Menu")>=0&&FindSub("Open in-game Mod Menu")>=0);
 // RB -> QoL & Visuals (QoL / Particles; Camera and Color Filter only with CamKi / Color Filters: their own pages, checked below)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pQolGeneral&&CurrentTab()==kQolTabRow);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[QoL & Visuals]")&&SubIs("[QoL]")&&Find(" Camera ")<0&&Find(" Color Filter ")<0&&FindSub("Skip load tip")<0&&Find(" Particles ")>=0);  // no Skip Load Prompt mod here = no row (with it: below)
 // LT/RT walk the QoL & Visuals sub-tabs; Outfits is no longer one of them (test8: its own top tab)
 for(int i=0;i<8&&CurrentTab()!=kQolTabRow;++i){g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(CurrentTab()!=kOutfitsTabRow);}
 // no Outfits mod here: no Outfits tab, the next one follows (with it: the Nioh3Outfits block below)
 // RB -> HUD & Overlays (Controller, Input Display, FPS, Game HUD)
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pOvController);  // no Frame Meter mod here: no Frame Meter sub-tab
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1280,720);CHECK(CurrentIs("[HUD & Overlays]")&&SubIs("[Controller]")&&Find(" Frame Meter ")<0&&Find(" FPS ")>=0&&Find(" Game HUD ")>=0);
 // RB -> Saves -> wraps back to Mods
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kSavesTabRow&&!HasSubTabs());
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Saves]"));
 g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(CurrentTab()==kModsTabRow&&g_pages.page==pModsList);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Mods]")&&FindSub("Nioh 3 Engine Fix")>=0&&FindSub("QoL & Visuals")>=0&&FindSub("Camera Customization")>=0);
 // Full lap in both directions visits every PackTab once and returns; Saves hidden when locked
 for(int allowed=0;allowed<2;++allowed){SavesTab(allowed!=0);EnterFirstTab();
  PackTab packs[kMaxPacks];const int n=BuildPackTabs(packs,kMaxPacks);CHECK(n>=6);
  bool hasSaves=false;for(int i=0;i<n;++i)hasSaves|=packs[i].label=="Saves";CHECK(hasSaves==(allowed!=0));
  for(int dirn=0;dirn<2;++dirn){int visited[kMaxPacks]={};
   for(int i=0;i<n;++i){g_pressed=dirn?N_TAB_PREV:N_TAB_NEXT;OnPresentImpl();
    int pi=0,si=0;ActivePackSub(packs,n,pi,si);++visited[pi];
    CHECK(pi==(dirn?(n-1-i)%n:(i+1)%n));
    char want[40];snprintf(want,sizeof want,"[%s]",packs[pi].label.c_str());
    osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs(want));}
   for(int j=0;j<n;++j)CHECK(visited[j]==1);CHECK(g_pages.page==pModsList);}}
 SavesTab(true);
 // test8: the Mod Menu page reorders / hides top tabs live (Left/Right = earlier/later, A = hide/show, reset row)
 {g_cfg.tabOrder.clear();g_cfg.tabHidden.clear();EnterFirstTab();
  auto labels=[](bool all){PackTab p[kMaxPacks];const int n=all?BuildAllPackTabs(p,kMaxPacks):BuildPackTabs(p,kMaxPacks);std::vector<std::string> v;for(int i=0;i<n;++i)v.push_back(p[i].label);return v;};
  auto at=[&](const char* l){const auto v=labels(true);for(size_t i=0;i<v.size();++i)if(v[i]==l)return (int)i;return -1;};
  const auto def=labels(true);CHECK(def.size()>=8&&def[0]=="Mods"&&at("Outfits")<0&&at("HUD & Overlays")==at("QoL & Visuals")+1&&at("Saves")==(int)def.size()-1);
  g_pages.Reset();EnterPage(pMenuLayout);
  int rows[kMenuRowCap];const int nr=PageRows(rows,true);int tabRows=0;bool reset=false;
  for(int i=0;i<nr;++i){tabRows+=rows[i]>=kTabOrderRowFirst&&rows[i]<kTabOrderRowFirst+kTabOrderRowMax;reset|=rows[i]==kTabOrderResetRow;}
  CHECK(tabRows==(int)def.size()&&reset);
  g_sel=kTabOrderRowFirst+at("Saves");
  osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("Top tabs")>=0&&FindSub(". Saves")>=0&&FindSub("always shown")>=0);
  for(int i=at("Saves");i>0;--i){Change(kTabOrderRowFirst+i,-1);CHECK(g_sel==kTabOrderRowFirst+i-1);}
  Change(kTabOrderRowFirst,-1);  // already first: stays
  auto vis=labels(false);CHECK(vis[0]=="Saves"&&vis[1]=="Mods"&&vis.size()==def.size()&&g_cfg.tabOrder.rfind("Saves|Mods|Menu",0)==0);
  Change(kTabOrderRowFirst+at("Saves"),1);vis=labels(false);CHECK(vis[0]=="Mods"&&vis[1]=="Saves");
  Change(kTabOrderRowFirst+at("Saves"),-1);
  // the menu opens on the player's first tab; the strip draws it first and current
  EnterFirstTab();CHECK(CurrentTab()==kSavesTabRow);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();DrawImpl(1920,1080);
  CHECK(CurrentIs("[Saves]")&&Find(" Mods ")>=0&&osd::drawnTextX[FindTab("[Saves]")]<osd::drawnTextX[Find(" Mods ")]);
  // hide Hotkeys and Mods; Menu refuses to hide
  CloseRematchHostPage();g_pages.Reset();EnterPage(pMenuLayout);
  Change(kTabOrderRowFirst+at("Hotkeys"),0);Change(kTabOrderRowFirst+at("Mods"),0);Change(kTabOrderRowFirst+at("Menu"),0);
  vis=labels(false);CHECK(vis.size()==def.size()-2&&labels(true).size()==def.size());
  for(const auto& v:vis)CHECK(v!="Hotkeys"&&v!="Mods");
  bool hasMenu=false;for(const auto& v:vis)hasMenu|=v=="Menu";CHECK(hasMenu&&g_cfg.tabHidden=="Hotkeys|Mods");
  g_sel=kTabOrderRowFirst+at("Hotkeys");osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(FindSub("hidden")>=0);
  // RB lap: every shown tab once, hidden ones never
  {EnterFirstTab();PackTab packs[kMaxPacks];const int n=BuildPackTabs(packs,kMaxPacks);int visited[kMaxPacks]={};
   for(int i=0;i<n;++i){g_pressed=N_TAB_NEXT;OnPresentImpl();int pi=0,si=0;ActivePackSub(packs,n,pi,si);++visited[pi];
    CHECK(CurrentTab()!=kHotkeysTabRow&&CurrentTab()!=kModsTabRow);}
   for(int j=0;j<n;++j)CHECK(visited[j]==1);CHECK(CurrentTab()==kSavesTabRow);}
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
 // From here on Engine Fix's own rows are there too (its section, src/ef_rows.h): the CPU page has no others
 CHECK(host_fixture::Core()&&EngineFixRowsUp());
 {g_cfg.rememberPos=1;g_spot=MenuSpot{};g_cfg.tabOrder.clear();g_cfg.tabHidden.clear();SavesTab(true);
  auto reopen=[](){g_toggleSrc=1;g_toggleAt=(LONG64)Now();g_toggleReq=1;OnPresentImpl();};  // the real open shortcut path
  reopen();CHECK(g_open&&CurrentTab()==kModsTabRow);  // first open of the session
  g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_pages.page==pAdvanced);
  int rows[kMenuRowCap];int nr=PageRows(rows,true);CHECK(nr>=3);g_sel=rows[2];const int cpuSel=g_sel;
  reopen();CHECK(!g_open);reopen();CHECK(g_open&&g_pages.page==pAdvanced&&g_sel==cpuSel&&CurrentTab()==kPageRow+pAdvanced);
  osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);CHECK(CurrentIs("[Engine Fix]")&&SubIs("[Advanced]"));
  // a row deep in the Mod Menu page
  OpenTabDest(kMenuLayoutTabRow,"t");g_sel=kTabOrderRowFirst+3;Close("t");Open("t");CHECK(g_pages.page==pMenuLayout&&g_sel==kTabOrderRowFirst+3);
  // a deeper page of a tab (Patch Notes -> one release)
  OpenTabDest(kPatchNotesRow,"t");nr=PageRows(rows,true);int rel=-1;for(int i=0;i<nr;++i)if(rows[i]>=kPatchRelFirst&&rows[i]<kPatchRelFirst+kPatchRelMax){rel=rows[i];break;}
  CHECK(rel>=0);g_sel=rel;Change(rel,0);CHECK(g_pages.page==pPatchRelease);const int depth=g_pages.depth;
  Close("t");Open("t");CHECK(g_pages.page==pPatchRelease&&g_pages.depth==depth&&CurrentTab()==kPatchNotesRow);
  // the remembered tab is gone now -> the first tab
  OpenTabDest(kSavesTabRow,"t");CHECK(CurrentTab()==kSavesTabRow);Close("t");SavesTab(false);Open("t");CHECK(CurrentTab()==kModsTabRow);SavesTab(true);
  OpenTabDest(kHotkeysTabRow,"t");Close("t");g_cfg.tabHidden="Hotkeys";Open("t");CHECK(CurrentTab()==kModsTabRow);g_cfg.tabHidden.clear();
  g_spot.valid=true;g_spot.hosted=true;g_spot.dest=kPracticeRow;g_rematchSession=0;Close("t");g_spot.dest=kPracticeRow;g_spot.hosted=true;
  Open("t");CHECK(CurrentTab()==kModsTabRow&&!g_rematchPage);  // Combat & Gameplay outside Training
  // custom order: the first open lands on the player's first tab
  Close("t");g_spot=MenuSpot{};g_cfg.tabOrder="Saves|Mods";Open("t");CHECK(CurrentTab()==kSavesTabRow);
  {PackTab pk[kMaxPacks];BuildPackTabs(pk,kMaxPacks);g_pressed=N_TAB_NEXT;OnPresentImpl();const int second=CurrentTab();
   bool inSecond=false;for(int j=0;j<pk[1].subCount;++j)inSecond|=pk[1].subs[j]==second;CHECK(inSecond&&second!=kSavesTabRow);
   Close("t");Open("t");CHECK(CurrentTab()==second);}  // reopen: where it was
  // RememberPosition=0: always the first tab
  g_cfg.rememberPos=0;OpenTabDest(kHotkeysTabRow,"t");Close("t");Open("t");CHECK(CurrentTab()==kSavesTabRow);
  Close("t");g_cfg.tabOrder.clear();g_cfg.rememberPos=0;g_spot=MenuSpot{};}
 // Hosted Training pack: front page, Boss Practice, Player + pixel-identical flat/Waiting/hosted layout
 namespace hf = host_fixture;
 hf::view={};hf::view.size=sizeof(hf::view);hf::view.version=rmb::kVersion;
 hf::view.session=7;hf::view.generation=1;hf::view.flags=rmb::HostedReady;hf::view.workerTickMs=Now();
 hf::There(true);
 Open("hosted tabbar");
 // Jump to Optimize (2-level flat pack) so we compare 2-level flat vs 2-level Waiting vs 2-level hosted pixel-for-pixel!
 g_pressed=N_TAB_NEXT;OnPresentImpl();g_pressed=N_TAB_NEXT;OnPresentImpl();CHECK(g_pages.page==pSettings);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawImpl(1920,1080)>0);
 CHECK(CurrentIs("[Engine Fix]")&&Find(" Mods ")>=0&&Find(" Menu ")>=0&&Find(" Report & Notes ")>=0&&Find(" Hotkeys ")>=0&&Find(" QoL & Visuals ")>=0);
 // Row 1 has [LB]..[RB] badges reserving 4 cols on left, so first tab is shifted right of tx; both flat and hosted match identically!
 const float flatTabX=osd::drawnTextX[Find(" Mods ")], flatTabY=osd::drawnTextY[FindTab("[Engine Fix]")];
 const float flatSubX=osd::drawnTextX[FindTab("[Main]")], flatSubY=osd::drawnTextY[FindTab("[Main]")];
 CHECK(flatTabX==flatSubX);  // Row 1 [LB] and Row 2 [LT] align both strips on the exact same inner column!
 const float flatTitleY=osd::drawnTextY[0], flatFooterY=osd::drawnTextY[Find("Switch tab")];
 // 2.0.28: Training's tabs are its own Page Providers (page.Training / page.Training.Player, F-tr): a v4 Core + Training's pages
 // from here on (the own-tab block below uses the same Core.dll)
 {wchar_t me[MAX_PATH];GetModuleFileNameW(nullptr,me,MAX_PATH);std::wstring ex(me);ex.resize(ex.rfind(L'\\')+1);
  CopyFileW((ex+L"fake_core.dll").c_str(),(ex+L"Core.dll").c_str(),FALSE);CHECK(LoadLibraryW((ex+L"Core.dll").c_str())!=nullptr&&NIOH3_CORE_HAS_V4(CoreApi()));
  const HMODULE tp=LoadLibraryW((ex+L"fake_training_pages.dll").c_str());
  CHECK(tp&&((int(*)(const Nioh3CoreApi*))GetProcAddress(tp,"Nioh3Mod_Init"))(CoreApi())==1);}
 CHECK(SlotRoute(pageroute::SlotOfSvc("page.Training"))==pageroute::kProvider&&SlotRoute(pageroute::SlotOfSvc("page.Training.Player"))==pageroute::kProvider);
 Change(kPracticeRow,0);CHECK(g_activeHost==pageroute::SlotOfSvc("page.Training"));
 // Waiting state keeps exact same Pack + Sub-Tab + Footer coordinates (zero flash/jump!)
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 const int waitLead = FindLead();
 CHECK(CurrentIs("[Game Modes]")&&SubIs("[Training]")&&Find(" Bosses ")<0&&Find(" Boss Practice ")<0&&Find(" Boss Match ")<0&&Find(" Player ")>=0);
 CHECK(waitLead>=0&&osd::drawnTextX[waitLead]==flatTabX&&osd::drawnTextY[waitLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 hf::Complete(true);CHECK(RefreshRematchHost(Now())&&g_rematchPage);
 osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnRects.clear();
 CHECK(DrawRematchHost(1920,1080)>0);
 CHECK(CurrentIs("[Game Modes]")&&SubIs("[Training]")&&Find(" Player ")>=0);
 const int hostLead = FindLead();
 CHECK(hostLead>=0&&osd::drawnTextX[hostLead]==flatTabX&&osd::drawnTextY[hostLead]==flatTabY&&osd::drawnTextY[FindTab("[Training]")]==flatSubY);
 CHECK(osd::drawnTextY[0]==flatTitleY&&osd::drawnTextY[Find("Switch tab")]==flatFooterY);
 // LT inside hosted Training goes to the page before it in the Game Modes tab
 hf::view.workerTickMs=Now();  // the fake page's heartbeat: a busy PC may have spent 1.5 s since Complete
 g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_rematchPage&&g_hostTab==kBossRushRow);
 CHECK(OpenTabDest(kRematchRow,"t")&&g_rematchPage&&g_hostTab==kRematchRow);
 hf::Complete(true);CHECK(RefreshRematchHost(Now()));
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Game Modes]")&&SubIs("[Boss Rush]"));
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
 osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1280,720)>0&&CurrentIs("[Game Modes]")&&SubIs("[Boss Rush]"));
 Close("hosted tabbar");
 // TASK #197309: a Mods/Foo/manifest.ini in a fake game folder becomes its own tab; rows read / write Foo.ini; [MenuNames] renames it
 {wchar_t tmp[MAX_PATH];GetTempPathW(MAX_PATH,tmp);std::wstring d=std::wstring(tmp)+L"n3modtabs_test-"+std::to_wstring(GetCurrentProcessId())+L"\\";
  CreateDirectoryW(d.c_str(),nullptr);CreateDirectoryW((d+L"Mods").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\Foo").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\Bad").c_str(),nullptr);CreateDirectoryW((d+L"Mods\\StyleMeter").c_str(),nullptr);
  DeleteFileW((d+L"Mods\\Foo\\Foo.ini").c_str());DeleteFileW((d+L"Nioh3Engine.ini").c_str());
  // GH #324 block below leaves loader-folder files; an interrupted earlier run must not add tabs to this check
  for(const wchar_t* f:{L"update/Nioh3SkillMod.asi",L"scripts/Nioh3SkillMod.asi",L"Nioh3SkillMod/SkillMod.yaml",L"scripts/Other.asi",L"scripts/Other.ini",L"update/Nioh3EngineFix.asi"})DeleteFileW((d+f).c_str());
  RemoveDirectoryW((d+L"update").c_str());RemoveDirectoryW((d+L"scripts").c_str());RemoveDirectoryW((d+L"Nioh3SkillMod").c_str());
  // 2.0.28 own-tab block below: its manifests and stand-in DLLs must not leak into this check after an interrupted run
  for(const wchar_t* f:{L"Mods\\DpsMeter\\manifest.ini",L"Mods\\CombatFlow\\manifest.ini",L"Mods\\BossRush\\manifest.ini",L"Mods\\Outfits\\manifest.ini",L"Nioh3Outfits.dll",L"Nioh3Training.dll",L"Nioh3StyleMeter.dll",L"Nioh3CombatFlow.dll",L"Nioh3BossRush.dll"})DeleteFileW((d+f).c_str());
  for(const wchar_t* m:{L"LiveA",L"PlainB",L"DupC",L"Another"}){DeleteFileW((d+L"Mods\\"+m+L"\\manifest.ini").c_str());RemoveDirectoryW((d+L"Mods\\"+m).c_str());}
  auto put=[](const std::wstring& p,const char* s){FILE* f=nullptr;if(_wfopen_s(&f,p.c_str(),L"wb")||!f)return false;fputs(s,f);fclose(f);return true;};
  CHECK(put(d+L"Mods\\Foo\\manifest.ini","[Mod]\nName=Foo\nVersion=0.3\nDll=Foo.dll\nDisplayName=Foo Mod\nTab=Foo Tab\n[Row]\nType=toggle\nLabel=Foo on\nSection=Foo\nKey=On\nDefault=1\n"
            "[Row]\nType=slider\nLabel=Foo size\nSection=Foo\nKey=Size\nDefault=50\nMin=0\nMax=100\nStep=5\nHelp=How big Foo is.\n"));
  // TASK #197409: a built-in's manifest (no rows: no tab) gives the Mods tab its DisplayName
  CHECK(put(d+L"Mods\\StyleMeter\\manifest.ini","[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\nLiveToggle=1\n"));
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
  CHECK(fi>=0&&modtabs::g_names.size()==sizeof kMods/sizeof *kMods+1&&modtabs::g_vers[fi]=="0.3"&&modtabs::g_disp[fi]=="Foo Mod");  // every mod we ship + Foo
  {int ap=0,pl=0,tk=0,dr=0;for(auto& n:modtabs::g_names){ap+=n=="ArtsProficiency";pl+=n=="PlayerLog";tk+=n=="TokoyamiWatch";dr+=n=="DarkRealm";}CHECK(ap==1&&pl==0&&tk==0&&dr==0);}
  {int si=-1,ci=-1,hi=-1;for(int i=0;i<(int)modtabs::g_names.size();++i){if(modtabs::g_names[i]=="StyleMeter")si=i;if(modtabs::g_names[i]=="CamKi")ci=i;if(modtabs::g_names[i]=="DarkRealm")hi=i;}
   CHECK(si>=0&&std::string(modtabs::Disp(si))=="Style Meter"&&ci>=0&&std::string(modtabs::Disp(ci))=="Camera Customization"&&hi<0);}
  Change(kModsOnFirst+fi,-1);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==0&&modtabs::g_on[fi]==0);
  Change(kModsOnFirst+fi,0);CHECK(GetPrivateProfileIntW(L"Mods",L"Foo",-1,(d+L"Nioh3Engine.ini").c_str())==1);
  g_sel=kModsOnFirst;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&FindSub("Mod Combos")>=0&&FindSub("Nioh 3 Engine Fix")>=0&&Find("StyleMeter")<0);
  {int ci=-1;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="CamKi")ci=i;
   g_sel=kModsOnFirst+ci;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(FindSub("QoL & Visuals")>=0&&Find("Camera Customization")>=0);}
  g_sel=kModsOnFirst+fi;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(CurrentIs("[Mods]")&&Find("Foo Mod")>=0&&Find("0.3")>=0&&FindSub("Restart")>=0);
  // human 2026-12-19: the Mods page is the meters' only on/off. Style Meter not loaded in this test: "not loaded", a toggle writes [Mods] only
  {int si=-1;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="StyleMeter")si=i;
   CHECK(si>=0&&LiveModRow(si)&&!ModLoaded(si)&&LiveNotLoaded(si)&&!LiveModRow(fi));
   g_sel=kModsOnFirst+si;modtabs::g_note[0]=0;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(FindSub("not loaded")>=0);CHECK(FindSub("Mod Forge")>=0);
   Change(kModsOnFirst+si,-1);CHECK(GetPrivateProfileIntW(L"Mods",L"StyleMeter",-1,(d+L"Nioh3Engine.ini").c_str())==0&&strstr(modtabs::g_note,"not loaded this session"));
   Change(kModsOnFirst+si,1);CHECK(GetPrivateProfileIntW(L"Mods",L"StyleMeter",-1,(d+L"Nioh3Engine.ini").c_str())==1&&strstr(modtabs::g_note,"It loads at the next start"));}
  // 2.0.28 (user, rule 13): Training off leaves Arts Proficiency, Enemy AI, Boss Insert and the Tokoyami Watch / Player Log tools
  // running (nothing follows Training any more); each own row toggles only its own mod; the tools never get a [Mods] key
  {auto ix=[&](const char* n){for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]==n)return i;return -1;};
   auto on=[&](const wchar_t* k){return GetPrivateProfileIntW(L"Mods",k,-1,(d+L"Nioh3Engine.ini").c_str());};
   const int ti=ix("Training"),ai=ix("ArtsProficiency"),ei=ix("EnemyAI"),bi=ix("BossInsert");CHECK(ti>=0&&ai>=0&&ei>=0&&bi>=0&&ix("PlayerLog")<0);
   modtabs::ToggleOn(ti,-1);
   CHECK(on(L"Training")==0&&on(L"DarkRealm")==-1&&on(L"BossInsert")==-1&&on(L"EnemyAI")==-1&&on(L"ArtsProficiency")==-1&&on(L"PlayerLog")==-1&&on(L"TokoyamiWatch")==-1);
   modtabs::ToggleOn(ai,-1);CHECK(on(L"ArtsProficiency")==0&&on(L"PlayerLog")==-1&&on(L"Training")==0&&on(L"TokoyamiWatch")==-1);
   modtabs::ToggleOn(ai,1);CHECK(on(L"ArtsProficiency")==1&&on(L"PlayerLog")==-1&&on(L"Training")==0&&on(L"BossInsert")==-1);
   modtabs::ToggleOn(ei,-1);CHECK(on(L"EnemyAI")==0&&on(L"BossInsert")==-1&&on(L"Training")==0);
   modtabs::ToggleOn(bi,-1);CHECK(on(L"BossInsert")==0&&on(L"EnemyAI")==0&&on(L"Training")==0);
   modtabs::ToggleOn(ti,1);CHECK(on(L"Training")==1&&on(L"BossInsert")==0&&on(L"EnemyAI")==0&&on(L"DarkRealm")==-1&&on(L"ArtsProficiency")==1&&on(L"PlayerLog")==-1&&on(L"TokoyamiWatch")==-1);
   for(const wchar_t* k:{L"Training",L"BossInsert",L"EnemyAI",L"ArtsProficiency"})WritePrivateProfileStringW(L"Mods",k,nullptr,(d+L"Nioh3Engine.ini").c_str());
   modtabs::ReadOn();}
  Close("mod tabs");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
  // Forward compatibility: a manifest key or block from a newer release is skipped (and logged); the mod's tab stays.
  // (Mod combos show only in Mod Forge; the in-game menu draws no combo lines.)
  {wchar_t tmp2[MAX_PATH];GetTempPathW(MAX_PATH,tmp2);const std::wstring c=std::wstring(tmp2)+L"n3futurekey_test-"+std::to_wstring(GetCurrentProcessId())+L"\\";
   for(const wchar_t* sd:{L"",L"Mods",L"Mods\\StyleMeter"})CreateDirectoryW((c+sd).c_str(),nullptr);
   CHECK(put(c+L"Mods\\StyleMeter\\manifest.ini","[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\nTab=Style Meter\nFutureKey=1\n"
             "Combo=BossRush|rank card after a boss fight\n"
             "[Row]\nType=toggle\nLabel=Show on screen\nSection=StyleMeter\nKey=ShowMeter\nDefault=1\n[Future]\nX=1\n"));
   CHECK(put(c+L"Mods\\StyleMeter\\Nioh3StyleMeter.dll","stub"));
   modtabs::g_dirOverride=c;modtabs::g_loaded=false;
   Open("futurekey");
   int tab=-1;for(int i=0;i<modtabs::TabCount();++i)if(modtabs::g_tabs[i].m.name=="StyleMeter")tab=i;
   CHECK(tab>=0&&modtabs::g_tabs[tab].m.ignored.size()==2&&modtabs::g_tabs[tab].m.combos.size()==1);
   g_pages.Reset();g_sel=kModTabFirst+tab;Change(kModTabFirst+tab,0);CHECK(g_pages.page==pModPage);
   g_sel=kModItemFirst;osd::drawnTexts.clear();osd::drawnTextColor.clear();osd::drawnRects.clear();osd::drawnTextX.clear();osd::drawnTextY.clear();osd::drawnTextScale.clear();
   CHECK(DrawImpl(1920,1080)>0&&FindSub("Show on screen")>=0&&FindSub("Boss Rush: rank card")<0);  // no combo line in game
   Close("futurekey");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;}
  // A made-up mod under a made-up heading: its own manifest alone gives it a tab, its place, its name and its help
  {wchar_t tmp2[MAX_PATH];GetTempPathW(MAX_PATH,tmp2);const std::wstring c=std::wstring(tmp2)+L"n3madeup_test-"+std::to_wstring(GetCurrentProcessId())+L"\\";
   for(const wchar_t* sd:{L"",L"Mods",L"Mods\\MadeUp"})CreateDirectoryW((c+sd).c_str(),nullptr);
   const std::string made="[Mod]\nName=MadeUp\nDisplayName=Made up\nDll=MadeUp.dll\nCategory=Fish\n",row="[Row]\nType=page\nLabel=The pond\nShort=Pond\nHelp=All about the pond.\n[Row]\nType=toggle\nLabel=Water\nSection=A\nKey=B\nDefault=1\n";
   CHECK(put(c+L"Mods\\MadeUp\\MadeUp.dll","stub"));
   auto strip=[]{PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);std::vector<std::string> v;for(int i=0;i<n;++i)v.push_back(p[i].label);return v;};
   auto load2=[&](const std::string& text){modtabs::g_dirOverride=c;put(c+L"Mods\\MadeUp\\manifest.ini",text.c_str());modtabs::g_loaded=false;const auto v=strip();for(size_t i=0;i<v.size();++i)if(v[i]=="Fish")return std::make_pair(i?v[i-1]:std::string(),i+1<v.size()?v[i+1]:std::string());return std::make_pair(std::string("none"),std::string());};
   CHECK(load2(made+row).second=="Saves");  // no place said: with the others that are in nobody's list
   CHECK(load2(made+"Groups=QoL & Visuals,Fish\n"+row).first=="QoL & Visuals");  // its own word about it
   Open("made up");const int dest=kModTabFirst;CHECK(OpenTabDest(dest,"t")&&g_pages.page==pModPage&&std::string(TabName(dest)).size()&&std::string(modtabs::GroupOf(0)).size());
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&CurrentIs("[Fish]")&&FindSub("Water")>=0);
   g_pages.Reset();g_sel=kModsTabRow;Change(kModsTabRow,0);for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="MadeUp")g_sel=kModsOnFirst+i;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("Fish")>=0&&FindSub("Made up")>=0);  // the Mods page too
   Close("made up");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;}
  // A mod's own switch on the page of another mod (Key=switch.X, In=page.<that mod>): the switch of the Mods page, with its manifest's words
  {wchar_t tmp2[MAX_PATH];GetTempPathW(MAX_PATH,tmp2);const std::wstring c=std::wstring(tmp2)+L"n3guest_test-"+std::to_wstring(GetCurrentProcessId())+L"\\";
   for(const wchar_t* sd:{L"",L"Mods",L"Mods\\Host",L"Mods\\Guest",L"Mods\\Else"})CreateDirectoryW((c+sd).c_str(),nullptr);
   const std::string sw="[Row]\nType=page\nKey=switch.Guest\nLabel=Guest here\nNote=Goes well with it\nHelp=What the guest does.\nIn=page.Host\n",gm="[Mod]\nName=Guest\nDisplayName=The guest\nDll=Guest.dll\nLiveToggle=1\nCategory=Fish\n";
   CHECK(put(c+L"Mods\\Host\\manifest.ini","[Mod]\nName=Host\nDll=Host.dll\nCategory=Modes\n[Row]\nType=toggle\nLabel=First\nSection=A\nKey=B\nDefault=1\n[Row]\nType=toggle\nLabel=Second\nSection=A\nKey=C\nDefault=1\n"));
   CHECK(put(c+L"Mods\\Else\\manifest.ini","[Mod]\nName=Else\nDll=Else.dll\nCategory=Modes\n[Row]\nType=toggle\nLabel=Other\nSection=A\nKey=B\nDefault=1\n"));
   for(const wchar_t* f:{L"Mods\\Host\\Host.dll",L"Mods\\Else\\Else.dll",L"Mods\\Guest\\Guest.dll"})CHECK(put(c+f,"stub"));
   auto look2=[&](const std::string& text){put(c+L"Mods\\Guest\\manifest.ini",text.c_str());modtabs::g_dirOverride=c;modtabs::g_loaded=false;modtabs::Ensure();};
   auto ix2=[&](const char* n){for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]==n)return i;return -1;};
   auto tab2=[&](const char* n){for(int i=0;i<modtabs::TabCount();++i)if(modtabs::g_tabs[i].m.name==n)return i;return -1;};
   int r[kMenuRowCap];auto rows2=[&](const char* n){g_pages.Reset();Change(kModTabFirst+tab2(n),0);return PageRows(r,true);};
   auto has=[&](int n,int id){int k=0;for(int i=0;i<n;++i)k+=r[i]==id;return k;};
   look2(gm+sw);Open("guest switch");CHECK(tab2("Guest")<0&&tab2("Host")>=0&&tab2("Else")>=0);  // it has no page of its own
   int n=rows2("Else");for(int i=0;i<(int)modtabs::g_names.size();++i)CHECK(has(n,kModsOnFirst+i)==0);
   WritePrivateProfileStringW(L"Mods",L"Guest",L"0",(c+L"Nioh3Engine.ini").c_str());  // changed elsewhere: read again with the page
   n=rows2("Host");const int gi=ix2("Guest"),id=kModsOnFirst+gi;CHECK(gi>=0&&n>3&&r[0]==kModItemFirst&&r[1]==id&&r[2]==kModItemFirst+1&&has(n,id)==1&&!modtabs::g_on[gi]);
   g_sel=id;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("Guest here")>=0&&FindSub("Goes well with it")>=0&&FindSub("What the guest does")>=0&&FindSub("Fish")<0);
   {char w[320],e[320];ExplainSelected(w,e);CHECK(!strcmp(w,"Goes well with it. What the guest does."));}
   {::menu::Row b{};b.id=id;const auto lr=look::FromBody(b);CHECK(lr.kind==N3MU_ROW_SWITCH&&!lr.on&&!(lr.flags&(N3MU_F_CARD|N3MU_F_GROUP_SW))&&(lr.note=="Goes well with it"||lr.note=="Not loaded"));}  // the new look: a plain switch, not a card (its page has no cards to open)
   Change(id,0);CHECK(modtabs::g_on[gi]&&GetPrivateProfileIntW(L"Mods",L"Guest",-1,(c+L"Nioh3Engine.ini").c_str())==1&&g_pages.page==pModPage);
   Change(id,-1);CHECK(!modtabs::g_on[gi]&&GetPrivateProfileIntW(L"Mods",L"Guest",-1,(c+L"Nioh3Engine.ini").c_str())==0);
   g_pages.Reset();Change(kModsTabRow,0);n=PageRows(r,true);CHECK(has(n,id)==1);g_sel=id;{char w[320],e[320];ExplainSelected(w,e);CHECK(!strcmp(w,"Toggle this mod on or off."));}
   {::menu::Row b{};b.id=id;const auto lr=look::FromBody(b);CHECK(lr.kind==N3MU_ROW_GROUP&&(lr.flags&N3MU_F_CARD)&&(lr.flags&N3MU_F_GROUP_SW));}  // the new look: a card there  // the Mods page as ever
   Close("guest switch");
   look2(gm);n=rows2("Host");CHECK(has(n,kModsOnFirst+ix2("Guest"))==0);  // its manifest does not say it
   DeleteFileW((c+L"Mods\\Guest\\Guest.dll").c_str());DeleteFileW((c+L"Mods\\Guest\\manifest.ini").c_str());RemoveDirectoryW((c+L"Mods\\Guest").c_str());
   modtabs::g_loaded=false;modtabs::Ensure();n=rows2("Host");CHECK(ix2("Guest")<0&&r[0]==kModItemFirst&&r[1]==kModItemFirst+1);  // not installed: no row
   g_pages.Reset();modtabs::g_dirOverride.clear();modtabs::g_loaded=false;}
  // 2.0.28 (user rules 2, 12, 13): Style Meter, DPS Meter and Combat Flow each have exactly one settings entry, their own manifest
  // tab, in every Training x Boss Rush case. Their own pages (Best scores, Weapon slots) are Page Providers their DLLs publish
  // ("page.StyleMeter" / "page.CombatFlow", shared/abi/pages_abi.h); EngineFix only draws them, from the mod's own tab.
  {wchar_t me[MAX_PATH];GetModuleFileNameW(nullptr,me,MAX_PATH);std::wstring ex(me);ex.resize(ex.rfind(L'\\')+1);
   const std::wstring repoMod=ex+L"..\\..\\..\\";  // mod/Nioh3EngineFix/build/menutest-menu_tabbar/ -> mod/
   auto copyIn=[&](const wchar_t* folder,const wchar_t* src){CreateDirectoryW((d+L"Mods\\"+folder).c_str(),nullptr);
    return CopyFileW((repoMod+src).c_str(),(d+L"Mods\\"+folder+L"\\manifest.ini").c_str(),FALSE)!=0;};
   CHECK(copyIn(L"StyleMeter",L"stylemeter\\manifest.ini")&&copyIn(L"DpsMeter",L"dpsmeter\\manifest.ini")&&copyIn(L"CombatFlow",L"combatflow\\manifest.ini"));
   auto load=[&](const wchar_t* fake,const wchar_t* as)->HMODULE{const std::wstring to=d+as;return CopyFileW((ex+fake).c_str(),to.c_str(),FALSE)?LoadLibraryW(to.c_str()):nullptr;};
   HMODULE core=GetModuleHandleW(L"Core.dll");CHECK(core&&NIOH3_CORE_HAS_V4(CoreApi()));  // loaded with Training's pages above
   using InitFn=int(*)(const Nioh3CoreApi*);using FlagFn=void(*)(const char*,int);using UnpubFn=void(*)(const char*);
   const FlagFn setFlag=(FlagFn)GetProcAddress(core,"fake_core_set_flag");const UnpubFn unpub=(UnpubFn)GetProcAddress(core,"fake_core_unpublish");CHECK(setFlag&&unpub);
   HMODULE sm=load(L"fake_stylemeter.dll",L"Nioh3StyleMeter.dll"),ew=load(L"fake_combatflow.dll",L"Nioh3CombatFlow.dll"),tr=nullptr;CHECK(sm&&ew);
   CHECK(((InitFn)GetProcAddress(sm,"Nioh3Mod_Init"))(CoreApi())==1&&((InitFn)GetProcAddress(ew,"Nioh3Mod_Init"))(CoreApi())==1);
   // Boss Rush: one page of the Modes tab, drawn by Nioh3BossRush's own providers: its first page ("page.BossRush.Home"), One boss
   // ("page.BossRush.Match", hf) and A run ("page.BossRush"). Rowless manifest: no second "Boss Rush" tab.
   {auto labels=[](bool all){PackTab p[kMaxPacks];const int n=all?BuildAllPackTabs(p,kMaxPacks):BuildPackTabs(p,kMaxPacks);std::vector<std::string> v;for(int i=0;i<n;++i)v.push_back(p[i].label);return v;};
    auto at=[](const std::vector<std::string>& v,const char* l){for(size_t i=0;i<v.size();++i)if(v[i]==l)return (int)i;return -1;};
    auto rushTabs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i){c+=p[i].label=="Boss Rush";for(int j=0;j<p[i].subCount;++j){const int v=p[i].subs[j];c+=v==kBossRushRow;c+=v>=kModTabFirst&&v<kModTabFirst+kModTabMax&&!strcmp(TabName(v),"Boss Rush");}}return c;};
    hf::Gone();g_prov[pageroute::SlotOfSvc("page.BossRush.Home")]={};hf::There();  // (its first page was the fixture's until here) One boss alone, without the first page: no page of the tab
    CHECK(rushTabs()==0&&at(labels(true),"Game Modes")>=0&&SlotRoute(pageroute::SlotOfSvc("page.BossRush.Match"))==pageroute::kProvider);
    CHECK(copyIn(L"BossRush",L"bossrush\\manifest.ini")||put(d+L"Mods\\BossRush\\manifest.ini","[Mod]\nName=BossRush\nDisplayName=Boss Rush\nDll=Nioh3BossRush.dll\nTab=Boss Rush\n"));
    HMODULE rush=load(L"fake_bossrush.dll",L"Nioh3BossRush.dll");CHECK(rush&&((InitFn)GetProcAddress(rush,"Nioh3Mod_Init"))(CoreApi())==1);
    modtabs::g_loaded=false;modtabs::Load();
    CHECK(rushTabs()==1);  // exactly one Boss Rush tab (the rowless manifest adds none)
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="Game Modes"){const int want[]={kBossRushRow,kPracticeRow,kPlayerRow};CHECK(p[i].subCount==3&&!memcmp(p[i].subs,want,sizeof want));}}
    CHECK(IsHostedRow(kBossRushRow)&&IsTabRow(kBossRushRow)&&std::string(TabName(kBossRushRow))=="Boss Rush"&&std::string(TabShort(kBossRushRow))=="Boss Rush");
    {char lab[32];RowLabel(kBossRushRow,lab,sizeof lab);CHECK(std::string(lab)=="Boss Rush");}
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.BossRush.Home"))==pageroute::kProvider);
    for(int row:{kRematchRow,kBossRunRow})CHECK(IsHostedRow(row)&&TabOf(row)==kBossRushRow);  // pages of the tab, not tabs
    // A on the row opens the first page; A there opens A run, B comes back to the first page
    auto frame=[](uint32_t key){for(int i=0;i<3;++i){hf::view.workerTickMs=Now();g_pressed=i?0:key;OnPresentImpl();}};
    Open("boss rush");hf::posted=rmb::OpenMenu;Change(kBossRushRow,0);
    CHECK(g_rematchPage&&g_hostTab==kBossRushRow&&CurrentTab()==kBossRushRow&&HasSubTabs()&&g_activeHost==pageroute::SlotOfSvc("page.BossRush.Home")&&hf::posted==rmb::OpenMenu);
    CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open));
    osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Game Modes]")&&SubIs("[Boss Rush]")&&FindSub("One boss")>=0&&FindSub("A run")>=0);
    CHECK(PostRematchAction(rmb::Down)&&RefreshRematchHost(Now()));frame(N_OK);
    CHECK(g_open&&g_rematchPage&&g_hostTab==kBossRunRow&&CurrentTab()==kBossRushRow&&g_activeHost==pageroute::SlotOfSvc("page.BossRush"));
    osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(RefreshRematchHost(Now())&&DrawRematchHost(1920,1080)>0&&CurrentIs("[Game Modes]")&&SubIs("[Boss Rush]")&&FindSub("Main story")>=0);
    frame(N_BACK);CHECK(g_open&&g_rematchPage&&g_hostTab==kBossRushRow&&g_activeHost==pageroute::SlotOfSvc("page.BossRush.Home"));
    // One boss: the same, and the menu still counts it as the Boss Rush tab
    CHECK(PostRematchAction(rmb::Up)&&RefreshRematchHost(Now()));hf::Complete(false);frame(N_OK);
    CHECK(g_open&&g_rematchPage&&g_hostTab==kRematchRow&&CurrentTab()==kBossRushRow&&g_activeHost==pageroute::SlotOfSvc("page.BossRush.Match"));
    hf::Complete(true);CHECK(RefreshRematchHost(Now()));
        {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int pi=0,si=0;ActivePackSub(p,n,pi,si);CHECK(p[pi].label=="Game Modes");}
    // LT leaves the tab, RT comes back to the page that was open in it (heartbeat first: a busy PC may have spent 1.5 s since the last one)
    hf::view.workerTickMs=Now();g_pressed=N_SUB_PREV;OnPresentImpl();CHECK(g_rematchPage&&CurrentDest()==kPlayerRow);
    hf::Complete(false);g_pressed=0;OnPresentImpl();CHECK(OpenTabDest(kBossRunRow,"t")&&g_hostTab==kBossRunRow&&g_activeHost==pageroute::SlotOfSvc("page.BossRush"));
    CHECK(RefreshRematchHost(Now())&&PostRematchAction(rmb::Accept)&&RefreshRematchHost(Now()));
    int* started=(int*)GetProcAddress(rush,"g_fakeRushStarted");CHECK(started&&*started==1&&(g_rematchView.flags&rmb::CloseRequested));
    g_pressed=0;OnPresentImpl();CHECK(!g_rematchPage&&!g_open);
    // TabOrder puts it first; TabHidden takes it off the strip but the Mod Menu page still lists it
    g_cfg.tabOrder="Game Modes|Mods";CHECK(labels(false).front()=="Game Modes");
    g_cfg.tabOrder.clear();g_cfg.tabHidden="game modes";CHECK(at(labels(false),"Game Modes")<0&&at(labels(true),"Game Modes")>=0);
    g_cfg.tabHidden.clear();
    // Boss Rush off on the Mods page (Core flag) or gone: no tab
    hf::Gone();CHECK(rushTabs()==1&&at(labels(true),"Game Modes")>=0&&SlotRoute(pageroute::SlotOfSvc("page.BossRush.Match"))==pageroute::kNone);hf::There();
    setFlag("BossRush",0);CHECK(rushTabs()==0);setFlag("BossRush",1);CHECK(rushTabs()==1);
    setFlag("BossRush",0);
    // off: its pages cannot be opened, but One boss stays the home host (the end gate's page and its messages come through it)
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.BossRush.Match"))==pageroute::kNone&&!ActivateHost(pageroute::SlotOfSvc("page.BossRush.Match")));ActivateHome();CHECK(g_activeHost==kHomeHost&&g_rematchSession==7);
    setFlag("BossRush",1);CHECK(SlotRoute(pageroute::SlotOfSvc("page.BossRush.Match"))==pageroute::kProvider);
    // Game Modes has no separate "Choose a mode" front page: opening Game Modes lands directly on the first mode, and Combo Trials joins at the end
    {auto step=[](uint32_t key){hf::view.workerTickMs=Now();g_pressed=key;OnPresentImpl();};
     g_rematchPage=false;g_open=0;Open("modes");CHECK(at(labels(true),"Game Modes")>=0&&at(labels(true),"Training")<0);
     CHECK(OpenTabDest(kBossRushRow,"t")&&HasSubTabs());
     osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(RefreshRematchHost(Now())&&DrawRematchHost(1920,1080)>0&&CurrentIs("[Game Modes]")&&SubIs("[Boss Rush]"));
     CloseRematchHostPage();g_open=0;CHECK(!g_open&&!g_rematchPage);
     setFlag("BossRush",0);CHECK(at(labels(true),"Game Modes")>=0);
     setFlag("Training",0);EnterFirstTab();CHECK(at(labels(true),"Game Modes")<0);
     setFlag("BossRush",1);setFlag("Training",1);CHECK(at(labels(true),"Game Modes")>=0);
     // Combo Trials: its manifest page appears last under Game Modes (Boss Rush -> Training -> Player -> Combo Trials)
     setFlag("ComboTrials",1);CHECK(copyIn(L"ComboTrials",L"combotrials\\manifest.ini")&&put(d+L"Mods\\ComboTrials\\Nioh3ComboTrials.dll","x"));modtabs::g_dirOverride=d;modtabs::g_loaded=false;modtabs::Load();
     int ct=-1;{PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="Game Modes"){CHECK(p[i].subCount==4);ct=p[i].subs[3];const int want[]={kBossRushRow,kPracticeRow,kPlayerRow,ct};CHECK(!memcmp(p[i].subs,want,sizeof want));}}
     Open("modes");CHECK(ct>=kModTabFirst&&ct<kModTabFirst+kModTabMax&&OpenTabDest(ct,"t")&&g_fromModeHome==-1);step(N_BACK);CHECK(!g_open);
     setFlag("Training",0);CHECK(at(labels(true),"Game Modes")>=0);setFlag("Training",1);
     DeleteFileW((d+L"Mods\\ComboTrials\\Nioh3ComboTrials.dll").c_str());DeleteFileW((d+L"Mods\\ComboTrials\\manifest.ini").c_str());modtabs::g_dirOverride.clear();modtabs::g_loaded=false;modtabs::Load();}
    // the Return object: One boss opens its page by itself, the menu shows it; its Training row jumps to Training's own tab
    g_rematchPage=false;g_open=0;g_rematchNoAutoOpenUntil=0;hf::Complete(true);g_pressed=0;hf::view.workerTickMs=Now();OnPresentImpl();
    CHECK(g_open&&g_rematchPage&&g_rematchFromAddon&&g_activeHost==kHomeHost);
    hf::Complete(false);hf::view.flags|=rmb::CloseRequested|pageroute::kFlagGoto;hf::gotoSvc="page.Training";hf::view.workerTickMs=Now();OnPresentImpl();
    CHECK(g_open&&g_rematchPage&&g_hostTab==kPracticeRow&&g_activeHost==pageroute::SlotOfSvc("page.Training")&&!hf::gotoSvc);
    CloseRematchHostPage();g_open=0;hf::Complete(false);
    ActivateHome();CHECK(g_activeHost==kHomeHost);
    // Soul Cores (F-sc): provider only, like Boss Rush.
    // Nioh3SoulCores' "page.SoulCores" puts it in the same place: Combat & Gameplay.
    auto scSubs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i)for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==kSoulCoresRow;return c;};
    HMODULE scDll=load(L"fake_soulcores.dll",L"Nioh3SoulCores.dll");CHECK(scDll);  // loaded, not yet published
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.SoulCores"))==pageroute::kNone&&!HostedModLoaded(kSoulCoresRow)&&scSubs()==0);
    CHECK(((InitFn)GetProcAddress(scDll,"Nioh3Mod_Init"))(CoreApi())==1);
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.SoulCores"))==pageroute::kProvider&&scSubs()==1);
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="Combat & Gameplay"){int pl=-1,sc=-1;for(int j=0;j<p[i].subCount;++j){if(p[i].subs[j]==kPlayerRow)pl=j;if(p[i].subs[j]==kSoulCoresRow)sc=j;}CHECK(sc>=0&&pl<0);}}
    Open("soul cores");hf::posted=rmb::OpenMenu;Change(kSoulCoresRow,0);
    CHECK(g_rematchPage&&g_hostTab==kSoulCoresRow&&g_activeHost==pageroute::SlotOfSvc("page.SoulCores")&&hf::posted==rmb::OpenMenu);  // never One boss
    CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open));
    osd::drawnTexts.clear();CHECK(DrawRematchHost(1920,1080)>0&&FindSub("Transformations")>=0);
    CloseRematchHostPage();g_open=0;
    setFlag("SoulCores",0);CHECK(scSubs()==0);setFlag("SoulCores",1);CHECK(scSubs()==1);
    setFlag("BossRush",0);CHECK(scSubs()==1);setFlag("BossRush",1);  // Boss Rush off never matters (rule 13)
    unpub("page.SoulCores");CHECK(scSubs()==0);
    ActivateHome();CHECK(g_activeHost==kHomeHost);
    // Carnage Select: its own mod, one sub-tab of Modes, only while the mod is there and on. Its rowless
    // manifest (the shipped one, Tab=Carnage Select) adds no second tab.
    auto caSubs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i){c+=p[i].label=="Carnage Select";for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==kCarnageRow||std::string(TabShort(p[i].subs[j]))=="Carnage Select"&&p[i].subs[j]!=kCarnageRow;}return c;};
    CHECK(caSubs()==0&&!HostedModLoaded(kCarnageRow));  // not installed: no tab
    CHECK(copyIn(L"Carnage",L"carnage\\manifest.ini"));modtabs::g_loaded=false;modtabs::Load();CHECK(caSubs()==0);
    HMODULE caDll=load(L"fake_carnage.dll",L"Nioh3Carnage.dll");CHECK(caDll&&((InitFn)GetProcAddress(caDll,"Nioh3Mod_Init"))(CoreApi())==1);
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.Carnage"))==pageroute::kProvider&&caSubs()==1);
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int at0=-1;for(int i=0;i<n;++i)if(p[i].label=="Game Modes")for(int j=0;j<p[i].subCount;++j)if(p[i].subs[j]==kCarnageRow)at0=j;CHECK(at0==1);}  // right after Boss Rush, before Training
    // which tab a page is in is one line of its mod's manifest
    for(auto& e:modtabs::g_data.pages)if(e.p.svc=="page.Carnage"){const std::string was=e.p.category;
     auto in=[](const char* l){PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label==l)for(int j=0;j<p[i].subCount;++j)if(p[i].subs[j]==kCarnageRow)return true;return false;};
     e.p.category="Combat & Gameplay";CHECK(in("Combat & Gameplay")&&!in("Game Modes")&&ModeAt("Carnage Select")<0);
     e.p.category="overlays";CHECK(in("HUD & Overlays")&&!in("Game Modes"));e.p.category=was;CHECK(in("Game Modes"));}
    CHECK(IsHostedRow(kCarnageRow)&&IsTabRow(kCarnageRow)&&std::string(TabName(kCarnageRow))=="Carnage Select"&&std::string(TabShort(kCarnageRow))=="Carnage Select");
    {char lab[32];RowLabel(kCarnageRow,lab,sizeof lab);CHECK(std::string(lab)=="Carnage Select");}
    {int s=0,x=0;CHECK(!seccalc::Decode(kSectionRowFirst,kCarnageRow,s,x));}  // no page section row has this id
    Open("carnage");Change(kCarnageRow,0);
    CHECK(g_rematchPage&&g_hostTab==kCarnageRow&&g_activeHost==pageroute::SlotOfSvc("page.Carnage")&&RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open));
    osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Game Modes]")&&HasSubTabs()&&FindSub("Carnage floor")>=0);
    CloseRematchHostPage();g_open=0;
    setFlag("Carnage",0);CHECK(caSubs()==0);setFlag("Carnage",1);CHECK(caSubs()==1);
    setFlag("Training",0);setFlag("BossRush",0);CHECK(caSubs()==1);setFlag("Training",1);setFlag("BossRush",1);  // rule 13
    unpub("page.Carnage");CHECK(caSubs()==0);
    ActivateHome();CHECK(g_activeHost==kHomeHost);
    // Outfits: its own mod (both pages were Engine Fix's own until 2.0.27). The same top tab in the same place (after QoL & Visuals,
    // before Overlays) with the same two sub-tabs Outfits | Body; gone cleanly when the mod is missing, off or a page is withdrawn.
    auto ofTab=[](int& subs){PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int at0=-1;subs=0;for(int i=0;i<n;++i)if(p[i].label=="Outfits"){CHECK(at0<0&&i>0&&p[i-1].label=="QoL & Visuals"&&i+1<n&&p[i+1].label=="HUD & Overlays");at0=i;subs=p[i].subCount;}return at0;};
    {int subs=0;CHECK(ofTab(subs)<0&&!HostedModLoaded(kOutfitsTabRow)&&!HostedModLoaded(kOutfitBodyTabRow));
     CHECK(copyIn(L"Outfits",L"outfits\\manifest.ini"));modtabs::g_loaded=false;modtabs::Load();CHECK(ofTab(subs)<0);  // its rowless manifest adds no tab
     HMODULE ofDll=load(L"fake_outfits.dll",L"Nioh3Outfits.dll");CHECK(ofDll&&((InitFn)GetProcAddress(ofDll,"Nioh3Mod_Init"))(CoreApi())==1);
     CHECK(SlotRoute(pageroute::SlotOfSvc("page.Outfits"))==pageroute::kProvider&&SlotRoute(pageroute::SlotOfSvc("page.Outfits.Body"))==pageroute::kProvider);
     CHECK(ofTab(subs)>0&&subs==2);
     CHECK(IsTabRow(kOutfitsTabRow)&&IsTabRow(kOutfitBodyTabRow)&&std::string(TabName(kOutfitsTabRow))=="Outfits"&&std::string(TabName(kOutfitBodyTabRow))=="Outfit Body"&&std::string(TabShort(kOutfitBodyTabRow))=="Body");
     Open("outfits");Change(kOutfitsTabRow,0);CHECK(g_rematchPage&&g_hostTab==kOutfitsTabRow&&g_activeHost==pageroute::SlotOfSvc("page.Outfits")&&RefreshRematchHost(Now()));
     osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Outfits]")&&Find(" Body ")>=0&&FindSub("Alice (2 pieces)")>=0);
     Change(kOutfitBodyTabRow,0);CHECK(g_hostTab==kOutfitBodyTabRow&&g_activeHost==pageroute::SlotOfSvc("page.Outfits.Body")&&RefreshRematchHost(Now()));
     osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Outfits]")&&SubIs("[Body]")&&FindSub("< Alice >")>=0);
     CloseRematchHostPage();g_open=0;
     setFlag("Outfits",0);CHECK(ofTab(subs)<0);setFlag("Outfits",1);CHECK(ofTab(subs)>0&&subs==2);
     setFlag("Training",0);setFlag("BossRush",0);CHECK(ofTab(subs)>0&&subs==2);setFlag("Training",1);setFlag("BossRush",1);  // rule 13
     unpub("page.Outfits.Body");CHECK(ofTab(subs)>0&&subs==1);unpub("page.Outfits");CHECK(ofTab(subs)<0);
     DeleteFileW((d+L"Mods\\Outfits\\manifest.ini").c_str());RemoveDirectoryW((d+L"Mods\\Outfits").c_str());modtabs::g_loaded=false;modtabs::Load();  // the folder outlives this run
     ActivateHome();CHECK(g_activeHost==kHomeHost);}
  {// L1: the switch of a mod that listens (LiveToggle=1) applies now, any other one with the next start; an off mod is not "running"
   const std::wstring was=modtabs::g_dirOverride;modtabs::g_dirOverride=d;g_pages.Reset();g_pages.Enter(pModsList,0);
   for(const wchar_t* m:{L"LiveA",L"PlainB",L"DupC",L"Another"})CreateDirectoryW((d+L"Mods\\"+m).c_str(),nullptr);
   CHECK(put(d+L"Mods\\LiveA\\manifest.ini","[Mod]\nName=LiveA\nDll=kernel32.dll\nLiveToggle=1\n")&&put(d+L"Mods\\PlainB\\manifest.ini","[Mod]\nName=PlainB\nDll=kernel32.dll\nRequires=LiveA\n"));
   // L6: two folders with one name; the loader takes the folder that is called like the mod, not the first one
   CHECK(put(d+L"Mods\\Another\\manifest.ini","[Mod]\nName=DupC\nVersion=1.0\nDll=kernel32.dll\nLiveToggle=1\n")&&put(d+L"Mods\\DupC\\manifest.ini","[Mod]\nName=DupC\nVersion=2.0\nDll=kernel32.dll\n"));
   auto on=[&](const wchar_t* k,const wchar_t* v){WritePrivateProfileStringW(L"Mods",k,v,(d+L"Nioh3Engine.ini").c_str());};
   on(L"PlainB",L"0");modtabs::NoteStart();modtabs::Load();modtabs::ReadOn();
   auto ix=[&](const char* n){int at=-1,c=0;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]==n){at=i;++c;}return c==1?at:-1;};
   const int a=ix("LiveA"),b=ix("PlainB"),c=ix("DupC");CHECK(a>=0&&b>=0&&c>=0&&modtabs::g_vers[c]=="2.0"&&!LiveModRow(c)&&LiveModRow(a)&&ModLoaded(a));
   ModsRowToggle(a,-1);CHECK(strstr(modtabs::g_note,"LiveA is off now")&&!strstr(modtabs::g_note,"Restart"));setFlag("LiveA",0);
   CHECK(!modtabs::Running("LiveA"));
   ModsRowToggle(b,1);CHECK(strstr(modtabs::g_note,"loads at the next game start")&&strstr(modtabs::g_note,"Restart"));setFlag("LiveA",1);  // its DLL is there only to clean up
   CHECK(modtabs::Running("LiveA")&&!modtabs::Running("PlainB"));
   ModsRowToggle(a,-1);CHECK(!strstr(modtabs::g_note,"Restart")&&strstr(modtabs::g_note,"PlainB off too"));  // both end up as they run now
   ModsRowToggle(c,-1);CHECK(strstr(modtabs::g_note,"stays off at the next game start"));
   ModsRowToggle(c,1);CHECK(strstr(modtabs::g_note,"on now"));  // back to how it runs: nothing to restart for
   g_sel=kModsOnFirst+a;modtabs::g_note[0]=0;osd::drawnTexts.clear();osd::drawnTextColor.clear();{const auto o=g_open;g_open=1;CHECK(DrawImpl(1920,1080)>0&&FindSub("no restart needed")>=0);g_open=o;}
   // the loader's own table (service "modules") is asked first: a row that did not load is not there, whatever DLL has that name
   modrows::row.name="LiveA";CHECK(CoreApi()->svc_publish(N3_MODULES_SVC,N3_MODULES_VERSION,&modrows::table,(uint32_t)sizeof modrows::table,"Core")==1);
   CHECK(!ModLoaded(a)&&LiveNotLoaded(a)&&ModLoaded(b));
   ModsRowToggle(a,1);CHECK(strstr(modtabs::g_note,"not loaded this session"));
   modrows::row.image=&modrows::row;modrows::row.state=N3MOD_LOADED;CHECK(ModLoaded(a));modrows::row.state=N3MOD_FAULTED;CHECK(!ModLoaded(a));
   unpub(N3_MODULES_SVC);CHECK(ModLoaded(a));
   for(const wchar_t* k:{L"LiveA",L"PlainB",L"DupC"})on(k,nullptr);
   for(const wchar_t* m:{L"LiveA",L"PlainB",L"DupC",L"Another"}){DeleteFileW((d+L"Mods\\"+m+L"\\manifest.ini").c_str());RemoveDirectoryW((d+L"Mods\\"+m).c_str());}
   modtabs::NoteStart();modtabs::g_dirOverride=was;g_pages.Reset();modtabs::Load();modtabs::ReadOn();}
    // Saves: the Saves mod's own page, last in the strip, only while its shared value saves.page is 1.
    {auto strip=[](std::vector<PackTab>& v){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);v.assign(p,p+n);};
     auto svTabs=[&]{std::vector<PackTab> v;strip(v);int c=0;for(size_t i=0;i<v.size();++i)for(int j=0;j<v[i].subCount;++j)if(v[i].subs[j]==kSavesTabRow)c+=i+1==v.size()&&v[i].label=="Saves"?1:100;return c;};
     Close("t");CloseRematchHostPage();unpub("page.Saves");CoreApi()->ctx_set(N3CTX_SAVES_PAGE,0);  // from here: no Saves mod
     auto frame=[]{g_pressed=0;OnPresentImpl();};
     CHECK(svTabs()==0);
     {static N3PageProvider old=svpage::provider;old.caps&=~(uint32_t)N3PG_CAP_EXCLUSIVE;  // a Saves mod too old for this menu: no tab, not even at the title
      CoreApi()->ctx_set(N3CTX_SAVES_PAGE,1);CHECK(CoreApi()->svc_publish("page.Saves",N3PAGES_VERSION,&old,(uint32_t)sizeof old,"Saves")==1&&svTabs()==0&&!HostedModLoaded(kSavesTabRow));
      Open("old");frame();CHECK(g_open&&!g_rematchPage);Close("t");unpub("page.Saves");CoreApi()->ctx_set(N3CTX_SAVES_PAGE,0);}
     CHECK(CoreApi()->svc_publish("page.Saves",N3PAGES_VERSION,&svpage::provider,(uint32_t)sizeof svpage::provider,"Saves")==1);
     CHECK(svTabs()==0&&!HostedModLoaded(kSavesTabRow));  // published, but not at the title screen
     CoreApi()->ctx_set(N3CTX_SAVES_PAGE,1);CHECK(svTabs()==1&&HostedModLoaded(kSavesTabRow));
     setFlag("Saves",0);CHECK(svTabs()==0);setFlag("Saves",1);CHECK(svTabs()==1);
     {char lab[32];RowLabel(kSavesTabRow,lab,sizeof lab);CHECK(IsHostedRow(kSavesTabRow)&&std::string(lab)=="Saves"&&std::string(TabName(kSavesTabRow))=="Saves"&&HostedRowOfSlot(pageroute::SlotOfSvc("page.Saves"))==kSavesTabRow);}
     auto show=[&]{Open("saves");Change(kSavesTabRow,0);frame();frame();return g_open&&g_rematchPage&&g_hostTab==kSavesTabRow&&(g_rematchView.flags&rmb::Open)!=0;};
     auto ask=[]{n3pk_close_menu(&svpage::kit);++svpage::kit.gen;};  // what the Saves mod does when the title is to reload
     auto elsewhere=[&]{CloseRematchHostPage();EnterPage(pModsList);frame();Sleep(110);frame();return g_open&&!g_rematchPage&&!svpage::kit.open;};
     CHECK(show());
     osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[Saves]")&&FindSub("Back up now")>=0);
     ask();frame();frame();CHECK(!g_open);                       // asked on its own tab: as every page
     CHECK(show()&&elsewhere());                                  // the player goes to another tab, the import runs on
     ask();Sleep(110);frame();CHECK(!g_open);                     // done: the menu closes there too
     Open("again");EnterPage(pModsList);for(int i=0;i<3;++i){Sleep(110);frame();}CHECK(g_open);  // the flag still stands: only once per request
     Close("t");CHECK(show()&&elsewhere());setFlag("Saves",0);ask();Sleep(110);frame();CHECK(g_open);  // a mod that is off closes nothing
     setFlag("Saves",1);Close("t");
     CHECK(show());CoreApi()->ctx_set(N3CTX_SAVES_PAGE,0);frame();CHECK(g_open&&!g_rematchPage&&svTabs()==0);  // the title screen is over: tab gone, menu stays
     Close("t");unpub("page.Saves");g_open=0;ActivateHome();CHECK(g_activeHost==kHomeHost);}
    // Frame Meter (batch B): Overlays > Frame Meter, the same sub-tab in the same place as 2.0.27 (before Controller), now drawn by
    // Nioh3FrameMeter's "page.FrameMeter"; EngineFix's own Frame Meter page is gone. Pages v3: all 26 lines (title + 25, the last
    // "Key: I-frames") arrive in one tall snapshot; pages v2: each value in its own color (MIXED yellow, ON green on the selected row).
    auto fmSubs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i)for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==kFrameMeterTabRow;return c;};
    CHECK(fmSubs()==0&&!HostedModLoaded(kFrameMeterTabRow));
    HMODULE fmDll=load(L"fake_framemeter.dll",L"Nioh3FrameMeter.dll");CHECK(fmDll&&((InitFn)GetProcAddress(fmDll,"Nioh3Mod_Init"))(CoreApi())==1);
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.FrameMeter"))==pageroute::kProvider&&fmSubs()==1);
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="HUD & Overlays"){int fm=-1,ct=-1;for(int j=0;j<p[i].subCount;++j){if(p[i].subs[j]==kFrameMeterTabRow)fm=j;if(p[i].subs[j]==kPageRow+pOvController)ct=j;}CHECK(fm>=0&&ct==fm+1);}}
    CHECK(std::string(TabName(kFrameMeterTabRow))=="Frame Meter"&&std::string(TabShort(kFrameMeterTabRow))=="Frame Meter"&&IsTabRow(kFrameMeterTabRow));
    Open("frame meter");Change(kFrameMeterTabRow,0);
    CHECK(g_rematchPage&&g_hostTab==kFrameMeterTabRow&&g_activeHost==pageroute::SlotOfSvc("page.FrameMeter")&&g_prov[pageroute::SlotOfSvc("page.FrameMeter")].snapVer==N3PAGES_SNAPSHOT_VERSION_TALL);
    CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open)&&g_rematchView.rowCount==24&&HostRowCount()==26);
    CHECK(!strcmp(HostRow(25).text,"Key: I-frames\tON")&&HostValueColor(25)==0x0050C850u&&HostValueColor(6)==0x0040E6FFu&&HostValueColor(1)==0x00B4B4B4u);
    {osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&CurrentIs("[HUD & Overlays]")&&SubIs("[Frame Meter]"));
     const int mx=FindSub("MIXED");CHECK(mx>=0&&(osd::drawnTextColor[mx]&0xFFFFFFu)==0x0040E6FFu);  // its own color, not the gray row color
     const int st=FindSub("Frame meter style");CHECK(st>=0&&(osd::drawnTextColor[st]&0xFFFFFFu)==(cWhite&0xFFFFFFu));}  // selected label: bright
    CHECK(PostRematchAction(rmb::Up)&&RefreshRematchHost(Now())&&HostRow(25).selected==1);  // wraps to the 25th line: still in the snapshot
    {osd::drawnTexts.clear();DrawRematchHost(1920,1080);CHECK(FindSub("Key: I-frames")>=0);}
    CloseRematchHostPage();g_open=0;
    setFlag("FrameMeter",0);CHECK(fmSubs()==0);setFlag("FrameMeter",1);CHECK(fmSubs()==1);
    setFlag("Training",0);CHECK(fmSubs()==1);setFlag("Training",1);  // Training off never matters (rule 13)
    // a v2-only provider still draws (v4 / v3 refused -> v2): snapVer steps down for good
    g_prov[pageroute::SlotOfSvc("page.FrameMeter")].snapVer=N3PAGES_SNAPSHOT_VERSION;CHECK(ActivateHost(pageroute::SlotOfSvc("page.FrameMeter"))&&RefreshRematchHost(Now())&&HostRowCount()==g_rematchView.rowCount&&HostValueColor(6)==0);
    unpub("page.FrameMeter");CHECK(fmSubs()==0);
    ActivateHome();CHECK(g_activeHost==kHomeHost);
    // Color Filter (audit #7): QoL & Visuals > Color Filter and Display Overlays > Color Filter, the same place as 2.0.27 (after the
    // rank-1 mod tabs / before Game HUD; between FPS and Game HUD), now drawn by Nioh3ColorFilters' "page.ColorFilters"; EngineFix's
    // own [Look] rows are gone. Color Filters off = no tab; Training / Boss Rematch off never matter.
    auto cfSubs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i)for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==kColorFiltersTabRow;return c;};
    CHECK(cfSubs()==0&&!HostedModLoaded(kColorFiltersTabRow));
    HMODULE cfDll=load(L"fake_colorfilters.dll",L"Nioh3ColorFilters.dll");CHECK(cfDll&&((InitFn)GetProcAddress(cfDll,"Nioh3Mod_Init"))(CoreApi())==1);
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.ColorFilters"))==pageroute::kProvider&&cfSubs()==1);
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);for(int i=0;i<n;++i)if(p[i].label=="QoL & Visuals"){int cf=-1;for(int j=0;j<p[i].subCount;++j)if(p[i].subs[j]==kColorFiltersTabRow)cf=j;CHECK(cf>=0);}}
    CHECK(std::string(TabName(kColorFiltersTabRow))=="Color Filters"&&std::string(TabShort(kColorFiltersTabRow))=="Color Filters"&&IsTabRow(kColorFiltersTabRow));
    Open("color filter");Change(kColorFiltersTabRow,0);
    CHECK(g_rematchPage&&g_hostTab==kColorFiltersTabRow&&g_activeHost==pageroute::SlotOfSvc("page.ColorFilters"));
    CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open)&&HostRowCount()==7&&!strcmp(HostRow(1).text,"Color filter\t< Off >"));
    {osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0);CHECK(CurrentIs("[QoL & Visuals]"));CHECK(SubIs("[Color Filters]"));CHECK(FindSub("Sharpening")>=0);}
    CloseRematchHostPage();g_open=0;
    setFlag("ColorFilters",0);CHECK(cfSubs()==0);setFlag("ColorFilters",1);CHECK(cfSubs()==1);
    setFlag("FpsShaders",0);CHECK(cfSubs()==1);setFlag("FpsShaders",1);  // another mod off never matters (rule 13)
    unpub("page.ColorFilters");CHECK(cfSubs()==0);
    ActivateHome();CHECK(g_activeHost==kHomeHost);
    // Camera Customization (audit #6): QoL & Visuals > Camera (first sub-tab) and the root list after the rank-0 mod tabs, the same
    // place as 2.0.27, now drawn by CamKi's "page.CamKi" with the same 10 rows (Camera effects off is CamKi's own row since 2.0.28).
    // EngineFix keeps no camera rows: CamKi off or missing = no tab; another mod off never matters.
    auto camSubs=[](){PackTab p[kMaxPacks];const int n=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<n;++i)for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==kCamKiTabRow;return c;};
    CHECK(camSubs()==0&&!HostedModLoaded(kCamKiTabRow));
    HMODULE camDll=load(L"fake_camki.dll",L"Nioh3CamKiProbe.dll");CHECK(camDll&&((InitFn)GetProcAddress(camDll,"Nioh3Mod_Init"))(CoreApi())==1);
    CHECK(SlotRoute(pageroute::SlotOfSvc("page.CamKi"))==pageroute::kProvider&&camSubs()==1);
    {PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int seen=0;for(int i=0;i<n;++i)if(p[i].label=="QoL & Visuals"){++seen;CHECK(p[i].subCount>0&&p[i].subs[0]==kCamKiTabRow);}CHECK(seen==1);}
    CHECK(std::string(TabName(kCamKiTabRow))=="Camera Customization"&&std::string(TabShort(kCamKiTabRow))=="Camera"&&IsTabRow(kCamKiTabRow));
    {int rows[kMenuRowCap];const int pg=g_pages.page,dp=g_pages.depth;g_pages.Reset();const int n=PageRows(rows,true);g_pages.page=pg;g_pages.depth=dp;
     int dsp=-1,cam=-1;for(int i=0;i<n;++i){if(rows[i]==kPageRow+pDisplay)dsp=i;if(rows[i]==kCamKiTabRow)cam=i;}
     CHECK(dsp>=0&&cam>dsp);for(int i=dsp+1;i<cam;++i)CHECK(rows[i]>=kModTabFirst&&rows[i]<kModTabFirst+kModTabMax);}  // root: same place
    Open("camera");Change(kCamKiTabRow,0);
    CHECK(g_rematchPage&&g_hostTab==kCamKiTabRow&&g_activeHost==pageroute::SlotOfSvc("page.CamKi"));
    CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open)&&HostRowCount()==11&&!strcmp(HostRow(1).text,"Camera left / right\t< 0 (default) >")&&
          !strcmp(HostRow(10).text,"Camera effects off\tgame"));
    {osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0);CHECK(CurrentIs("[QoL & Visuals]"));CHECK(SubIs("[Camera]"));CHECK(FindSub("Return to default camera")>=0);}
    CloseRematchHostPage();g_open=0;
    setFlag("CamKi",0);CHECK(camSubs()==0);setFlag("CamKi",1);CHECK(camSubs()==1);
    setFlag("ColorFilters",0);CHECK(camSubs()==1);setFlag("ColorFilters",1);  // another mod off never matters (rule 13)
    unpub("page.CamKi");CHECK(camSubs()==0);
    // Every page that is shown can be reached: with every mod's pages there, LT and RT go through all sub-tabs of every top tab, one press
    // one tab, none left out, in both directions, and a click opens each. Training's two tabs run on the real page runtime here, one session
    // for both: the menu signed in once per tab, so the second one (Player) was refused and LT / RT went past it.
    {g_open=0;CloseRematchHostPage();ActivateHome();OnPresentImpl();
     for(const char* s:{"page.Training","page.Training.Player"})unpub(s);
     HMODULE kit=load(L"fake_training_kit.dll",L"n3walk_training.dll");CHECK(kit&&((InitFn)GetProcAddress(kit,"Nioh3Mod_Init"))(CoreApi())==1);
     const struct{const wchar_t* dll;const char* svc;}kMods[]={{L"Nioh3Carnage.dll","page.Carnage"},{L"Nioh3Outfits.dll","page.Outfits"},{L"Nioh3SoulCores.dll","page.SoulCores"},
      {L"Nioh3FrameMeter.dll","page.FrameMeter"},{L"Nioh3ColorFilters.dll","page.ColorFilters"},{L"Nioh3CamKiProbe.dll","page.CamKi"}};
     for(const auto& m:kMods){const HMODULE h=GetModuleHandleW(m.dll);CHECK(h&&((InitFn)GetProcAddress(h,"Nioh3Mod_Init"))(CoreApi())==1);}
     memset(g_prov,0,sizeof g_prov);UseHost(-1);hf::There();
     CHECK(CoreApi()->svc_publish("page.Saves",N3PAGES_VERSION,&svpage::provider,(uint32_t)sizeof svpage::provider,"Saves")==1);SavesTab(true);hudlay::Publish(CoreApi());  // at the title screen; as at a game start: no mod knows this menu yet
     // frames until the page is there (the kit answers from its own thread)
     auto there=[](int dest){for(int i=0;i<400;++i){hf::Complete(true);g_pressed=0;OnPresentImpl();
       if(CurrentDest()!=dest)return false;
       if(!g_rematchPage||(!g_hostPendingAct&&!g_rematchAwait&&(g_rematchView.flags&rmb::Open)&&HostedSlot(dest)==g_activeHost))return true;
       Sleep(5);}
      return false;};
     SetLastPart(kBossRushRow,kBossRushRow);
     Open("walk");
     // the mod's page thread is busy just when LT / RT is pressed (its first sign-in, leaving it, coming back): the press waits, no tab is skipped
     {const auto hold=(void(*)(int))GetProcAddress(kit,"fake_kit_busy");CHECK(hold&&OpenTabDest(kPracticeRow,"busy")&&there(kPracticeRow));
      const struct{uint32_t key;int want;}kSteps[]={{N_SUB_NEXT,kPlayerRow},{N_SUB_PREV,kPracticeRow},{N_SUB_PREV,kCarnageRow},{N_SUB_NEXT,kPracticeRow},{N_SUB_NEXT,kPlayerRow},{N_SUB_PREV,kPracticeRow}};
      for(const auto& s:kSteps){hold(1);g_pressed=s.key;OnPresentImpl();const int now=CurrentDest();for(int i=0;i<3;++i){hf::Complete(true);g_pressed=0;OnPresentImpl();}hold(0);CHECK(now==s.want&&there(s.want));}
      // busy for good: the tab closes after 1.5 s, the menu goes on
      CHECK(OpenTabDest(kPracticeRow,"busy")&&there(kPracticeRow));hold(1);g_pressed=N_SUB_NEXT;OnPresentImpl();CHECK(g_rematchPage&&CurrentDest()==kPlayerRow);
      for(int i=0;i<200&&g_rematchPage;++i){Sleep(10);OnPresentImpl();}
      hold(0);CHECK(g_open&&!g_rematchPage&&g_hostWanted<0);OnPresentImpl();CHECK(OpenTabDest(kPlayerRow,"busy")&&there(kPlayerRow));}
     PackTab p[kMaxPacks];const int n=BuildPackTabs(p,kMaxPacks);int pages=0,hosted=0,bad=0;bool seen[pageroute::kSlots]={};
     auto fail=[&](const char* how,int from,int want){++bad;printf("  %s from '%s': '%s' expected, '%s' shown\n",how,TabName(from),TabName(want),CurrentDest()?TabName(CurrentDest()):"no tab");};
     for(int i=0;i<n;++i){const PackTab& pk=p[i];
      for(int j=0;j<pk.subCount;++j){++pages;const int s=HostedSlot(pk.subs[j]);if(s>=0){++hosted;seen[s]=true;}}
      for(int dir:{1,-1}){
       if(!OpenTabDest(pk.subs[0],"walk")||!there(pk.subs[0])){fail("open",CurrentDest(),pk.subs[0]);continue;}
       if(pk.subCount<2)continue;
       for(int k=1;k<=pk.subCount;++k){const int from=CurrentDest(),want=pk.subs[((dir*k)%pk.subCount+pk.subCount)%pk.subCount];
        g_pressed=dir>0?N_SUB_NEXT:N_SUB_PREV;OnPresentImpl();
        if(!there(want)){fail(dir>0?"RT":"LT",from,want);if(OpenTabDest(want,"walk"))there(want);}}}
      for(int j=pk.subCount-1;j>=0&&pk.subCount>1;--j){const int from=CurrentDest();if(from==pk.subs[j])continue;SwitchToSub(j);if(!there(pk.subs[j]))fail("click",from,pk.subs[j]);}}
     CHECK(bad==0);
     for(const char* skip:{"page.BossRush.Match","page.BossRush","page.Audio"})if(const int s=pageroute::SlotOfSvc(skip);s>=0)seen[s]=true;  // BossRush sub-pages walked above; Audio has no stand-in DLL in this test
     for(int s=0;s<pageroute::g_slotN;++s)if(!seen[s]){++bad;printf("  %s was not on the strip\n",pageroute::g_pageSlot[s].svc.c_str());}  // the walk has every loaded mod's page in it
     CHECK(bad==0);
     CHECK(pages>hosted&&hosted>=pageroute::g_slotN-4);
     // and the page on screen is that tab's own, not its neighbour's
     for(int dest:{kPracticeRow,kPlayerRow,kPracticeRow}){CHECK(OpenTabDest(dest,"walk")&&there(dest));
      osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawRematchHost(1920,1080)>0&&FindSub("Kit player row")>=0==(dest==kPlayerRow)&&FindSub("Kit training row")>=0==(dest==kPracticeRow));}
     Close("walk");OnPresentImpl();
     // 2026-12-23: while a Practice session runs the menu opens on Boss Practice, wherever it was closed; without one, in a match or with a boss that was
     // only added it opens where it was closed. The tabs stay as they are, and a hidden one is not opened.
     {auto session=[](int mode,int active){CoreApi()->ctx_set(N3CTX_TR_BEAT,(int64_t)GetTickCount64());CoreApi()->ctx_set(N3CTX_SESSION_MODE,mode);CoreApi()->ctx_set(N3CTX_TR_ACTIVE,active);};
      const int remember=g_cfg.rememberPos;g_cfg.rememberPos=1;const std::string hidden=g_cfg.tabHidden;
      auto reopenAt=[&](int from,int mode,int active){session(0,0);Open("pi");CHECK(OpenTabDest(from,"pi")&&there(from));Close("pi");OnPresentImpl();session(mode,active);Open("pi");const int d=CurrentDest();CHECK(there(d));Close("pi");OnPresentImpl();return d;};
      CHECK(reopenAt(kHotkeysTabRow,2,1)==kPracticeRow&&reopenAt(kPlayerRow,2,3)==kPracticeRow&&reopenAt(kPracticeRow,2,1)==kPracticeRow);
      CHECK(reopenAt(kHotkeysTabRow,0,0)==kHotkeysTabRow&&reopenAt(kHotkeysTabRow,1,1)==kHotkeysTabRow&&reopenAt(kHotkeysTabRow,0,2)==kHotkeysTabRow&&reopenAt(kPlayerRow,0,0)==kPlayerRow);
      g_cfg.tabHidden="Game Modes";CHECK(reopenAt(kHotkeysTabRow,2,1)==kHotkeysTabRow);
      g_cfg.tabHidden=hidden;g_cfg.rememberPos=remember;session(0,0);CoreApi()->ctx_set(N3CTX_TR_BEAT,0);}
     for(const auto& m:kMods)unpub(m.svc);
     unpub("page.Outfits.Body");unpub("page.Saves");unpub("page.HudLayout");CoreApi()->ctx_set(N3CTX_SAVES_PAGE,0);}
    hf::Gone();
    // Page sections (audit #1): a performance DLL's rows drawn in place on Optimize > Advanced, owned and saved by that DLL
    // ("section.EngineFix.Game.FramePacing", menu/sections.h). Block rows sit where the page places the section; an anchored row
    // ("General.FullRate120") stands in EngineFix's [General] FullRate120 row's exact place. Owner off or service gone = neither
    // (rule 13: EngineFix never shows the owned key itself). Presses go by key.
    auto gameRows=[](int* rows,bool sel){const int pg=g_pages.page;g_pages.page=pAdvanced;const int n=PageRows(rows,sel);g_pages.page=pg;return n;};
    auto secCount=[](const int* r,int n){int c=0;for(int i=0;i<n;++i)c+=secs::IsRow(r[i])&&InPlace(r[i])==r[i];return c;};  // not Engine Fix's own
    auto catRow=[](const char* sec,const char* key){return places::Row(sec,key);};
    auto posOf=[](const int* r,int n,int id){for(int i=0;i<n;++i)if(r[i]==id)return i;return -1;};
    {int r[kMenuRowCap];int n=gameRows(r,false);
     const int fr=catRow("General","FullRate120"),clk=catRow("General","AiClock120"),rep=secs::MapId(catRow("General","HoldKeyGap"),false);
     CHECK(fr>0&&clk>0&&rep>0&&secCount(r,n)==0&&posOf(r,n,fr)<0&&posOf(r,n,clk)<0&&posOf(r,n,rep)>=0);  // owner missing: no row there
     const int before=n;
     HMODULE sec=load(L"fake_section.dll",L"Nioh3FramePacing.dll");CHECK(sec&&((InitFn)GetProcAddress(sec,"Nioh3Mod_Init"))(CoreApi())==1);
     n=gameRows(r,false);CHECK(secCount(r,n)==4&&n==before+4);
     const int s0=seccalc::RowId(kSectionRowFirst,SecSlotOf("section.EngineFix.Game.FramePacing"),0),sFull=s0+3;
     CHECK(posOf(r,n,clk)<0&&InPlace(r[posOf(r,n,sFull)-1])==catRow("VRR","MaxFps")&&posOf(r,n,fr)<0);  // FullRate120's exact place
     CHECK(secs::HostId(sFull)==fr&&secs::HostId(s0)==-1&&secs::OwnedElsewhere(fr)&&secs::OwnedElsewhere(clk));
     const int at=posOf(r,n,s0);
     CHECK(at>0&&r[at+1]==s0+1&&r[at+2]==s0+2&&r[at-1]==secs::MapId(catRow("GpuOpt","CbvMirror"),false)&&at>posOf(r,n,rep));  // the block: one run, after EngineFix's own rows
     n=gameRows(r,true);CHECK(secCount(r,n)==3);  // the status line is never selectable
     char v[64];uint32_t vc=0;Value(s0,v,sizeof v,vc);CHECK(!strcmp(v,"OFF"));
     char lab[64];RowLabel(s0+1,lab,(int)sizeof lab);CHECK(!strcmp(lab,"Fake level"));
     CHECK(ResettableRow(s0)&&!ResettableRow(s0+2)&&ResettableRow(sFull));
     auto DrawSnap=[](int page,int sel){g_pages.Reset();g_pages.Enter(page,0);g_sel=sel;const auto o=g_open;g_open=1;osd::drawnTexts.clear();osd::drawnTextColor.clear();DrawImpl(1920,1080);g_open=o;g_pages.Reset();};
     {DrawSnap(pAdvanced,s0+1);CHECK(Find("Fake pacing")>=0&&Find("Fake switch")>=0&&Find("Fake level")>=0&&Find("< 2 >")>=0&&Find("Fake status")>=0&&Find("Fake help for Fake level.")>=0);
      int hdr=0;for(auto& t:osd::drawnTexts)hdr+=t=="Fake pacing";CHECK(hdr==1);  // one header over the block, none over the anchored row
      DrawSnap(pAdvanced,sFull);CHECK(Find("Fake full rate")>=0&&Find("Characters move every frame (120 cap)")<0);}
     Change(s0,0);Value(s0,v,sizeof v,vc);CHECK(!strcmp(v,"ON"));
     Change(sFull,0);Value(sFull,v,sizeof v,vc);CHECK(!strcmp(v,"ON"));
     Change(s0+1,1);Value(s0+1,v,sizeof v,vc);CHECK(!strcmp(v,"< 3 >"));
     {char w[320],e[320];g_sel=s0+1;CHECK(secs::Explain(g_sel,w,sizeof w,e,sizeof e)&&!strcmp(w,"Fake help for Fake level.")&&!strcmp(e,"fake note 12"));}
     // a row hides between draw and press: the press goes to the KEY the cursor's row had, never to the row now at that index
     using HideFn=void(*)(int);((HideFn)GetProcAddress(sec,"FakeSectionHideFirst"))(1);
     Change(s0,0);n=gameRows(r,false);CHECK(secCount(r,n)==3&&posOf(r,n,s0)<0&&!secs::RowOf(s0));Value(s0+1,v,sizeof v,vc);CHECK(!strcmp(v,"< 3 >"));  // its id is gone, the others keep theirs (the cursor stays on its row)
     ((HideFn)GetProcAddress(sec,"FakeSectionHideFirst"))(0);n=gameRows(r,false);
     g_pages.Reset();g_pages.Enter(pAdvanced,0);ResetCurrentPage();g_pages.Reset();  // per row, by key (N3SEC_DIR_RESET)
     n=gameRows(r,false);Value(s0,v,sizeof v,vc);CHECK(!strcmp(v,"OFF"));Value(s0+1,v,sizeof v,vc);CHECK(!strcmp(v,"< 2 >"));Value(sFull,v,sizeof v,vc);CHECK(!strcmp(v,"OFF"));
     setFlag("FramePacing",0);n=gameRows(r,false);CHECK(secCount(r,n)==0&&n==before&&posOf(r,n,fr)<0);
     setFlag("FpsShaders",0);setFlag("FramePacing",1);n=gameRows(r,false);CHECK(secCount(r,n)==4);setFlag("FpsShaders",1);  // another mod off never matters
     // an anchor this host has no place for, and one whose place is EngineFix's own row: both rows stay, in the section's block
     using AnchorFn=void(*)(const char*);const auto anchorTo=(AnchorFn)GetProcAddress(sec,"FakeSectionAnchor");
     for(const char* a:{"Nobody.Knows","Menu.GameMenuRepeat"}){anchorTo(a);n=gameRows(r,false);
      const int id=[&]{for(int i=0;i<n;++i)if(secs::RowOf(r[i])&&!strcmp(secs::RowOf(r[i])->label,"Fake full rate"))return r[i];return -1;}();
      CHECK(secCount(r,n)==4&&id>0&&secs::HostId(id)==-1&&posOf(r,n,rep)>=0&&posOf(r,n,id)==posOf(r,n,s0)+3);
      DrawSnap(pAdvanced,id);CHECK(Find("Fake full rate")>=0&&Find("FramePacing")==Find("Fake full rate")-1);}  // under its mod's name
     anchorTo("General.FullRate120");n=gameRows(r,false);CHECK(InPlace(r[posOf(r,n,sFull)-1])==catRow("VRR","MaxFps"));
     unpub("section.EngineFix.Game.FramePacing");n=gameRows(r,false);CHECK(secCount(r,n)==0&&n==before);}
    // a mod this host was never told about, with 200 rows: found by its name on its page, shown after the known sections
    {int r[kMenuRowCap];int n=gameRows(r,false);const int before=n,reset=posOf(r,n,kResetPageRow)<0;
     CHECK(CoreApi()->svc_publish("section.EngineFix.Game.NewMod",N3_SECTIONS_VERSION,&bigsec::kTable,(uint32_t)sizeof bigsec::kTable,"NewMod")==1);
     Sleep(1100);  // the menu looks by itself too, once a second for everybody
     secs::Discover(std::vector<std::string>{"FramePacing","NewMod","Other"});
     n=gameRows(r,false);CHECK(secCount(r,n)==200&&n==before+200+reset);
     int first=-1;for(int i=0;i<n&&first<0;++i)if(secs::IsRow(r[i])&&InPlace(r[i])==r[i])first=i;
     bool run=true;for(int i=0;i<200;++i)run&=secs::RowOf(r[first+i])&&secs::RowOf(r[first+i])->key==(uint32_t)i+1;CHECK(run);
     const int last=r[first+199];CHECK(last>=seccalc::kBigFirst&&last>kMenuRowCap);
     char v[64];uint32_t vc=0;Value(last,v,sizeof v,vc);CHECK(!strcmp(v,"OFF"));Change(last,0);Value(last,v,sizeof v,vc);CHECK(!strcmp(v,"ON"));
     CHECK(secs::SetValue(last,"0")&&!strcmp(secs::DataOf(last)->raw,"0")&&!secs::SetValue(last,"7"));
     bigsec::g_off=200;gameRows(r,false);Change(last,0);CHECK(!bigsec::g_on[199]);bigsec::g_off=0;gameRows(r,false);  // disabled: no press is sent
     char w[320],e[320];CHECK(secs::Explain(last,w,sizeof w,e,sizeof e)&&!strcmp(w,"long help 200"));
     secs::Frame(true);CHECK(bigsec::g_commits==0);setFlag("NewMod",0);n=gameRows(r,false);CHECK(secCount(r,n)==0&&n==before);
     secs::Frame(false);secs::Frame(false);CHECK(bigsec::g_commits==1);  // switched off with the menu open: its edits are still saved
     setFlag("NewMod",1);unpub("section.EngineFix.Game.NewMod");n=gameRows(r,false);CHECK(secCount(r,n)==0&&n==before);}
    // Engine Fix's own rows (up since the reopen test): each in the place it always had (InPlace)
    secs::RefreshAll();CHECK(secs::AtPlace(kLat));
    // Section owners (Streaming, GameState, FramePacing, FpsShaders, Diagnostics, SkipLoadPrompt):
    // Nioh3Menu.dll has no baked table of other mods' settings; every row comes dynamically from its owner's live section on
    // pConfig (by ini section) and on its curated Optimize / Advanced / QoL / Report slot, and disappears when the owner is off or gone.
    auto anchorsOf=[](int layout,int page){
     const int lay=g_cfg.layout,pg=g_pages.page;g_cfg.layout=layout;g_pages.page=page;
     int r[kMenuRowCap];const int n=PageRows(r,false);g_cfg.layout=lay;g_pages.page=pg;
     std::vector<std::string> out;
     for(int i=0;i<n;++i){
      if(const N3SectionRow* sr=secs::RowOf(r[i]);sr&&sr->anchor[0])out.push_back(sr->anchor);
      else if(const setting_ui::Def* d=ConfigDef(r[i]))out.push_back(std::string(d->section)+"."+d->key);}
     return out;};
    auto plainRows=[](int layout,int page){
     const int lay=g_cfg.layout,pg=g_pages.page;g_cfg.layout=layout;g_pages.page=page;
     int r[kMenuRowCap];const int n=PageRows(r,false);g_cfg.layout=lay;g_pages.page=pg;
     std::vector<int> v(r,r+n);v.erase(std::remove(v.begin(),v.end(),kResetPageRow),v.end());return v;};
    {std::vector<std::string> anc;
     for(int i=0;i<places::kRowN;++i)if(const int id=places::IdForIdx(i);places::OwnedBy(id,"Streaming")){anc.push_back(places::Anchor(id));CHECK(places::DefOf(id)&&places::DefOf(id)->label[0]);}
     CHECK(anc.size()==31);
     std::vector<const char*> ap;for(auto& a:anc)ap.push_back(a.c_str());
     HMODULE st=load(L"fake_streaming.dll",L"Nioh3Streaming.dll");CHECK(st!=nullptr);
     using SetFn=void(*)(const char* const*,int);((SetFn)GetProcAddress(st,"FakeStSetAnchors"))(ap.data(),(int)ap.size());
     const int gP=places::CfgGroupOf("Patches"),gPr=places::CfgGroupOf("Profiler"),gM=places::CfgGroupOf("Memory");
     CHECK(gP>=0&&gPr>=0&&gM>=0);
     const int pages[4][2]={{0,pAdvanced},{1,pCfgFirst+gP},{1,pCfgFirst+gPr},{1,pCfgFirst+gM}};
     std::vector<int> before[4];for(int k=0;k<4;++k)before[k]=plainRows(pages[k][0],pages[k][1]);
     CHECK(((InitFn)GetProcAddress(st,"Nioh3Mod_Init"))(CoreApi())==1);
     int moved=0;
     for(int k=0;k<4;++k){
      const auto a=anchorsOf(pages[k][0],pages[k][1]);
      for(const auto& s:anc)if(std::find(a.begin(),a.end(),s)!=a.end())++moved;
      setFlag("Streaming",0);CHECK(plainRows(pages[k][0],pages[k][1])==before[k]);setFlag("Streaming",1);}
     CHECK(moved==4+19+6+6);  // Advanced: 4 (RC, Inflate, NearFirst, OpenFileLimit); Patches 19, Profiler 6, Memory 6
     unpub("section.EngineFix.Cpu.Streaming");}
    // GameState's one row (Menu.PauseHintFlags): appears dynamically on pConfig -> Menu when published, gone when unpublished.
    {const int gMenu=places::CfgGroupOf("Menu");CHECK(gMenu>=0);
     auto hasPhf=[&](int page){const auto a=anchorsOf(1,page);return std::count(a.begin(),a.end(),"Menu.PauseHintFlags");};
     CHECK(hasPhf(pCfgFirst+gMenu)==0);
     CHECK(CoreApi()->svc_publish("section.EngineFix.Game.GameState",N3_SECTIONS_VERSION,&gsrow::provider,(uint32_t)sizeof gsrow::provider,"GameState")==1);
     CHECK(hasPhf(pCfgFirst+gMenu)==1);
     unpub("section.EngineFix.Game.GameState");CHECK(hasPhf(pCfgFirst+gMenu)==0);}
    // FramePacing owns its 17 rows (TR and RTP among them): every one appears dynamically on its by-ini-section page + Advanced; off = all gone.
    {std::vector<std::string> anc;
     for(int i=0;i<places::kRowN;++i)if(const int id=places::IdForIdx(i);places::OwnedBy(id,"FramePacing")){anc.push_back(places::Anchor(id));CHECK(places::DefOf(id)&&places::DefOf(id)->label[0]);}
     CHECK(anc.size()==17&&std::count(anc.begin(),anc.end(),"Patches.TR")==1&&std::count(anc.begin(),anc.end(),"Patches.RTP")==1);
     std::vector<const char*> ap;for(auto& a:anc)ap.push_back(a.c_str());
     HMODULE fp=load(L"fake_framepacing.dll",L"Nioh3FramePacingRows.dll");CHECK(fp!=nullptr);
     using SetFn=void(*)(const char* const*,int);((SetFn)GetProcAddress(fp,"FakeStSetAnchors"))(ap.data(),(int)ap.size());
     const int gn=modtabs::CfgGroupCount();
     std::vector<int> beforeAdv=plainRows(0,pAdvanced);
     CHECK(((InitFn)GetProcAddress(fp,"Nioh3Mod_Init"))(CoreApi())==1);
     std::vector<std::string> seen0,seen1;
     for(const auto& a:anchorsOf(0,pAdvanced))if(std::find(anc.begin(),anc.end(),a)!=anc.end())seen0.push_back(a);
     for(int g=0;g<gn;++g)for(const auto& a:anchorsOf(1,pCfgFirst+g))if(std::find(anc.begin(),anc.end(),a)!=anc.end())seen1.push_back(a);
     for(const auto& a:anc)CHECK(std::count(seen1.begin(),seen1.end(),a)==1);
     std::sort(seen0.begin(),seen0.end());
     CHECK((seen0==std::vector<std::string>{"General.AiApproachReal","General.AiClock120","General.AiStepReal","General.FullRate120","Patches.PollFix","Patches.RTP","Patches.TR"}));
     setFlag("FramePacing",0);CHECK(plainRows(0,pAdvanced)==beforeAdv);
     for(int g=0;g<gn;++g)for(const auto& a:anchorsOf(1,pCfgFirst+g))CHECK(std::find(anc.begin(),anc.end(),a)==anc.end());
     setFlag("FramePacing",1);
     unpub("section.EngineFix.Game.FramePacing");}
    // Shader Optimizer owns the 6 ShaderSwap / ShaderHot rows: dynamically shown on those two section pages, gone when off.
    {std::vector<std::string> anc;
     for(int i=0;i<places::kRowN;++i)if(const int id=places::IdForIdx(i);places::OwnedBy(id,"FpsShaders")){anc.push_back(places::Anchor(id));CHECK(places::DefOf(id)&&places::DefOf(id)->label[0]);}
     CHECK(anc.size()==6);
     std::vector<const char*> ap;for(auto& a:anc)ap.push_back(a.c_str());
     HMODULE fs=load(L"fake_fpsshaders.dll",L"Nioh3FpsShaders.dll");CHECK(fs!=nullptr);
     using SetFn=void(*)(const char* const*,int);((SetFn)GetProcAddress(fs,"FakeStSetAnchors"))(ap.data(),(int)ap.size());
     CHECK(((InitFn)GetProcAddress(fs,"Nioh3Mod_Init"))(CoreApi())==1);
     int moved=0;
     for(const char* sec:{"ShaderSwap","ShaderHot"}){
      const int g=places::CfgGroupOf(sec);CHECK(g>=0);
      const auto a=anchorsOf(1,pCfgFirst+g);
      for(const auto& s:anc)if(std::find(a.begin(),a.end(),s)!=a.end())++moved;
      setFlag("FpsShaders",0);for(const auto& s:anchorsOf(1,pCfgFirst+g))CHECK(std::find(anc.begin(),anc.end(),s)==anc.end());setFlag("FpsShaders",1);}
     CHECK(moved==4+2);
     unpub("section.EngineFix.Gpu.FpsShaders");}
    // Diagnostics owns 64 rows: every one appears dynamically on its by-ini-section page + curated Advanced/Report slots; off = all gone.
    {std::vector<std::string> anc;
     for(int i=0;i<places::kRowN;++i)if(const int id=places::IdForIdx(i);places::OwnedBy(id,"Diagnostics")){anc.push_back(places::Anchor(id));CHECK(places::DefOf(id)&&places::DefOf(id)->label[0]);}
     CHECK(anc.size()==64);
     std::vector<const char*> ap;for(auto& a:anc)ap.push_back(a.c_str());
     HMODULE d1=load(L"fake_diagnostics.dll",L"Nioh3DiagRows.dll");CHECK(d1);
     using SetFn=void(*)(const char* const*,int);
     ((SetFn)GetProcAddress(d1,"FakeStSetAnchors"))(ap.data(),(int)ap.size());
     CHECK(((InitFn)GetProcAddress(d1,"Nioh3Mod_Init"))(CoreApi())==1);
     const int gn=modtabs::CfgGroupCount();
     std::vector<std::string> seen1;
     for(int g=0;g<gn;++g)for(const auto& a:anchorsOf(1,pCfgFirst+g))if(std::find(anc.begin(),anc.end(),a)!=anc.end())seen1.push_back(a);
     for(const auto& a:anc)CHECK(std::count(seen1.begin(),seen1.end(),a)==1);
     const auto adv=anchorsOf(0,pAdvanced),rep=anchorsOf(0,pReportTab);
     CHECK(std::count(adv.begin(),adv.end(),"Patches.FileLinger")==1&&std::count(rep.begin(),rep.end(),"Debug.AssetLog")==1);
     setFlag("Diagnostics",0);
     for(int g=0;g<gn;++g)for(const auto& a:anchorsOf(1,pCfgFirst+g))CHECK(std::find(anc.begin(),anc.end(),a)==anc.end());
     setFlag("Diagnostics",1);
     unpub("section.EngineFix.Cpu.Diagnostics");}
    // Skip Load Prompt owns its 3 rows: dynamically on QoL + General section page; off = gone.
    {HMODULE sl=load(L"fake_skiploadprompt.dll",L"Nioh3SkipLoadPrompt.dll");CHECK(sl);
     const auto beforeQol=plainRows(0,pQolGeneral);
     CHECK(((InitFn)GetProcAddress(sl,"Nioh3Mod_Init"))(CoreApi())==1);setFlag("SkipLoadPrompt",1);
     const auto qol=anchorsOf(0,pQolGeneral);
     const int gGen=places::CfgGroupOf("General");CHECK(gGen>=0);
     const auto gen=anchorsOf(1,pCfgFirst+gGen);
     for(const char* a:{"General.AutoContinueLoad","General.SkipStartLogos","General.ShortDeath"})
      CHECK(std::count(qol.begin(),qol.end(),a)==1&&std::count(gen.begin(),gen.end(),a)==1);
     setFlag("SkipLoadPrompt",0);CHECK(plainRows(0,pQolGeneral)==beforeQol);setFlag("SkipLoadPrompt",1);
     // the three stand together on QoL & Visuals > QoL, and nowhere on the performance pages
     for(const char* key:{"SkipStartLogos","ShortDeath"}){
      const int id=places::Row("General",key);CHECK(id>=0&&places::OwnedBy(id,"SkipLoadPrompt")&&places::Row("Patches",key)<0);
      const auto qolRows=plainRows(0,pQolGeneral);const int at=secs::MapId(id,false);
      const auto it=std::find(qolRows.begin(),qolRows.end(),at),first=std::find(qolRows.begin(),qolRows.end(),secs::MapId(kAutoCont,false));
      CHECK(at>=0&&it!=qolRows.end()&&first!=qolRows.end()&&it-first>=1&&it-first<=2);
      for(int p:{pSettings,pAdvanced}){const auto pRows=plainRows(0,p);CHECK(std::find(pRows.begin(),pRows.end(),at)==pRows.end());}
      Change(at,0);CHECK(LessWaitingOn());Change(at,0);CHECK(!LessWaitingOn());}
     plainRows(0,pQolGeneral);const int row=secs::MapId(kAutoCont,true);CHECK(row>=0&&!LessWaitingOn());
     Change(row,0);CHECK(LessWaitingOn()&&!strcmp(secs::RowOf(row)->value,"ON"));
     Change(row,0);CHECK(!LessWaitingOn());}}
   modtabs::g_dirOverride=d;modtabs::g_loaded=false;Open("own mod tabs");
   int st=-1,dp=-1,wp=-1;
   for(int i=0;i<modtabs::TabCount();++i){const std::string& nm=modtabs::g_tabs[i].m.name;if(nm=="StyleMeter")st=i;if(nm=="DpsMeter")dp=i;if(nm=="CombatFlow")wp=i;}
   CHECK(st>=0&&dp>=0&&wp>=0);
   CHECK(st>=0&&modtabs::g_tabs[st].m.rows.size()==24&&modtabs::g_tabs[st].m.comboRows.size()==2);  // every [StyleMeter] key; two are on the Mod Combos page only
   CHECK(!strcmp(ModTabSvcName(st),"page.StyleMeter")&&ModTabProvider(st)&&ModTabProvider(wp)&&!ModTabProvider(dp));
   {   // "Reset all mods" keeps what Mod Forge's keeps (menu_reset_keeps_gen.h)
    auto has=[&](const char* mod,const wchar_t* key){int c=0;resetrows::EachMod(mod,[&](const resetrows::Mod& m){for(const auto& r:m.rows)c+=r.key==key;});return c;};
    CHECK(has("StyleMeter",L"ShowMeter")==1&&has("CombatFlow",L"Enabled")==0&&has("CombatFlow",L"Dodge")==1);
    CHECK(resetrows::KeptAnchor("General.Enabled")&&resetrows::KeptAnchor("Menu.HideGameHud")&&!resetrows::KeptAnchor("Menu.Scale")&&resetrows::Kept("spawns","WorldCode")&&!resetrows::Kept("ComboTrials","WorldCode"));
   }
   auto count=[&](const int* r,int k,int want){int c=0;for(int i=0;i<k;++i)c+=r[i]==want;return c;};
   for(int trOn=0;trOn<2;++trOn)for(int br=0;br<2;++br){
    if(trOn&&!tr){tr=load(L"fake_training.dll",L"Nioh3Training.dll");CHECK(tr!=nullptr);}
    if(br)hf::There();else hf::Gone();
    // the Mods hub: one entry each, the manifest tab; nothing else of theirs
    g_pages.Reset();g_sel=kModsTabRow;Change(kModsTabRow,0);CHECK(g_pages.page==pModsList);
    int hr[kMenuRowCap];const int hn=PageRows(hr,true);
    CHECK(count(hr,hn,kModTabFirst+st)==1&&count(hr,hn,kModTabFirst+dp)==1&&count(hr,hn,kModTabFirst+wp)==1);
    for(int k=0;k<hn;++k)CHECK(HostedSlot(hr[k])<0||(pageroute::g_pageSlot[HostedSlot(hr[k])].mod!="StyleMeter"&&pageroute::g_pageSlot[HostedSlot(hr[k])].mod!="CombatFlow"));
    // the tab strip (every pack): one each
    {PackTab p[kMaxPacks];const int pn=BuildAllPackTabs(p,kMaxPacks);int cs=0,cd=0,cw=0,ch=0;
     for(int i=0;i<pn;++i)for(int j=0;j<p[i].subCount;++j){const int v=p[i].subs[j];cs+=v==kModTabFirst+st;cd+=v==kModTabFirst+dp;cw+=v==kModTabFirst+wp;if(const int hs=HostedSlot(v);hs>=0)ch+=pageroute::g_pageSlot[hs].mod=="StyleMeter"||pageroute::g_pageSlot[hs].mod=="CombatFlow";}
     CHECK(cs==1&&cd==1&&cw==1&&ch==0);}
    // each entry opens that mod's own tab (pModPage), never One boss; the provider row only where a provider is published
    for(int t:{st,dp,wp}){g_pages.Reset();g_sel=kModsTabRow;Change(kModsTabRow,0);hf::posted=rmb::OpenMenu;
     Change(kModTabFirst+t,0);CHECK(g_pages.page==pModPage&&g_modTab==t&&!g_rematchPage&&hf::posted==rmb::OpenMenu);
     int r[kMenuRowCap];const int k=PageRows(r,true);
     CHECK(count(r,k,kModItemFirst)==1&&count(r,k,kModPageRow)==(t!=dp));
     if(t==st)CHECK(r[0]==kModItemFirst&&r[1]==kModPageRow);  // Best scores near the top
     if(t==wp){int on=-1,at=0;const auto& w=modtabs::g_tabs[wp].m.rows;for(int i=0;i<(int)w.size();++i)if(w[i].key=="Enabled")on=i;
      while(at<k&&r[at]!=kModPageRow)++at;
      CHECK(on>0&&r[0]==kModItemFirst&&at>0&&at<k&&r[at-1]==kModItemFirst+on);}  // Weapon slots right under Extra Weapons: Turn on
     if(t==st){auto*pv=const_cast<N3PageProvider*>(ModTabProvider(st));const char*was=pv->title;DWORD old=0;CHECK(VirtualProtect(&pv->title,sizeof pv->title,PAGE_READWRITE,&old));
      pv->title="Advanced";int a[kMenuRowCap];const int an=PageRows(a,true);pv->title=was;VirtualProtect(&pv->title,sizeof pv->title,old,&old);
      CHECK(an==k&&an>3&&a[an-3]==kModPageRow&&a[an-2]==kResetModRow&&a[an-1]==kBackRow&&a[1]!=kModPageRow);}}  // a page called Advanced stands last
   }
   hf::Gone();
   // turning Style Meter off (Core flag) takes its page row away; Combat Flow keeps its own (rule 13)
   setFlag("StyleMeter",0);
   {g_pages.Reset();g_modTab=st;g_pages.Enter(pModPage,0);int r[kMenuRowCap];int k=PageRows(r,true);CHECK(count(r,k,kModPageRow)==0);
    g_modTab=wp;k=PageRows(r,true);CHECK(count(r,k,kModPageRow)==1);}
   setFlag("StyleMeter",1);
   // Mod off in Mod Forge ([Mods] -> Core flag) = tab gone from the strip and the Mods hub; the others stay; the Mods page row stays
   {auto inStrip=[&](int dest){PackTab p[kMaxPacks];const int pn=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<pn;++i)for(int j=0;j<p[i].subCount;++j)c+=p[i].subs[j]==dest;return c;};
    auto hasPack=[&](const char* l){PackTab p[kMaxPacks];const int pn=BuildAllPackTabs(p,kMaxPacks);int c=0;for(int i=0;i<pn;++i)c+=p[i].label==l;return c;};
    auto inHub=[&](int dest){g_pages.Reset();g_sel=kModsTabRow;Change(kModsTabRow,0);int r[kMenuRowCap];const int k=PageRows(r,true);return count(r,k,dest);};
    int si=-1;for(int i=0;i<(int)modtabs::g_names.size();++i)if(modtabs::g_names[i]=="StyleMeter")si=i;
    setFlag("StyleMeter",0);
    CHECK(inHub(kModTabFirst+st)==0&&inHub(kModTabFirst+dp)==1&&inHub(kModTabFirst+wp)==1&&si>=0&&inHub(kModsOnFirst+si)==1);
    CHECK(inStrip(kModTabFirst+st)==0&&inStrip(kModTabFirst+dp)==1&&inStrip(kModTabFirst+wp)==1);
    // a third-party manifest mod follows the same rule
    int fo=-1;for(int i=0;i<modtabs::TabCount();++i)if(modtabs::g_tabs[i].m.name=="Foo")fo=i;
    CHECK(fo>=0&&inStrip(kModTabFirst+fo)==1);setFlag("Foo",0);CHECK(inStrip(kModTabFirst+fo)==0&&inHub(kModTabFirst+fo)==0);setFlag("Foo",1);CHECK(inStrip(kModTabFirst+fo)==1);
    // pack off: every mod and feature of HUD & Overlays off = its top tab gone; the FPS page moves to Engine Fix, exactly once
    auto cfg=[&](const char* key)->std::string&{const int id=places::Row(nullptr,key);static std::string none;return places::OwnedBy(id,"Menu")?places::Own(id).text:none;};
    const std::string cd0=cfg("ControllerDisplay"),id0=cfg("InputDisplay"),ho0=cfg("HideOverlaysInGameMenus"),hg0=cfg("HideGameHud");
    cfg("ControllerDisplay")="0";cfg("InputDisplay")="0";cfg("HideOverlaysInGameMenus")="0";cfg("HideGameHud")="0";
    CHECK(hasPack("HUD & Overlays")==1&&inStrip(kPageRow+pOvFps)==1);  // DPS Meter still on
    setFlag("DpsMeter",0);setFlag("FrameMeter",0);setFlag("StyleMeter",0);
    CHECK(hasPack("HUD & Overlays")==0&&inStrip(kPageRow+pOvFps)==1&&inStrip(kPageRow+pOvController)==0);
    cfg("InputDisplay")="1";CHECK(hasPack("HUD & Overlays")==1&&inStrip(kPageRow+pOvFps)==1);
    cfg("InputDisplay")="0";g_pages.Reset();g_pages.Enter(pOvInput,0);CHECK(hasPack("HUD & Overlays")==1);  // standing on its page keeps it
    g_pages.Reset();CHECK(hasPack("HUD & Overlays")==0);
    cfg("ControllerDisplay")=cd0;cfg("InputDisplay")=id0;cfg("HideOverlaysInGameMenus")=ho0;cfg("HideGameHud")=hg0;
    for(const char* m:{"StyleMeter","DpsMeter","FrameMeter"})setFlag(m,1);
    CHECK(hasPack("HUD & Overlays")==1&&inStrip(kModTabFirst+st)==1);
    // QoL & Visuals: gone only when its mods and all of its features are off
    const std::string a0=cfg("GameMenuRepeat"),b0=cfg("HideOverlaysInGameMenus"),c0=cfg("HideGameHud");
    const int pt=extraperf::Level(extraperf::kParticles);extraperf::SetLevel(extraperf::kParticles,0);
    cfg("GameMenuRepeat")="0";cfg("HideOverlaysInGameMenus")="0";cfg("HideGameHud")="0";
    for(const char* m:{"CamKi","ColorFilters","Weather"})setFlag(m,0);
    CHECK(hasPack("QoL & Visuals")==0);cfg("GameMenuRepeat")="1";CHECK(hasPack("QoL & Visuals")==1);cfg("GameMenuRepeat")="0";
    {const int sl=secs::MapId(kAutoCont,true);CHECK(sl>=0);Change(sl,0);CHECK(hasPack("QoL & Visuals")==1);  // the load prompt skip counts while it is on
     setFlag("SkipLoadPrompt",0);secs::RefreshAll();CHECK(hasPack("QoL & Visuals")==0);setFlag("SkipLoadPrompt",1);secs::RefreshAll();Change(sl,0);CHECK(hasPack("QoL & Visuals")==0);}
    for(const char* m:{"CamKi","ColorFilters","Weather"})setFlag(m,1);
    cfg("GameMenuRepeat")=a0;cfg("HideOverlaysInGameMenus")=b0;cfg("HideGameHud")=c0;extraperf::SetLevel(extraperf::kParticles,pt);}
   // When= (n3manifest.h): a row that does nothing now is grey, says so and says what it needs; the other rows stay as they are
   {g_pages.Reset();g_modTab=st;g_pages.Enter(pModPage,0);int r[kMenuRowCap];PageRows(r,true);
    n3m::Row& w=modtabs::g_tabs[st].m.rows[1];g_sel=kModItemFirst+1;
    modtabs::g_vals[0]=0;w.when=0;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("(not used)")>=0&&FindSub("It needs Show on screen: ON.")>=0);
    modtabs::g_vals[0]=1;osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0&&FindSub("(not used)")<0&&FindSub("It needs")<0);
    w.when=-1;}
   // Style Meter > Best scores: drawn by the Style Meter's own provider inside the Style Meter tab
   g_pages.Reset();g_modTab=st;g_pages.Enter(pModPage,0);g_sel=kModPageRow;
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(FindSub("Best scores")>=0&&FindSub("A: open")>=0);
   // on the Style Meter's tab its own overlays stay on screen, everybody else's hide; on another tab its hide too
   {const auto row0=modrows::row;const auto o=g_open;const int hide0=g_cfg.ovModMenuHide;g_open=1;g_cfg.ovModMenuHide=1;
    modrows::row.name="StyleMeter";modrows::row.image=sm;modrows::row.state=N3MOD_LOADED;
    CHECK(CoreApi()->svc_publish(N3_MODULES_SVC,N3_MODULES_VERSION,&modrows::table,(uint32_t)sizeof modrows::table,"Core")==1);
    const void* smCode=(const void*)GetProcAddress(sm,"g_fakeShown");const void* mine=(const void*)&modrows::Count;
    OverlayPageFrame();CHECK(!strcmp(OpenPageMod(),"StyleMeter")&&!OverlaysHidden(smCode)&&OverlaysHidden(mine)&&OverlaysHidden());
    g_modTab=dp;OverlayPageFrame();CHECK(!strcmp(OpenPageMod(),"DpsMeter")&&OverlaysHidden(smCode));g_modTab=st;
    g_pages.page=pRoot;OverlayPageFrame();CHECK(!*OpenPageMod()&&OverlaysHidden(smCode));g_pages.page=pModPage;
    g_open=0;OverlayPageFrame();CHECK(!OverlaysHidden(smCode)&&!OverlaysHidden(mine));
    unpub(N3_MODULES_SVC);modrows::row=row0;g_open=o;g_cfg.ovModMenuHide=hide0;}
   Change(kModPageRow,0);CHECK(g_rematchPage&&g_hostTab==kModTabFirst+st&&CurrentDest()==kModTabFirst+st&&g_activeHost==pageroute::kSlots+st);
   CHECK(RefreshRematchHost(Now())&&(g_rematchView.flags&rmb::Open));
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   CHECK(FindSub("Yamagata Masakage")>=0&&FindSub("2 scores")>=0&&FindSub("Best scores (style meter result cards)")>=0);
   CHECK(PostRematchAction(rmb::Accept)&&RefreshRematchHost(Now()));
   osd::drawnTexts.clear();CHECK(DrawImpl(1920,1080)>0);CHECK(FindSub("Best scores - Yamagata Masakage")>=0&&FindSub("Delete all scores")>=0);
   int* shown=(int*)GetProcAddress(sm,"g_fakeShown");int* deleted=(int*)GetProcAddress(sm,"g_fakeDeleted");CHECK(shown&&deleted);
   CHECK(PostRematchAction(rmb::Down)&&RefreshRematchHost(Now())&&PostRematchAction(rmb::Left)&&RefreshRematchHost(Now()));
   CHECK(*deleted==-9&&strstr(g_rematchView.toast,"Press Left again"));  // first Left only asks
   CHECK(PostRematchAction(rmb::Left)&&RefreshRematchHost(Now())&&*deleted==1&&strstr(g_rematchView.toast,"Score deleted"));
   // B on the provider's first page comes back to the Style Meter tab (the menu stays open)
   CHECK(PostRematchAction(rmb::Back)&&RefreshRematchHost(Now())&&PostRematchAction(rmb::Back)&&RefreshRematchHost(Now())&&!(g_rematchView.flags&rmb::Open));
   g_pressed=0;OnPresentImpl();CHECK(g_open&&!g_rematchPage&&g_pages.page==pModPage&&g_modTab==st&&CurrentDest()==kModTabFirst+st);
   OnPresentImpl();CHECK(g_activeHost==-1);  // no hosted page on screen: the home host again
   // A on a score shows its card and the menu closes (CLOSE_REQ)
   Change(kModPageRow,0);CHECK(RefreshRematchHost(Now())&&PostRematchAction(rmb::Accept)&&RefreshRematchHost(Now())&&PostRematchAction(rmb::Accept)&&RefreshRematchHost(Now()));
   CHECK(*shown==0&&(g_rematchView.flags&rmb::CloseRequested));
   g_pressed=0;OnPresentImpl();CHECK(!g_rematchPage&&!g_open);
   // Combat Flow > Weapon slots: pick weapon 3, A sets it through the mod's own EwSetRing
   Open("own mod tabs");g_pages.Reset();g_modTab=wp;g_pages.Enter(pModPage,0);g_sel=kModPageRow;
   Change(kModPageRow,0);CHECK(g_rematchPage&&g_activeHost==pageroute::kSlots+wp&&RefreshRematchHost(Now()));
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   CHECK(FindSub("Weapon slots")>=0&&FindSub("Weapon 3 (extra)")>=0&&FindSub("(empty)")>=0&&FindSub("Samurai")>=0&&FindSub("(in your hands)")>=0);
   int* setBag=(int*)GetProcAddress(ew,"g_fakeSetBag");CHECK(setBag!=nullptr);
   for(uint32_t a:{(uint32_t)rmb::Down,(uint32_t)rmb::Down,(uint32_t)rmb::Down,(uint32_t)rmb::Accept})CHECK(PostRematchAction(a)&&RefreshRematchHost(Now()));
   CHECK(*setBag==-9&&strstr(g_rematchView.toast,"Pick a weapon"));
   CHECK(PostRematchAction(rmb::Right)&&RefreshRematchHost(Now())&&PostRematchAction(rmb::Accept)&&RefreshRematchHost(Now()));
   CHECK(*setBag==9&&strstr(g_rematchView.toast,"Samurai extra weapon: Odachi"));
   // Combat Flow unpublished (mod gone): its row disappears, nothing else changes
   CloseRematchHostPage();OnPresentImpl();unpub("page.CombatFlow");
   {int r[kMenuRowCap];const int k=PageRows(r,true);CHECK(count(r,k,kModPageRow)==0);}
   Close("own mod tabs");modtabs::g_dirOverride.clear();modtabs::g_loaded=false;
   if(tr)FreeLibrary(tr);
   for(const wchar_t* f:{L"Nioh3Training.dll",L"Mods\\DpsMeter\\manifest.ini",L"Mods\\CombatFlow\\manifest.ini"})DeleteFileW((d+f).c_str());
   RemoveDirectoryW((d+L"Mods\\DpsMeter").c_str());RemoveDirectoryW((d+L"Mods\\CombatFlow").c_str());
   CHECK(put(d+L"Mods\\StyleMeter\\manifest.ini","[Mod]\nName=StyleMeter\nDisplayName=Style Meter\nDll=Nioh3StyleMeter.dll\n"));}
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
   CHECK(Find("Z")>=0&&Find("C")>=0);  // Row 2 flanked by Z / C in keyboard modality
   CHECK(KeyBitForVk('Z',false)==K_SUB_PREV&&KeyBitForVk('C',false)==K_SUB_NEXT);
   CHECK(KeyBitForVk(VK_OEM_4,false)==K_SUB_PREV&&KeyBitForVk(VK_OEM_6,false)==K_SUB_NEXT);
   // Click CPU sub-tab directly
   int cpuHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitSub&&g_hits[i].id==1){cpuHit=i;break;}
   CHECK(cpuHit>=0);
   CHECK(HandleMouse(g_hits[cpuHit].x+4.f,g_hits[cpuHit].y+4.f,true,false,0,true,Now()+20));
   CHECK(g_pages.page==pAdvanced);
   // Click Menu pack tab, then click right half of Menu width stepper -> 84 -> 88 cols; left half -> 84 cols
   int menuHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitPack&&g_hits[i].id==1){menuHit=i;break;}
   CHECK(menuHit>=0&&HandleMouse(g_hits[menuHit].x+4.f,g_hits[menuHit].y+4.f,true,false,0,true,Now()+30)&&g_pages.page==pMenuLayout);
   osd::drawnTexts.clear();osd::drawnTextColor.clear();CHECK(DrawImpl(1920,1080)>0);
   int wHit=-1;for(int i=0;i<g_hitN;++i)if(g_hits[i].kind==kHitFlatRow&&g_hits[i].id==kMenuWidthRow){wHit=i;break;}
   CHECK(wHit>=0&&g_hits[wHit].stepper&&g_cfg.panelCols==84);
   CHECK(HandleMouse(g_hits[wHit].valMidX+4.f,g_hits[wHit].y+4.f,true,false,0,true,Now()+40)&&g_cfg.panelCols==88);
   CHECK(HandleMouse(g_hits[wHit].valX+4.f,g_hits[wHit].y+4.f,true,false,0,true,Now()+50)&&g_cfg.panelCols==84);
   // Mouse wheel scrolls selection down/up (both inside the panel and anywhere on screen while menu is open)
   const int sel0=g_sel;
   CHECK(HandleMouse(g_panelX+10.f,g_panelY+10.f,false,false,-1,false,Now()+60)&&g_sel!=sel0);
   CHECK(HandleMouse(g_panelX+10.f,g_panelY+10.f,false,false,+1,false,Now()+70)&&g_sel==sel0);
   CHECK(HandleMouse(g_panelX+g_panelW+200.f,g_panelY+10.f,false,false,-1,false,Now()+72)&&g_sel!=sel0);
   CHECK(HandleMouse(g_panelX+g_panelW+200.f,g_panelY+10.f,false,false,+1,false,Now()+74)&&g_sel==sel0);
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
