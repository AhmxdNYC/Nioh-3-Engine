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
    return DefaultCatalogIndex(id)>=0 || id==kRd || id==kPam || id==kPvis || id==kPsize || id==kVrs;
}
void ResetLegacyDefault(int id,const char* text) {
    const int raw=atoi(text);auto& o=osd::Overlay();
    if(IsExp(id)) {
        const int e=id-kXW6;
        const bool on=raw<0?g_host.wine:raw==1;
        g_expIni[e]=raw<0?(on?1:0):raw;g_expIni0[e]=g_expIni[e];g_expAuto[e]=raw<0;
        if(g_host.exp[e].enable)*g_host.exp[e].enable=on?1u:0u;
    } else if(IsEp(id))extraperf::SetLevel(id-kEp0,raw);
    else switch(id) {
    case kVrr:case kHitStop:case kW3:case kW3Mode:case kL1:case kF1:case kWk:
        if(Available(id))SetLiveBool(id,raw==1);break;
    case kR1:if(Available(id)){const int on=raw<0?(g_host.wine?1:0):raw==1;g_r1Auto=raw<0;g_r1AutoOn=on;
        *g_host.r1Timeout=on?(g_host.r1Default?g_host.r1Default:2u):0u;}break;
    case kFps:o.fpsCounter=raw;break;case kFrameTime:o.frameTime=raw;break;case kSpeed:o.speed=raw;break;
    case kPos:o.pos=!strcmp(text,"TopRight")?1:!strcmp(text,"BottomLeft")?2:!strcmp(text,"BottomRight")?3:0;break;
    case kScale:o.scale=(float)atof(text);break;
    case kOffX:o.offX=raw;o.offUser=true;break;case kOffY:o.offY=raw;o.offUser=true;break;
    case kHint:g_cfg.pauseHint=raw;break;case kFreeze:g_cfg.freezeGame=raw;break;
    case kAutoCont:if(Available(id))*g_host.autoContinue=(uint8_t)raw;break;
    case kWorkerCap:g_bootWorkerCap=raw;break;case kP12:g_bootP12=raw;break;
    case kL1Wine:g_l1WineAuto=raw<0;g_bootL1Wine=g_l1WineAutoVal=raw<0?(g_host.wine?1:0):raw;break;
    case kFgWine:g_fgWineAuto=raw<0;g_bootFgWine=g_fgWineAutoVal=raw<0?(g_host.wine?1:0):raw;break;case kFgQueue:g_bootFgQueue=raw;break;
    case kLat:o.maxLatencyAuto=raw<0;o.maxLatency=raw<0?(g_host.wine?1:0):raw;g_latBoot=o.maxLatency;break;
    case kFrameWarp:fwarp::SetMode(raw);break;
    case kGpu:if(Available(id))gpuopt::SetBatching(raw==1);break;
    case kGR2a:case kGR2b:case kGR1:if(Available(id))gpuopt::SetRewrite(id-kGR2a,raw==1);break;
    case kEpPre:g_selectedEpPreset=raw;extraperf::ApplyPreset(raw);break;
    case kSharp:extraperf::SetSharpLevel(raw);break;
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
        if(id==kRd){extraperf::SetRdPct((int)std::lround(atof(shipped_defaults::Get("ExtraPerf","RenderDistance","1.00"))*100));++changed;}
        else if(id==kPvis){extraperf::SetPvisPct(atoi(shipped_defaults::Get("ExtraPerf","ParticleVisibility","100")));++changed;}
        else if(id==kPsize){extraperf::SetPsizePct(atoi(shipped_defaults::Get("ExtraPerf","ParticleSize","100")));++changed;}
        else if(id==kPam){extraperf::SetPamPct(atoi(shipped_defaults::Get("ExtraPerf","ParticleAmount","100")));++changed;}
        else if(id==kVrs){g_vrsVals=vrsmenu::StrengthValues(vrsmenu::kDefaultStrength);/* #190505 default level 2 */g_vrsPresetOn=false;VrsValuesChanged();++changed;}
    }
    changed+=secs::ResetOnPage(rows,n);  // page sections: each owner resets its own rows and saves its own ini
    g_dirty=changed>0||g_dirty;
    snprintf(g_defaultsNote,sizeof g_defaultsNote,"Restored %d settings on this page%s. Saved on close; startup settings need a restart.",changed,missing?"; unavailable add-on settings were skipped":"");
    MLOG("defaults page %d: %s",g_pages.page,g_defaultsNote);
}
