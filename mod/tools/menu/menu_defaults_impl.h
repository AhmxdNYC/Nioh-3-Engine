// #83530 page-scoped restoration using defaults embedded from packaged INIs.
#pragma once
// The rows "Reset this page", "Reset this mod", "Reset all mods": words, question and refusal are the reset service's (shared/reset_svc.h); here is what the
// menu itself resets: its own settings, its layout, the page sections, and through menu/reset_rows.h the rows of every manifest.
char g_defaultsNote[320] = "";      // what the last press said, shown under the list on the page it was pressed on
int g_defaultsPage=-1,g_defaultsTab=-1;
void DefaultsNoteHere(){g_defaultsPage=g_pages.page;g_defaultsTab=g_modTab;}
const char* DefaultsNote(const char* none){return g_defaultsNote[0]&&g_defaultsPage==g_pages.page&&g_defaultsTab==g_modTab?g_defaultsNote:none;}
int DefaultCatalogIndex(int id) {
    for(int i=0;i<kConfigN;++i) if(kConfigSettings[i].legacy==id) return i;
    return -1;
}
const char* DefaultConfigText(int index) {
    return kConfigSettings[index].initial;  // the shipped Nioh3Menu.ini has the same (mod/settings/test_catalog.py)
}
bool ResettableRow(int id) {
    if(secs::IsRow(id)) return secs::Resettable(id);  // a page section: its owner resets it (secs::ResetOnPage)
    if(id>=kSettingRow&&id<kSettingRow+kPlaceN) return ConfigIndex(id)>=0&&ConfigDef(id)->kind!=setting_ui::Kind::Manual;
    if(id<0||id==kPage||id==kSave||ReadOnly(id))return false;
    return DefaultCatalogIndex(id)>=0;
}
void ResetLegacyDefault(int id,const char* text) {
    const int raw=atoi(text);auto& o=osd::Overlay();
    switch(id) {
    case kFps:o.fpsCounter=raw;break;case kFrameTime:o.frameTime=raw;break;case kSpeed:o.speed=raw;break;
    case kPos:o.pos=!strcmp(text,"TopRight")?1:!strcmp(text,"BottomLeft")?2:!strcmp(text,"BottomRight")?3:0;break;
    case kScale:o.scale=(float)atof(text);break;
    case kOffX:o.offX=raw;o.offUser=true;break;case kOffY:o.offY=raw;o.offUser=true;break;
    case kHint:g_cfg.pauseHint=raw;break;case kFreeze:g_cfg.freezeGame=raw;break;
    default:break;
    }
}
void ResetConfigDefault(int index) {
    const auto& d=kConfigSettings[index];
    if(d.kind==setting_ui::Kind::Manual)return;
    const char* initial=DefaultConfigText(index);
    g_configValues.values[(size_t)index]={initial,true};
    if(d.legacy>=0)ResetLegacyDefault(d.legacy,initial);
    else ApplyConfigValue(index);
    bool slider=false;
    if(const colorrow::Own* o=colorrow::OwnOf(index,&slider);o&&!slider)for(int sub:o->sub)ResetConfigDefault(sub);  // its sliders, also while they are closed
}
void ResetCurrentPage() {
    int rows[kMenuRowCap];const int n=PageRowsBody(rows,false);int changed=0;
    for(int i=0;i<n;++i) {
        const int id=rows[i];if(!ResettableRow(id))continue;
        const int own=ConfigIndex(id),index=own>=0?own:DefaultCatalogIndex(id);
        if(index>=0){ResetConfigDefault(index);++changed;continue;}
    }
    changed+=secs::ResetOnPage(rows,n);  // page sections: each owner resets its own rows and saves its own ini
    AfterSection();
    g_dirty=changed>0||g_dirty;
    DefaultsNoteHere();
    snprintf(g_defaultsNote,sizeof g_defaultsNote,"This page is at its defaults again (%d settings). Saved when the menu closes. A few work only after a restart.",changed);
    MLOG("defaults page %d: %s",g_pages.page,g_defaultsNote);
}
// ---- the menu's own settings, all of them ----
struct LayoutDefault { int* v; int def; };
std::vector<LayoutDefault> LayoutDefaults() {
    const Cfg d;
    return {{&g_cfg.panelCols,d.panelCols},{&g_cfg.panelDock,d.panelDock},{&g_cfg.panelPosX,d.panelPosX},{&g_cfg.panelPosY,d.panelPosY},{&g_cfg.panelHeightPct,d.panelHeightPct},
            {&g_cfg.lookHeightPct,d.lookHeightPct},{&g_cfg.lookPosY,d.lookPosY}};
}
bool LegacyMoved(int id,const char* text) {  // these live outside g_configValues while the menu is open
    const int raw=atoi(text);const auto& o=osd::Overlay();
    switch(id) {
    case kFps:return (o.fpsCounter!=0)!=(raw!=0);case kFrameTime:return (o.frameTime!=0)!=(raw!=0);case kSpeed:return (o.speed!=0)!=(raw!=0);
    case kPos:return strcmp(osd::PositionName(o.pos),text)!=0;case kScale:return std::fabs(o.scale-(float)atof(text))>.01f;
    case kHint:return g_cfg.pauseHint!=raw;case kFreeze:return (g_cfg.freezeGame!=0)!=(raw!=0);
    default:return false;
    }
}
// How the menu opens is on the Hotkeys page and stays; so does whether there is a menu at all.
bool StaysOnResetAll(const setting_ui::Def& d) {
    if(resetrows::Kept(d.section,d.key))return true;
    if(strcmp(d.section,"Menu"))return false;
    for(const char* k:{"Key","KeyTripleTap","Gesture","TapWindowMs","TapGapMs","SwallowTaps","HoldButton","HoldSeconds"})if(!strcmp(d.key,k))return true;
    return false;
}
bool ConfigMoved(int i) {
    const auto& d=kConfigSettings[i];
    if(d.kind==setting_ui::Kind::Manual||StaysOnResetAll(d))return false;
    if(d.legacy>=0)return LegacyMoved(d.legacy,DefaultConfigText(i));
    return !catsec::AtDefault(d,g_configValues.values[(size_t)i].text,DefaultConfigText(i));
}
int MenuSettingsMoved() {
    int n=secs::Moved()+(g_cfg.look!=0)+(!g_cfg.rememberPos)+(!g_cfg.tabOrder.empty()||!g_cfg.tabHidden.empty());
    for(const auto& l:LayoutDefaults())n+=*l.v!=l.def;
    for(int i=0;i<kConfigN;++i)n+=ConfigMoved(i);
    return n;
}
int ResetMenuSettings() {
    const int failed=secs::ResetMoved();
    for(const auto& l:LayoutDefaults())*l.v=l.def;
    g_cfg.look=0;g_cfg.rememberPos=1;g_cfg.tabOrder.clear();g_cfg.tabHidden.clear();
    for(int i=0;i<kConfigN;++i)if(ConfigMoved(i))ResetConfigDefault(i);
    AfterSection();
    g_dirty=true;
    return failed;
}
bool ARunIsOn() {  // the Trips tool holds a run's save, or a run is on
    const Nioh3CoreApi* c=CoreApi();
    const auto* s=NIOH3_CORE_HAS_V4(c)?static_cast<const N3SessionApi*>(N3SvcGet(c,N3_SESSION_SVC,1)):nullptr;
    return s&&(s->on()&N3SESSION_RUN);
}
void ResetHost() {
    auto& h=resetsvc::g_host;
    h.differ=resetrows::Differ;h.reset=resetrows::Reset;h.harmless=resetrows::Harmless;
    h.menuDiffer=MenuSettingsMoved;h.menuReset=ResetMenuSettings;h.running=ARunIsOn;
    h.log=[](const char* line){MLOG("%s",line);};
}
// "Reset this mod" on the page of a mod's manifest: it has rows with a default, or settings of its own
bool ModCanReset(int tab) {
    if(tab<0||tab>=modtabs::TabCount()||modtabs::g_tabs[tab].autoTab||modtabs::g_tabs[tab].chartTab)return false;
    const char* name=modtabs::g_tabs[tab].m.name.c_str();
    return resetrows::Has(name)||resetcalc::Find(resetsvc::Owners(),name)>=0;
}
void PressReset(int id) {
    DefaultsNoteHere();
    if(id==kResetAllRow){resetsvc::PressAll(g_defaultsNote,(int)sizeof g_defaultsNote);return;}
    if(!ModCanReset(g_modTab))return;
    const auto& m=modtabs::g_tabs[g_modTab].m;
    resetsvc::PressMod(m.name.c_str(),m.display.empty()?m.name.c_str():m.display.c_str(),g_defaultsNote,(int)sizeof g_defaultsNote);
}
