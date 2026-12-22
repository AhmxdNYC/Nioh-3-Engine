// #83530 page-scoped restoration using defaults embedded from packaged INIs.
#pragma once
char g_defaultsNote[200] = "A: restore this page. Live values apply now; startup options apply after restart. Saved on menu close.";
int DefaultCatalogIndex(int id) {
    for(int i=0;i<kConfigN;++i) if(kConfigSettings[i].legacy==id) return i;
    return -1;
}
const char* DefaultConfigText(int index) {
    const auto& d=kConfigSettings[index];
    return shipped_defaults::Get(d.section,d.key,d.initial);
}
bool ResettableRow(int id) {
    if(secs::IsRow(id)) return secs::Resettable(id);  // a page section: its owner resets it (secs::ResetOnPage)
    if(id>=kSettingRow&&id<kSettingRow+kConfigN) return kConfigSettings[id-kSettingRow].kind!=setting_ui::Kind::Manual;
    if(id<0||id==kPage||id==kSave||id==kClose||ReadOnly(id))return false;
    return DefaultCatalogIndex(id)>=0;
}
void ResetLegacyDefault(int id,const char* text) {
    if(secs::PlaceOf(id)){secs::Reset(secs::MapId(id,false));return;}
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
}
void ResetCurrentPage() {
    int rows[kMenuRowCap];const int n=PageRowsBody(rows,false);int changed=0,missing=0;
    for(int i=0;i<n;++i) {
        const int id=rows[i];if(!ResettableRow(id))continue;
        if(id>=kSettingRow&&id<kSettingRow+kConfigN) {ResetConfigDefault(id-kSettingRow);++changed;continue;}
        const int index=DefaultCatalogIndex(id);
        if(index>=0){ResetConfigDefault(index);++changed;continue;}
    }
    changed+=secs::ResetOnPage(rows,n);  // page sections: each owner resets its own rows and saves its own ini
    for(int i=0;i<n;++i)if(secs::IsRow(rows[i]))AfterSection(secs::HostId(rows[i]));
    g_dirty=changed>0||g_dirty;
    snprintf(g_defaultsNote,sizeof g_defaultsNote,"Restored %d settings on this page%s. Saved on close; startup settings need a restart.",changed,missing?"; unavailable add-on settings were skipped":"");
    MLOG("defaults page %d: %s",g_pages.page,g_defaultsNote);
}
