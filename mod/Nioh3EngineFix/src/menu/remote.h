// ---- remote control (vpad pipe -> Present thread) ---------------------------------------------------------------------------
// One request at a time: the caller posts it (state 1), the Present thread takes it (2), runs it and marks it done (3).
struct RemoteReq {
    char key[48];
    char text[200];
    int set, value, rc;
    char reply[200];
};
RemoteReq g_rem;
SRWLOCK g_remLock = SRWLOCK_INIT;  // serialises Remote() callers
volatile LONG g_remState = 0;

void NormKey(const char* s, char* out, size_t n) {  // drop parentheses / spaces, upper case
    size_t k = 0;
    for (; *s && k + 1 < n; ++s)
        if (*s != '(' && *s != ')' && *s != ' ') out[k++] = (char)toupper((unsigned char)*s);
    out[k] = 0;
}
int FindItem(const char* key) {
    char want[48], have[48];
    NormKey(key, want, sizeof(want));
    if (!strcmp(want, "AUTOCONTINUELOAD")) return kAutoCont;
    if (!strcmp(want, "FPS")) return kFps;
    if (!strcmp(want, "FRAMETIME")) return kFrameTime;
    if (!strcmp(want, "SPEED")) return kSpeed;
    for (int id = 0; id < kCount; ++id) {  // enum order: kL1 / kF1 come before their Proton next-launch twins
        if (!kItems[id].tech[0]) continue;
        NormKey(kItems[id].tech, have, sizeof(have));
        if (!strcmp(want, have)) return id;
    }
    for (int e = 0; e < kNumExp; ++e) {
        char k[48];
        WideCharToMultiByte(CP_UTF8, 0, kExpIniKey[e], -1, k, (int)sizeof(k), nullptr, nullptr);
        NormKey(k, have, sizeof(have));
        if (!strcmp(want, have)) return kXW6 + e;
    }
    return -1;
}
// current value of a remotely settable item; false = not settable remotely
bool RemoteValue(int id, int& v) {
    osd::OverlaySettings& o = osd::Overlay();
    if (IsExp(id)) {
        const ExpFix& x = g_host.exp[id - kXW6];
        v = x.enable ? (*x.enable != 0) : (g_expIni[id - kXW6] != 0);
        return true;
    }
    if (IsEp(id)) {
        v = extraperf::Level(id - kEp0);
        return true;
    }
    if (id == kEpPre) {
        v = extraperf::MatchPreset();  // -1 = custom
        return true;
    }
    if (id == kRd) {
        v = extraperf::RdPct();  // 50..100; 50 is distance 0.50
        return true;
    }
    if (id == kPvis) {
        v = extraperf::PvisPct();  // 100 / 60 / 35 / 15 / 5
        return true;
    }
    if (id == kPsize) {
        v = extraperf::PsizePct();  // 100 / 80 / 60 / 40 / 25
        return true;
    }
    if (id == kPam) {
        v = extraperf::PamPct();  // 100 / 75 / 50 / 25 / 10 = the Particles level
        return true;
    }
    if (id == kSharp) {
        v = extraperf::SharpLevel();  // 0 game, 1..5 = 0.0 .. 1.0
        return true;
    }
    switch (id) {
        case kVrr: case kW3: case kW3Mode: case kL1: case kF1: case kWk: v = LiveBool(id) ? 1 : 0; return true;
        case kHitStop: v = LiveBool(kHitStop) ? 1 : 0; return true;  // GH #159 live vrr_hsOn
        case kR1: v = (int)*g_host.r1Timeout; return true;
        case kLat: v = o.maxLatency; return true;
        case kFrameWarp: v = fwarp::Mode(); return true;
        case kGpu: v = gpuopt::Batching() ? 1 : 0; return true;
        case kGR2a: case kGR2b: case kGR1: v = gpuopt::Rewrite(id - kGR2a) ? 1 : 0; return true;
        case kFps: v = o.fpsCounter ? 1 : 0; return true;
        case kFrameTime: v = o.frameTime ? 1 : 0; return true;
        case kSpeed: v = o.speed ? 1 : 0; return true;
        case kAutoCont: v = *g_host.autoContinue ? 1 : 0; return true;
        case kHint: v = g_cfg.pauseHint; return true;
        case kFreeze: v = g_cfg.freezeGame; return true;
        case kVrs: v = g_bootVrs ? 1 : 0; return true;
        case kWorkerCap: v = g_bootWorkerCap; return true;
        case kP12: v = g_bootP12; return true;
        case kL1Wine: v = g_bootL1Wine; return true;
        case kFgWine: v = g_bootFgWine; return true;
        case kFwp: v = g_bootFwp; return true;
        case kFgQueue: v = g_bootFgQueue; return true;
        default: return false;
    }
}
void LogItem(int id) {
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    MLOG("%s%s%s -> %s", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v);
}
// RunRemote helpers (split #161977)
static void RemoteHudIds(RemoteReq& q) {
    if (q.set) {
        char numeric[24];
        snprintf(numeric, sizeof(numeric), "%d", q.value);
        const char* ids = q.text[0] ? q.text : numeric;
        if (!hudhide::SetIdsLive(ids)) {
            snprintf(q.reply, sizeof(q.reply), "invalid HUD IDs: use comma-separated 0..255 or none; previous mask preserved");
            return;
        }
        hudhide::SyncIds(); // apply before acknowledging; this runs on Present
        if (g_log) g_log("HUD raw IDs -> %s (redirected=%d unavailable=%d)", ids,
            hudhide::g_redirected, hudhide::g_idsBad);
    }
    const auto* m = hudhide::g_extra;
    snprintf(q.reply, sizeof(q.reply), "HideHudIds mask=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X (%s; named toggles unchanged)",
        m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7],
        hudhide::g_idsBad ? "unavailable" : hudhide::g_redirected ? "redirected" : "off");
    q.rc = hudhide::g_idsBad ? -1 : 0;
}
static bool RemoteConfigRow(RemoteReq& q) {
    for (int i = 0; i < kConfigN; ++i) {  // catalog Choice rows live-applied by the menu (e.g. HideGameHud, HideHud*): 'menu set <key> 0|1'
        const auto& d = kConfigSettings[i];
        if (_stricmp(d.key, q.key) || d.apply != setting_ui::Apply::MenuLive || d.kind != setting_ui::Kind::Choice) continue;
        if (q.set && (atoi(g_configValues.values[(size_t)i].text.c_str()) != 0) != (q.value != 0)) ChangeConfig(i, 0);
        if (strcmp(d.key, "HideGameHud") && hudhide::ElemIndex(d.key) < 0)
            snprintf(q.reply, sizeof(q.reply), "%s = %s", d.key, g_configValues.values[(size_t)i].text.c_str());
        else  // #44877: HUD hide rows also report the widget-id redirect state
            snprintf(q.reply, sizeof(q.reply), "%s = %s (ids %s)", d.key, g_configValues.values[(size_t)i].text.c_str(),
                     hudhide::g_idsBad ? "unavailable" : hudhide::g_redirected ? "redirected" : "off");
        q.rc = 0;
        return true;
    }
    return false;
}
// RemoteSet helpers (split #163862)
// a value item was set: save the ini and log the item
static __forceinline void MarkSet(const int id) {
    g_dirty = true;
    LogItem(id);
}
// every item without its own case: Extra performance levels, then bool items
static __forceinline void RemoteSetDefault(RemoteReq& q, const int id, const int cur) {
    if (IsEp(id)) {  // 1.7.59 Extra performance level (0 = game)
        extraperf::SetLevel(id - kEp0, q.value);
        MarkSet(id);
        return;
    }
    // bool items: one menu press when the state differs (logs 'MENU: <label> -> <value>')
    if ((cur != 0) != (q.value != 0)) Change(id, 0);
}
static void RemoteSet(RemoteReq& q, int id, int cur, osd::OverlaySettings& o) {
    switch (id) {
        case kR1:
            *g_host.r1Timeout = (uint32_t)std::clamp(q.value, 0, 16);
            MarkSet(id);
            break;
        case kLat:
            o.maxLatency = std::clamp(q.value, 0, 3);
            MarkSet(id);
            break;
        case kFrameWarp:
            fwarp::SetMode(std::clamp(q.value, 0, 2));
            MarkSet(id);
            break;
        case kFreeze:
            g_cfg.freezeGame = q.value ? 1 : 0;
            MarkSet(id);
            break;
        case kHitStop:  // GH #159: 'menu set HitStopFix 0|1' writes vrr_hsOn live
            SetLiveBool(kHitStop, q.value != 0);
            MarkSet(kHitStop);
            break;
        case kHint:
            g_cfg.pauseHint = std::clamp(q.value, 0, 2);
            MarkSet(id);
            break;
        case kWorkerCap:
            g_bootWorkerCap = q.value <= 0 ? 0 : std::clamp(q.value, 6, 31);
            MarkSet(id);
            break;
        case kEpPre:  // 1.7.59: 0 game, 1 Performance, 2 Potato, 3 Risky, 4 Extreme, 5 Extreme HQ (#67772)
            g_selectedEpPreset = std::clamp(q.value, 0, extraperf::kNumPresets - 1);
            extraperf::ApplyPreset(g_selectedEpPreset);
            MarkSet(id);
            break;
        case kRd:  // 50..100 percent. 50 = half distance. Snapped to 5.
            extraperf::SetRdPct(q.value);
            MarkSet(id);
            break;
        case kPvis:  // effect colour / opacity percent, snapped to 100 / 60 / 35 / 15 / 5
            extraperf::SetPvisPct(q.value);
            MarkSet(id);
            break;
        case kPsize:  // GPU particle size percent, snapped to 100 / 80 / 60 / 40 / 25
            extraperf::SetPsizePct(q.value);
            MarkSet(id);
            break;
        case kPam:  // #151195: percent -> the nearest Particles (XPRT) level (100 / 75 / 50 / 25 / 10)
            extraperf::SetPamPct(q.value);
            MarkSet(id);
            break;
        case kSharp:  // #67772: 0 game, 1..5 = FSR sharpness 0.0 / 0.25 / 0.5 / 0.75 / 1.0
            extraperf::SetSharpLevel(q.value);
            MarkSet(id);
            break;
        default:
            RemoteSetDefault(q, id, cur);
            break;
    }
}
void RunRemote(RemoteReq& q) {
    q.rc = -1;
    if (!_stricmp(q.key, "HideHudIds")) {
        RemoteHudIds(q);
        return;
    }
    if (RemoteConfigRow(q)) return;
    const int id = FindItem(q.key);
    if (id < 0) {
        snprintf(q.reply, sizeof(q.reply), "no menu item '%s'", q.key);
        return;
    }
    int cur = 0;
    if (!Visible(id) || ReadOnly(id) || !Available(id) || !RemoteValue(id, cur)) {
        snprintf(q.reply, sizeof(q.reply), "'%s' (%s) is %s", q.key, kItems[id].plain,
                 !Available(id) ? NaText(id) : !Visible(id) ? "not shown this session" : "not settable remotely");
        return;
    }
    if (q.set) {
        osd::OverlaySettings& o = osd::Overlay();
        RemoteSet(q, id, cur, o);
        SyncConfigFromLive(id);
        RemoteValue(id, cur);
    }
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    snprintf(q.reply, sizeof(q.reply), "%s%s%s = %s (value %d)", kItems[id].plain, kItems[id].tech[0] ? " " : "", kItems[id].tech, v, cur);
    q.rc = 0;
}
void ProcessRemote() {
    if (InterlockedCompareExchange(&g_remState, 2, 1) != 1) return;
    RunRemote(g_rem);
    InterlockedExchange(&g_remState, 3);
}
