// ---- remote control (another thread -> Present thread) ---------------------------------------------------------------------------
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

bool RemotePlace(RemoteReq& q);  // below
void NormKey(const char* s, char* out, size_t n) {  // drop parentheses / spaces, upper case
    size_t k = 0;
    for (; *s && k + 1 < n; ++s)
        if (*s != '(' && *s != ')' && *s != ' ') out[k++] = (char)toupper((unsigned char)*s);
    out[k] = 0;
}
// The answer of a request whose setting the menu refused to change: an error, never the old value as if it were done.
static void AnswerRefused(RemoteReq& q) {
    if (!g_configRefused) return;
    q.rc = -1;
    snprintf(q.reply, sizeof(q.reply), "'%s' refused: %s", g_configRefused, g_configReply);
    g_configRefused = nullptr;
}
int FindItem(const char* key) {
    char want[48], have[48];
    NormKey(key, want, sizeof(want));
    if (!strcmp(want, "FPS")) return kFps;
    if (!strcmp(want, "FRAMETIME")) return kFrameTime;
    if (!strcmp(want, "SPEED")) return kSpeed;
    for (int id = 0; id < kCount; ++id) {  // enum order: kL1 / kF1 come before their Proton next-launch twins
        if (!kItems[id].tech[0]) continue;
        NormKey(kItems[id].tech, have, sizeof(have));
        if (!strcmp(want, have)) return id;
    }
    for (int e = 0; e < kExpN; ++e) {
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
    switch (id) {
        case kFps: v = o.fpsCounter ? 1 : 0; return true;
        case kFrameTime: v = o.frameTime ? 1 : 0; return true;
        case kSpeed: v = o.speed ? 1 : 0; return true;
        case kHint: v = g_cfg.pauseHint; return true;
        case kFreeze: v = g_cfg.freezeGame; return true;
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
    // bool items: one menu press when the state differs (logs 'MENU: <label> -> <value>')
    if ((cur != 0) != (q.value != 0)) Change(id, 0);
}
static void RemoteSet(RemoteReq& q, int id, int cur) {
    switch (id) {
        case kFreeze:
            g_cfg.freezeGame = q.value ? 1 : 0;
            MarkSet(id);
            break;
        case kHint:
            g_cfg.pauseHint = std::clamp(q.value, 0, 2);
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
        RemoteSet(q, id, cur);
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
    g_configRefused = nullptr;
    if (!RemotePlace(g_rem)) RunRemote(g_rem);
    AnswerRefused(g_rem);
    InterlockedExchange(&g_remState, 3);
}
// Settings of other mods that answer "<Key> = <value>", as the menu's own settings do (RemoteConfigRow): tools and scripts read that text.
const char* const kShortReply[] = {"HitStopFix", "FrameWarp"};
// Asks the owner's section for the value. The sections were just read. false = not such a setting, or its owner is not there.
static bool RemoteOwnedSetting(RemoteReq& q) {
    for (const char* key : kShortReply) {
        if (_stricmp(key, q.key)) continue;
        for (int i = 0; i < kPlaceN; ++i) {
            if (strcmp(catplace::kRows[i].key, key)) continue;
            const auto row = [&] { return secs::DataOf(secs::MapId(kSettingRow + i, false)); };
            const N3SectionRowV3* r = row();
            if (!r) return false;
            if (q.set && (atoi(r->raw) != 0) != (q.value != 0)) {
                SetPlace(kSettingRow + i, q.value ? "1" : "0");
                if (!(r = row())) return false;
            }
            snprintf(q.reply, sizeof(q.reply), "%s = %s", key, r->raw);
            q.rc = 0;
            return true;
        }
    }
    return false;
}
// 'menu get / set <tag>' for a row a section gives: the same answers, from its owner. false = not such a row.
bool RemotePlace(RemoteReq& q) {
    const int id = FindItem(q.key);
    if (!secs::PlaceOf(id)) return false;
    q.rc = -1;
    modtabs::Ensure();  // the menu may never have been open: read the sections now
    secs::Discover(modtabs::g_names);
    secs::RefreshAll();
    if (RemoteOwnedSetting(q)) return true;
    if (!Available(id)) {
        const N3SectionRowV3* r = secs::AtPlace(id);
        if (r) snprintf(q.reply, sizeof(q.reply), "'%s' (%s) is %s", q.key, r->v2.label, NaText(id));
        else snprintf(q.reply, sizeof(q.reply), "'%s' is not shown this session", q.key);
        return true;
    }
    if (ReadOnly(id)) {
        snprintf(q.reply, sizeof(q.reply), "'%s' (%s) is not settable remotely", q.key, secs::AtPlace(id)->v2.label);
        return true;
    }
    if (q.set) SetPlace(id, std::to_string(q.value).c_str());
    const N3SectionRowV3* r = secs::AtPlace(id);
    char v[64];
    uint32_t c;
    Value(id, v, sizeof(v), c);
    snprintf(q.reply, sizeof(q.reply), "%s %s = %s (value %d)", r ? r->v2.label : "", kItems[id].tech, v, r ? atoi(r->raw) : 0);
    q.rc = 0;
    return true;
}
