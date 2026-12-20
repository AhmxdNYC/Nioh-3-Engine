// forms_api.inc - tuning menu values and the bosslog soul core API (bosslog.cpp 10711-11243).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog, same text as before.
// human #58117: Soul core tuning menu page (rematch.cpp soul_core_tuning_menu.h). Each value is the live global the effect reads at use time,
// so a change applies on the next LEFT soul core use; it is also written to [Spirit] of Nioh3SoulCores.ini. *live = false: the hooks it
// needs are not installed this session (saved only, applies next launch).
int SealBodyOpacityMenu(int dir) {  // #177762: yokai body opacity, not the overlay. 10% steps, default 80 (#177825).
    static const int st[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    const int n = (int)(sizeof st / sizeof st[0]);
    int v = (std::clamp)(g_sealBodyPct.load(), 0, 100);
    if (dir == 2) v = 80;
    else if (dir > 0) { int i = 0; while (i < n && st[i] <= v) ++i; v = i < n ? st[i] : st[n - 1]; }
    else if (dir < 0) { int i = n - 1; while (i >= 0 && st[i] >= v) --i; v = i >= 0 ? st[i] : st[0]; }
    else return v;
    g_sealBodyPct.store(v);
    wchar_t b[16]; swprintf(b, 16, L"%d", v);
    WritePrivateProfileStringW(L"Spirit", L"SealBodyOpacity", b, IniPath());
    Log("SealBodyOpacity menu %d (human #177762)", v);
    return v;
}
double SoulTune(int which, int dir, bool* live) {
    struct T { const wchar_t* key; double step, lo, hi; bool flt; };
    static const T k[] = {{L"SealExitRevealMs", 50, 0, 2000, false}, {L"SealExitSmokeFwd", 10, -200, 200, false}, {L"SealExitSmokeSide", 10, -200, 200, false},
                          {L"SealExitSmokeRepeatMs", 100, 0, 2000, false}, {L"FormHideDelayMs", 50, 0, 1000, false}, {L"SealSpeed", .1, .5, 3, true},
                          {L"SealTailSpeed", .5, 1, 8, true}, {L"SmokeFreezeStart", 1, 0, 1, false}, {L"SmokeFreezeEnd", 1, 0, 1, false}, {L"SealExitAtLastHitMs", 50, -500, 1000, false},
                          {L"FormCrouchCancel", 50, 0, 1000, false},  // human #122288
                          {L"FastThrow", 1, 1, 16, false}, {L"RunThrowMaxMs", 100, 0, 3000, false}, {L"SealTailRampMs", 50, 0, 1000, false},  // human #128855 throw layers
                          {nullptr, 0, 0, 0, false},  // 14 = the menu's Start + end speed row (no value of its own, #129070)
                          {L"SealGhostExit", 1, 0, 1, false}, {L"SealIdleMinMs", 50, 0, 3000, false}, {L"SealExitOnHelperMs", 50, -1, 5000, false},
                          {L"SealExitEndPct", 5, 0, 100, false}, {L"SealExitAfterShotMs", 50, -1, 3000, false},
                          {L"FormSteerMove", 1, 1, 8, false},
                          {L"FastSummonSpeed", .1, 0, 3, true},
                          {L"FastSummonStartSpeed", .5, 1, 12, true}, {L"FastSummonEndSpeed", .5, 1, 12, true},
                          {L"FormSteerSpeed", 100, 0, 5000, false},
                          {L"FastSummonPoseMs", 100, 0, SC_FAST_POSE_MS_MAX, false},
                          {L"FormShrink", 1, 0, 1, false}, {L"FormShrinkPct", 5, 5, 90, false}, {L"FormScaleAttacks", 1, 0, 1, false}, {L"FormAfterHitSpeed", .5, 1, 8, true}, {L"FormHugeShrinkPct", 5, 0, 85, false}, {L"FastSummonPlayerSpeed", .5, 1, 8, true}, {L"FastSummonSpawnCm", 25, 0, 600, false}, {L"FastSummonSpawnSideCm", 25, -300, 300, false}, {L"FastSummonSpawnEarlyF", 1, 0, 60, false}};  // human #143831: 34  // human #143826: 33  // human #143782: 32  // human #143572: 31  // human #143486: 30  // human #143437: 29 (was Attack opacity, hidden #143310)  // TASK #143133 26-29  // TASK #142639 (human #142609): 25 Fast summon pose hold  // human #141255: 24 Move speed  // TASK #137323 (human #137208): 22 / 23 Fast summon startup / end pose speed, 1 = off  // TASK #136502 (human #136500): 21 = Fast summon yokai speed, 0 = same as Transform speed  // TASK #136492 (human #136487): one move sensitivity for every Transform moveable core  // TASK #135613 / #136113 exit knobs, live atomics
    if (which < 0 || which >= (int)(sizeof k / sizeof *k) || !k[which].key) return 0;
    if (live) *live = which < 5 || (which >= 7 && which < 11) || (which >= 15 && which < 21) || which == 24 || which == 25 || (which >= 26 && which != 31 && which != 34) || g_ftHooked.load();  // 34 rides the speed hooks too (human #143831)  // 31 rides the speed hooks (human #143572)  // TASK #143133: 26-29 read per tick  // 22 / 23 ride the speed hooks too (TASK #137323)  // 21 rides the speed hooks  // 11..13 ride the FastThrow speed hooks too
    double v = which == 0 ? g_revealMs.load() : which == 1 ? g_fxrFwd.load() : which == 2 ? g_fxrSide.load() : which == 3 ? g_fxrRepeatMs.load()
             : which == 4 ? g_fhDelayMs.load() : which == 5 ? g_sealMul.load() : which == 6 ? g_tailMul.load() : which == 9 ? g_exitAtLastHitMs.load()
             : which == 10 ? g_fccMs.load() : which == 11 ? (double)g_ftMul.load() : which == 12 ? (double)g_rtMaxMs.load()
             : which == 13 ? (double)g_tailRampMs.load() : which == 15 ? (double)g_ghostOn.load() : which == 16 ? (double)g_sieMinMs.load()
             : which == 17 ? (double)g_exitOnHelperMs.load() : which == 18 ? (double)g_exitEndPct.load()
             : which == 19 ? (double)g_exitAfterShotMs.load() : which == 20 ? (double)g_formSteerMove.load()
             : which == 21 ? g_fastSpeed.load() / 10.0 : which == 22 ? (double)g_fastStartMul.load() : which == 23 ? (double)g_fastEndMul.load() : which == 24 ? (double)g_formSteerSpeed.load() : which == 25 ? (double)g_fastPoseMs.load()
             : which == 26 ? (double)g_formShrink.load() : which == 27 ? (double)g_formShrinkPct.load() : which == 28 ? (double)g_formScaleAtk.load() : which == 29 ? (double)g_afterHitMul.load() : which == 30 ? (double)g_formHugePct.load() : which == 31 ? (double)g_fastPlayerMul.load() : which == 32 ? (double)g_fastSpawnCm.load() : which == 33 ? (double)g_fastSpawnSide.load() : which == 34 ? (double)g_fastEarlyF.load()  // TASK #143133
             : g_frz[which - 7].load();
    if (which == 11 && v <= 1) v = 1;  // g_ftMul 0 = off = x1
    if ((which == 5 || which == 6) && v <= 0) {  // 0 = off this session (FormHide != 4 / partial hooks): step from the ini value
        wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", k[which].key, which == 5 ? L"1.6" : L"2", tb, 32, IniPath()); v = wcstod(tb, nullptr);
    }
    if (!dir) return v;
    const T& t = k[which];
    if (which == 9 && v == -9999) v = 0;  // editing the legacy sentinel returns to the new default
    if (dir == 2) { // explicit page reset, values from the shipped [Spirit] INI
        static const double shipped[] = {100, 100, 0, 0, 400, 1.6, 2, 0, 0, 0, 200, 8, 1200, 250, 0, 1, 0, 0, 100, 0, 5, 0, 1, 6, 1500, 200, 1, 20, 1, 3, 15, 2, 0, 0, 0};  // regression FAIL on e156107f: rows 32-34 (spawn distance, left/right, yokai earlier) were past the end
        static_assert(sizeof(shipped) / sizeof(shipped[0]) == sizeof(k) / sizeof(k[0]), "shipped[] needs one value per SoulTune row");
        v = shipped[which];
    } else if ((which == 17 || which == 19) && v < 0) v = dir > 0 ? 0 : -1;  // -1 = off: Right turns it on at 0 ms
    else if (which == 21 && v <= 0) v = dir > 0 ? SC_FAST_SPEED_MIN / 10.0 : 0;  // TASK #136502: 0 (= Transform speed) <-> x1.0 <-> .. x3.0
    else if (which == 21 && dir < 0 && v - t.step < SC_FAST_SPEED_MIN / 10.0 - 1e-6) v = 0;
    else v = std::round(v / t.step) * t.step + (dir > 0 ? t.step : -t.step);
    v = v < t.lo ? t.lo : v > t.hi ? t.hi : v;
    if (t.flt) v = std::round(v * 10) / 10;
    switch (which) {
    case 0: g_revealMs.store((int)v); break;
    case 1: g_fxrFwd.store((float)v); break;
    case 2: g_fxrSide.store((float)v); break;
    case 3: g_fxrRepeatMs.store((int)v); break;
    case 4: g_fhDelayMs.store((int)v); break;
    case 5: if (g_ftHooked.load()) g_sealMul.store((float)v); break;
    case 6: if (g_ftHooked.load()) g_tailMul.store((float)v); break;
    case 9: g_exitAtLastHitMs.store((int)v); break;
    case 10: g_fccMs.store((int)v); break;  // human #122288
    case 11: if (g_ftHooked.load()) g_ftMul.store(v > 1 ? (float)v : 0.f); break;  // human #128855 (read per frame by HkMotionSpeed)
    case 12: g_rtMaxMs.store((int)v); break;
    case 13: g_tailRampMs.store((float)v); break;
    case 15: g_ghostOn.store((int)v); break;       // TASK #135613: read every tick by SealEndOnHitTick / SealIdleEndTick
    case 16: g_sieMinMs.store((int)v); break;
    case 17: g_exitOnHelperMs.store((int)v); break;
    case 18: g_exitEndPct.store((int)v); break;
    case 19: g_exitAfterShotMs.store((int)v); break;  // TASK #136113
    case 20: g_formSteerMove.store((int)v); break;  // TASK #136492: FormSteerBoost reads it per step; FormSteerPoll reads the same ini key
    case 21: g_fastSpeed.store(sc_fast_speed_clamp((int)std::lround(v * 10))); break;  // TASK #136502: FastActorMul reads it per frame
    case 22: g_fastStartMul.store(sc_fast_edge_clamp((float)v)); break;  // TASK #137323: FastActorMul reads it per frame
    case 23: g_fastEndMul.store(sc_fast_edge_clamp((float)v)); break;
    case 24: g_formSteerSpeed.store((int)v); break;
    case 25: g_fastPoseMs.store(sc_fast_pose_ms_clamp((int)v)); break;
    case 26: g_formShrink.store((int)v); break;  // TASK #143133: FormSizeTick reads these per tick
    case 27: g_formShrinkPct.store((int)v); break;
    case 28: g_formScaleAtk.store((int)v); break;
    case 29: g_afterHitMul.store((float)v); break;
    case 31: g_fastPlayerMul.store((float)v); break;
    case 32: g_fastSpawnCm.store((int)v); break;
    case 34: g_fastEarlyF.store((int)v); break;  // human #143939: FastSpawnEarlyTick re-applies on the change
    case 33: g_fastSpawnSide.store((int)v); break;  // human #143826  // human #143782: read by FastSpawnSpotTick  // human #143572: the rate hook reads it per frame
    case 30: g_formHugePct.store((int)v); break;  // human #143486: read on the next form use  // human #143437: SealRateMul reads it per tick  // TASK #142639: the Fast summon pose tick reads it per frame  // human #141255: FormSteerBoost reads it per step
    default: g_frz[which - 7].store((int)v); break;  // human #58146 freeze switches
    }
    wchar_t b[32];
    if (t.flt) swprintf(b, 32, L"%.1f", v); else swprintf(b, 32, L"%d", (int)v);
    WritePrivateProfileStringW(L"Spirit", t.key, b, IniPath());
    Log("SoulTune: [Spirit] %ls = %ls%s (menu, human #58117)", t.key, b, (which == 5 || which == 6 || (which >= 11 && which <= 13) || which == 21) && !g_ftHooked.load() ? " (saved; speed hooks off this session)" : "");
    return v;
}

void SoulTuneReset() {
    for (int which = 0; which < 22; ++which) if (which != 14) SoulTune(which, 2, nullptr);  // TASK #136502: 21 Fast summon speed  // 14 = Start + end speed (no value)
}

// human #61869: Player settings 'Soul core transformations'. dir 0 flips, > 0 ON, < 0 OFF; live + saved to [Spirit] SoulCoreForms.
// *formUp = a form (or its ghost exit) is still running and ends normally; *hooked = FormKey hooks are in this session.
// human #81220: menu API for the per-core transformation picks.
int FormCoreChrOf(const uint16_t* items, int n, uint32_t* chr) {  // human #143767
    int k = 0;
    AcquireSRWLockShared(&g_coreMapLock);
    for (int i = 0; i < n; ++i) { chr[i] = formcore::Lookup(g_coreMap, items[i]); k += chr[i] != 0; }
    ReleaseSRWLockShared(&g_coreMapLock);
    return k;
}
int FormCoreSeen(uint32_t* ids, int* dirs, int max) {
    if (!ids || !dirs || max <= 0) return 0;
    AcquireSRWLockShared(&g_coreEditLock);
    int n = 0;
    if (g_equippedReady.load()) {
        for (int y = 0; y < 2 && n < max; ++y) {
            const uint32_t id = g_equippedCore[y].load();
            if (!id) continue;
            if (n && ids[0] == id) { dirs[0] |= 4 << y; continue; }
            ids[n] = id; dirs[n++] = 4 << y;  // Yang position flags, independent of d-pad directions
        }
    }
    // Current-session directions first; id 0 is a real, selectable placeholder. Duplicate IDs are a single core row.
    for (int d = 1; d <= 2 && n < max; ++d) {
        if (g_equippedReady.load() && g_pendingPick[d].load() < 0) continue;
        const uint32_t id = g_slotSeen[d].load() ? g_slotCore[d].load() : 0;
        bool present = false;
        for (int i = 0; i < n; ++i) if (id && ids[i] == id) { dirs[i] |= d; present = true; break; }
        if (present) continue;
        ids[n] = id; dirs[n++] = d;
    }
    for (auto& s : g_seen) if (const uint32_t id = s.id.load(); id && n < max) {
        bool present = false;
        for (int i = 0; i < n; ++i) if (ids[i] == id) present = true;
        if (!present) { ids[n] = id; dirs[n++] = 0; }
    }
    ReleaseSRWLockShared(&g_coreEditLock);
    return n;
}
bool FormCoreTransforms(uint32_t id) { return !CoreIsOff(id); }
bool FormCorePendingTransforms(int dir) {
    if (dir < 1 || dir > 2) return true;
    const int pending = g_pendingPick[dir].load();
    return pending >= 0 ? pending != 0 : !CoreIsOff(g_slotCore[dir].load());
}
bool FormCorePendingSet(int dir, bool transforms) {
    if (dir < 1 || dir > 2) return true;
    AcquireSRWLockExclusive(&g_coreEditLock);
    // A spawn may have replaced the placeholder between the UI snapshot and this click.
    bool actual = transforms;
    if (g_slotSeen[dir].load()) actual = CoreSetTransformsLocked(g_slotCore[dir].load(), transforms);
    else if (!transforms && g_offN.load() >= kOffMax) {  // cannot promise to save another unknown OFF ID
        actual = true; g_pendingPick[dir].store(-1); PendingPickSave(dir);
    }
    else { g_pendingPick[dir].store(transforms ? 1 : 0); PendingPickSave(dir); }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCore pending dir=%c: menu -> transform=%d", dir == 1 ? 'L' : 'D', actual ? 1 : 0);
    return actual;
}
// flips one core; returns the new transform state (true = transforms).
bool FormCoreToggle(uint32_t id) {
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool actual = CoreSetTransformsLocked(id, CoreIsOff(id));
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCore %X: menu -> transform=%d (FormCoresOff saved)", id, actual ? 1 : 0);
    return actual;
}
void FormCoreReset() {
    AcquireSRWLockExclusive(&g_coreEditLock);
    g_offN.store(0);
    for (auto& id : g_offIds) id.store(0);
    CoreOffSave();
    sc_table_clear(&g_callTab); CoreCallSave();  // TASK #136197
    for (int dir = 1; dir <= 2; ++dir) { g_pendingPick[dir].store(-1); PendingPickSave(dir); }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    // An ongoing form/press keeps its decision; the next press sees the shipped all-ON policy.
}
// TASK #138870 (human #138862): the item -> yokai map built from the game's own item + param tables (BuildMap), for the
// all-cores survey. Copies at most cap rows; returns the full count, -1 while the worker has not built it.
int FormCoreMapCopy(uint16_t* items, uint32_t* chrs, int cap) {
    AcquireSRWLockShared(&g_coreMapLock);
    const int all = g_coreMap.empty() ? -1 : (int)g_coreMap.size();
    for (int i = 0; i < all && i < cap; ++i) { if (items) items[i] = g_coreMap[i].item; if (chrs) chrs[i] = g_coreMap[i].chr; }
    ReleaseSRWLockShared(&g_coreMapLock);
    return all;
}
// TASK #136197: soul core API (mod/shared/soul_core_api.h). The call this core uses on its next use.
int FormCoreCallGet(uint32_t id) {
    AcquireSRWLockShared(&g_coreEditLock);
    const bool off = CoreIsOff(id);
    const int c = sc_table_get(&g_callTab, id);
    ReleaseSRWLockShared(&g_coreEditLock);
    if (off) return c == SC_CALL_FAST_SUMMON ? SC_CALL_FAST_SUMMON : SC_CALL_GAME;  // TASK #136502
    return SC_CALL_TRANSFORM;  // TASK #136987: one Transform call; moving is detected per use (FormSteerTick)
}
// Returns the call now in effect (Game's own cannot be saved when the FormCoresOff list is full).
int FormCoreCallSet(uint32_t id, int call) {
    if (!id || !sc_call_valid(call)) return id ? FormCoreCallGet(id) : SC_CALL_TRANSFORM;
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool forms = CoreSetTransformsLocked(id, sc_call_forms(call));
    if (forms && sc_call_forms(call)) sc_table_set(&g_callTab, id, sc_call_norm(call));  // TASK #136987: 2 saves as Transform
    else if (!forms) sc_table_set(&g_callTab, id, call == SC_CALL_FAST_SUMMON ? call : -1);  // TASK #136502: Fast summon = OFF + call 3
    CoreCallSave();
    ReleaseSRWLockExclusive(&g_coreEditLock);
    const int now = FormCoreCallGet(id);
    Log("FormCore %X: call -> %s (asked %s, TASK #136197)", id, sc_call_name(now), sc_call_name(call));
    return now;
}
bool SoulCoreForms(bool* hooked) { if (hooked) *hooked = g_fkOn.load() != 0; return g_scForms.load(); }
bool FormCoreMoved(uint32_t id) { return FormCoreMovedImpl(id); }  // TASK #137000
bool FormCoreEquippedIds(uint32_t out[2]) { return FormCoreEquippedIdsImpl(out); }
int SurveyCoreRecord(unsigned item, uint32_t* count, int* total) { return SurveyCoreRecordImpl(item, count, total); }
// TASK #140431: "id:count" list of the live soul core use records (same table), for the survey reply.
int SurveyCoreRecordList(char* out, int cap) {
    if (!out || cap <= 0) return -1;
    out[0] = 0;
    if (!gamerva::g_known && !IsDlc2()) return -1;
    const uint64_t inv = InvBase();
    if (!inv) return -1;
    int k = 0, have = 0;
    for (int i = 0; i < kFccInvN && k + 24 < cap; ++i) {
        uint16_t id = 0; uint32_t c = 0;
        if (!FccReadInvRec(inv, i, id, c) || !id) continue;
        ++have;
        k += snprintf(out + k, cap - k, "%s%d:%X:%u", have > 1 ? "," : "", i, id, c);
    }
    return have;
}
bool SoulCoreFormsSet(int dir, bool* formUp) {
    const bool v = dir ? dir > 0 : !g_scForms.load();
    g_scForms.store(v);
    if (formUp) *formUp = g_fh4.owner != 0 || g_ghostSeal.load() != 0;
    const int gate = AcGateSet(v && !PlayerInAir(nullptr));  // OFF: the game's item gate back at once; ON: patched again (AirGateTick keeps it)
    WritePrivateProfileStringW(L"Spirit", L"SoulCoreForms", v ? L"1" : L"0", IniPath());
    Log("SoulCoreForms: %s (menu, human #61869) gate=%d formUp=%d", v ? "ON" : "OFF - game's own soul cores from the next use", gate,
        formUp ? (int)*formUp : -1);
    return v;
}

void TenshinReq() { g_tenReq.store(1); }  // next 0x2E6C34 call (game thread): fill gauge + fc1a20(state+0x1060, 0x4E, 1)
void TenshinForm(uint32_t v) { g_tenForm.store(v); }
void TenshinPreload(uint32_t id, bool request, char* out, size_t n) {
    static const uint32_t kForms[] = {0x1909, 0x5FFF, 0x6E73, 0x5455, 0x5095, 0x1C17, 0x2D3F, 0x72B1, 0x5E1B, 0x27C, 0xD2F, 0x17D6, 0x4E6, 0x2552, 0x1302, 0x33C9};
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t keyFn = GameAt(Grva(0x11793F0)), reqFn = GameAt(Grva(0x1A8B990)), findFn = GameAt(Grva(kTableFindFn)), mgrAt = GameAt(Grva(kTableMgrGlobal));
    if (!keyFn || !reqFn || !findFn || !mgrAt) { add(" (game address not found on this build)"); Log("TenshinPreload: %s", out); return; }  // #anybuild
    for (uint32_t f : kForms) {
        if (id && f != id) continue;
        __try {
            const uint32_t key = ((uint32_t(*)(uint32_t))keyFn)(f);
            if (request) ((void (*)(uint32_t, uint32_t))reqFn)(key, 0);
            void* tbl = *(void**)mgrAt;
            uint8_t* e = ((uint8_t * (*)(void*, uint64_t))findFn)(tbl, 0x600000000ull + key);
            add(" %X:key=%X,E=%p,2C8=%d,m20=%llX,a18=%llX,m28=%llX", f, key, (void*)e, e ? (int)e[0x2C8] : -1, e ? *(unsigned long long*)(e + 0x20) : 0ull, e ? *(unsigned long long*)(e + 0x18) : 0ull, e ? *(unsigned long long*)(e + 0x28) : 0ull);
        } __except (EXCEPTION_EXECUTE_HANDLER) { add(" %X:(fault)", f); }
    }
    Log("TenshinPreload(req=%d): %s", request ? 1 : 0, out);
}
// ally #47612: load a form's type-6 body pack the way the game does: 3F9C10(mgr=*(base+45B9E60), key=0x600000000+idx, ctx=29667D8()), then [133440(mgr,key)+2C8] != 0
void TenshinLoad(uint32_t form, char* out, size_t n) {
    static const struct { uint32_t f, idx; } kIdx[] = {{0x5455, 0x99}, {0x72B1, 0x10F}, {0x5E1B, 0x10}, {0x5FFF, 0x5D}, {0x6E73, 0x19F}, {0x1909, 0x184}, {0x17D6, 0x100}, {0x1C17, 0x131},
                                                      {0x2552, 0x139}, {0x2D3F, 0x1EA}, {0x33C9, 0xFD}, {0x4E6, 0x110}, {0x27C, 0x158}, {0xD2F, 0xC5}, {0x1302, 0xD}, {0x5095, 0x154}};
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t mgrAt = GameAt(Grva(kTableMgrGlobal)), ctxFn = GameAt(Grva(0x29667D8)), loadFn = GameAt(Grva(0x3F9C10)), findFn = GameAt(Grva(kTableFindFn));
    if (!mgrAt || !ctxFn || !loadFn || !findFn) { add(" (game address not found on this build)"); Log("TenshinLoad: %s", out); return; }  // #anybuild
    for (auto& k : kIdx) {
        if (form && k.f != form) continue;
        __try {
            void* mgr = *(void**)mgrAt;
            const uint64_t key = 0x600000000ull + k.idx;
            void* ctx = ((void* (*)())ctxFn)();
            ((void (*)(void*, uint64_t, void*))loadFn)(mgr, key, ctx);
            uint8_t* e = ((uint8_t * (*)(void*, uint64_t))findFn)(mgr, key);
            add(" %X(idx %X):E=%s,2C8=%d", k.f, k.idx, e ? "y" : "n", e ? (int)e[0x2C8] : -1);
        } __except (EXCEPTION_EXECUTE_HANDLER) { add(" %X:(fault)", k.f); }
    }
    Log("TenshinLoad: %s", out);
}
void TenshinSlots(uint64_t ext, char* out, size_t n) {
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t slotFn = GameAt(Grva(0xF65D8)), recFn = GameAt(Grva(0xF4DBC));
    if (!GameAt(Grva(kDataDbGlobal)) || !slotFn || !recFn) { add(" (game address not found on this build)"); Log("TenshinSlots: %s", out); return; }  // #anybuild
    __try {
        uint8_t* tblp = (uint8_t*)(GameAt(Grva(kDataDbGlobal)));  // [rip+3E6DBB5] at 74C274
        uint8_t* tbl = *(uint8_t**)(*(uint8_t**)tblp + 0x68);
        add("setidx=%d;", *(int32_t*)(ext + 0x590 + 0x1EE0));
        for (int s = 0; s < 0x11; ++s) {
            uint16_t* w = ((uint16_t * (*)(uint64_t, int))slotFn)(ext + 0x590, s);
            const uint32_t id = w ? *w : 0;
            uint8_t* d = id ? ((uint8_t * (*)(void*, uint64_t))recFn)(tbl, id) : nullptr;
            add(" s%X=%X/%X", s, id, d ? *(uint32_t*)(d + 0x58) : 0xFFFFFFFFu);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { add(" (fault)"); }
    Log("TenshinSlots: %s", out);
}
void TenshinBody(int m) { g_tenBody.store(m); g_tenBodyTick = 0; }
void TenshinSetForm(uint32_t v) { g_tenSetForm.store(v); }
void TenshinMove(uint32_t v) { g_tenMove.store(v); }
void TenshinGo() { g_tenGo.store(24); }  // ~6 calls per state: every input state gets the bit once (the first one is not the player's)
void FormKeySealDesc(uint32_t id) { if (PressSpawnForeign(id, 0)) return; g_fkSealDesc.store(id); PickLearn(id); }  // #95567
// TASK #136492 (human #136487): chrs the seal spawn note saw next to the player = soul-core yokai (any core, any call). Training's
// 'Soul core damage' reads them per hit from the shared/sc_actor_ctx.h Core ctx slots this writes (live 11-25: a form hit's attacker is
// not the player); no lookup either way (rules 3 / 13). Nioh3SoulCores_SoulCoreActorIs answers the same for any other reader.
// 8 most recent, each counts for 60 s after its last note; Training also requires the player's team.
static std::atomic<uint64_t> g_scActor[8];
static std::atomic<uint32_t> g_scActorTick[8];
static std::atomic<unsigned> g_scActorN{0};
static std::atomic<uint8_t> g_scActorForm[8];  // TASK #148044: 1 = this yokai was live during a Soul Transformation form
static_assert(N3_SC_ACTOR_SLOTS == 8, "sc_actor_ctx.h slots = this table");
// slot i -> ctx (shared/sc_actor_ctx.h): the address is cleared first, so a reader never pairs a new address with the old note
static void ScActorPublish(int i) {
    const Nioh3CoreApi* c = ScCore();
    if (i < 0 || i >= N3_SC_ACTOR_SLOTS || !NIOH3_CORE_HAS_V4(c) || !c->ctx_set) return;
    char kc[48], kv[48];
    N3ScActorKey(kc, 'c', i); N3ScActorKey(kv, 'v', i);
    c->ctx_set(kc, 0);
    c->ctx_set(kv, N3ScActorPack(g_scActorTick[i].load(), g_scActorForm[i].load() ? 2 : 1));
    c->ctx_set(kc, (int64_t)g_scActor[i].load());
}
static void ScActorNote(uint64_t chr) {
    const uint32_t now = GetTickCount();
    for (int i = 0; i < 8; ++i) if (g_scActor[i].load() == chr) { g_scActorTick[i].store(now); ScActorPublish(i); return; }
    const unsigned k = g_scActorN.fetch_add(1) % 8;
    g_scActorTick[k].store(now);
    g_scActorForm[k].store(0);  // TASK #148044: a reused slot starts as a summon until a form runs
    g_scActor[k].store(chr);
    ScActorPublish((int)k);
    static std::atomic<int> logs{0};
    if (logs.fetch_add(1) < 40) Log("SoulCoreActor: %llX is a soul-core yokai for 60 s (Soul core damage, TASK #136492)", (unsigned long long)chr);
}
// TASK #148044 (human #148021/#148041: separate damage for transformations and summons): 2 = the yokai hit while a Soul Transformation
// form was running (PickFormActive: the form owns the player), 1 = a summon (fast summon or the game's own). A yokai seen in a form stays
// 2 for its later hits (fired objects landing after the turn back), so one form's hits never split between the two values.
// PickPoll (game thread): a live yokai seen while a Soul Transformation form runs becomes a form yokai (2) for its later hits; the
// ctx slot is republished so Training (which reads ctx, never asks per hit) sees it too.
void ScActorFormTick() {
    if (!PickFormActive()) return;
    const uint32_t now = GetTickCount();
    for (int i = 0; i < 8; ++i)
        if (g_scActor[i].load() && now - g_scActorTick[i].load() < 60000u && !g_scActorForm[i].load()) { g_scActorForm[i].store(1); ScActorPublish(i); }
}
int ScActorIs(uint64_t chr) {
    if (!chr) return 0;
    const uint32_t now = GetTickCount();
    for (int i = 0; i < 8; ++i) if (g_scActor[i].load() == chr && now - g_scActorTick[i].load() < 60000u) {
        if (PickFormActive() && !g_scActorForm[i].load()) { g_scActorForm[i].store(1); ScActorPublish(i); }
        return g_scActorForm[i].load() ? 2 : 1;
    }
    return 0;
}
void FormKeySealNote(uint64_t chr, uint32_t motion, float dist) {
    { uint32_t key = 0; if (chr && Rd(chr, key) && PressSpawnForeign(key >> 4, chr)) return; }  // #95567: a wave enemy is never a seal
    if (chr && dist >= 0 && dist < 15.f) ScActorNote(chr);  // TASK #136492, before the FormKey gates: the game's own summon counts too
    if (chr && dist >= 0 && dist < 15.f) FastActorNote(chr);  // TASK #136502: Fast summon yokai (+ helpers) of this press
    if (dist >= 0 && dist < 30.f) SealEndOnHitNoteSpawn(chr);
    // ally #57462: the DOWN core (A2ACB) spawns ONE chr and the game reuses the same chr address on the next use, so a plain
    // 'same chr' skip dropped every DOWN after the first (press-no-seal, human saw the yokai thrown). Skip only a repeat note of the same spawn.
    if (!g_fkOn.load() || !chr || dist < 0 || dist >= 15.f || (g_fkSealChr.load() == chr && Now() - g_fkSealT < 1.0)) return;
    double primaryAt = 0;
    const uint64_t primary = PressPrimarySeal(&primaryAt);
    if (primary && primary != chr) {
        Log("FormPrimary: keep %llX; secondary spawn %llX desc=%X", (unsigned long long)primary,
            (unsigned long long)chr, g_fkSealDesc.load());
        return;
    }
    g_fkSealMotion.store(motion);
    g_fkSealDist = dist;
    g_fkSealT = Now();
    g_fkSealChr.store(chr);
    if (g_fkSealDesc.load() == 0x5129B) { g_fkLeftT = g_fkSealT; g_fkLeftChr.store(chr); }
    else if (chr == g_fkLeftChr.load()) g_fkLeftChr.store(0);  // another core (DOWN A2ACB) took the old LEFT address: not LEFT any more
    Log("FormKey seal spawn hit (65A8A8 -> 66C4A8 from 65ADA6) chr=%llX desc[0]=%X motion=%X dist=%.1f swapArmed=%d", (unsigned long long)chr,
        g_fkSealDesc.load(), motion, dist, g_fkSwap.load());
}
// M12l (#160923): FormKeyInstall blocks, moved verbatim. SealDefer: retarget the two DespawnEnqueue calls.
static void FormKeySealDeferInstall() {
    const uint32_t tgt = Grva(0x681044);
    for (uint32_t rva : {0x681EB6u, 0xE462E1u}) {
        const uint32_t r = Grva(rva);
        void* o = nullptr;
        const char* w = nullptr;
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (!r || !tgt || !Copy(b, g_base + r, 5) || b[0] != 0xE8 || (memcpy(&rel, b + 1, 4), g_base + r + 5 + rel) != g_base + tgt) {
            Log("SealDefer: call %X (resolved +%X) does not target 681044 (+%X) - skipped", rva, r, tgt);
            char f[64]; snprintf(f, sizeof f, "SealDefer (call guard +%X)", rva); PSkip_Off("SoulCores", f, "SealDefer");  // #163749
            continue;
        }
        if (InstallCallRetargetAt((uint8_t*)(g_base + r), "call:DespawnEnqueue", (void*)&HkDespawnEnq, &o, &w)) {
            g_sdOrig = (void (*)(uint64_t, uint64_t))o;
            Log("SealDefer: call %X (+%X) -> hook", rva, r);
        } else Log("SealDefer: call %X (+%X) retarget failed: %s", rva, r, w ? w : "?");
    }
}
// key override on the two callers of 0x11793D0; returns how many installed
static int FormKeyOverrideInstall() {
    int n = 0;
    static const uint32_t kCalls[] = {0x74C698, 0x74C438};  // the only two callers of 0x11793D0 (SetForm / its online sibling)
    for (uint32_t rva : kCalls) {
        uint8_t* p = (uint8_t*)(GameAt(Grva(rva)));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(0x11793D0))) {
            Log("FormKey: call +%X is not 'call 11793D0' - key override not installed there", rva);
            char f[64]; snprintf(f, sizeof f, "FormKey key override (call guard +%X)", rva); PSkip_Off("SoulCores", f, "FormKey");  // #163749
            continue;
        }
        const char* w = nullptr;
        if (InstallCallKeyOverride(p, "call:FormKey11793D0", &g_fkCell, &g_fkHits, &w)) ++n;
        else Log("FormKey: key override at +%X failed: %s", rva, w ? w : "?");
    }
    return n;
}
static void FormKeyModelInstall() {
    // model mode: SetForm's model getter call (74C79D call 1175400 -> 74C7B1 write)
    uint8_t* p = (uint8_t*)(GameAt(Grva(0x74C79D)));
    uint8_t b[5] = {};
    int32_t rel = 0;
    if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
    const char* w = nullptr;
    if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(kFormModelFn))) {
        Log("FormKey: +74C79D is not 'call 1175400' - model override not installed");
        PSkip_Off("SoulCores", "FormKey model override", "FormKey");  // #163749
    }
    else if (InstallCallKeyOverride(p, "call:FormKeyModel1175400", &g_fkMCell, &g_fkMHits, &w)) Log("FormKey: model override on +74C79D (FormModel=%d)", g_fkModelMode.load());
    else Log("FormKey: model override at +74C79D failed: %s", w ? w : "?");
}
static void FormKeyPart47Install() {
    // pc #54384: part-47 loader call in F3478 (+F38AE call F3D78)
    uint8_t* p = (uint8_t*)(GameAt(Grva(0xF38AE)));
    uint8_t b[5] = {};
    int32_t rel = 0;
    if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
    const char* w = nullptr;
    if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(0xF3D78))) {
        Log("FormKey: +F38AE is not 'call F3D78' - part-47 hook not installed");
        PSkip_Off("SoulCores", "FormKey part-47 hook", "FormKey");  // #163749
    }
    else if (InstallCallRetargetAt(p, "call:FormPart47F3D78", (void*)&HkPart47, &g_fkPartOrig, &w)) Log("FormKey: part-47 hook on +F38AE (FormPart=%d)", g_fkPartMode.load());
    else Log("FormKey: part-47 hook at +F38AE failed: %s", w ? w : "?");
}
bool FormKeyInstall() {
    static std::atomic<int> done{0};
    static bool ok = false;
    if (done.exchange(1)) return ok;
    if (!g_base) g_base = g_img.base;
    G_PTAB = Site("g:PlayerTab");
    OnEntry("ScProbe_GSpiritWork", &HkFormKeySpawn);
    OnEntry("ScProbe_TenshinInput", &HkFormKeyInput);
    SealExitReplayLoad();
    if (g_fxrOn.load() > 0) OnEntry("EffectCreate", &HkFxRec);  // pc2 #57781: records the form-start effects (cheap outside a form start)
    if (g_slMode.load()) OnEntry("SealLife_2BFC90", &HkSealUnlink);
    if (g_sdMode.load() || g_dbgHoldSeal.load() > 0) FormKeySealDeferInstall();
    const char* why = nullptr;
    const bool grp = InstallGroup("SC", &why);  // installs only the SC hooks registered so far (InvLog=0: just these two)
    if (grp) Log("FormKey: group SC installed (2916C5C spawn + 2E6C34 input, independent of InvLog)");
    else Log("FormKey: group SC OFF - %s", why ? why : "?");
    const int n = FormKeyOverrideInstall();
    Log("FormKey: key override on %d/2 call sites of 0x11793D0", n);
    FormKeyModelInstall();
    FormKeyPart47Install();
    if (g_ppOn.load() || g_fs0Mode.load() || g_swMode.load()) PartProbeInstall();
    if (g_fcMode.load()) FormCommitInstall();
    if (g_fatMode.load()) FormAttachInstall();
    FormHide4Install();
    FastThrowInstall();
    OrbSkipInstall();
    AttackCancelInstall();
    ok = grp && n > 0;
    return ok;
}
// FormKeyCmd helpers (split #164562)
static __forceinline void FkcOn(const char* p) {
    const uint32_t x = (uint32_t)strtoul(p + 2, nullptr, 16);
    g_fkX.store(x);
    const bool ok = FormKeyInstall();
    g_fkOn.store(1);
    g_fkSwap.store(1);
    g_fkLogged.store(0);
    Log("FormKey on (pipe): swap armed once, X=%X%s, hooks %s", x, x ? "" : " (auto)", ok ? "ok" : "FAILED");
}
static __forceinline void FkcAppear(const char* p) {
    const char* q = p + 6;
    while (*q == ' ') ++q;
    if (!strncmp(q, "off", 3)) {
        g_fkAppearMode.store(0);
        g_fkAppRestore.store(1);
    } else if (!strncmp(q, "on", 2)) {
        g_fkAppearMode.store(1);
        g_fkAppSeal.store(0);  // re-arm: the next first seal chr is used
        g_fkLogged.store(0);
    } else if (!strncmp(q, "kick", 4)) {
        g_fkAppKick.store(atoi(q + 4));
    }
    Log("FormKey appear (pipe): FormAppear=%d kick=%d restorePending=%d blk=%llX old=%X new=%X", g_fkAppearMode.load(), g_fkAppKick.load(), g_fkAppRestore.load(),
        (unsigned long long)g_fkAppBlk, g_fkAppOld, g_fkAppNew);
}
static __forceinline void FkcSlot0(const char* p) {
    const char* q = p + 5;
    while (*q == ' ') ++q;
    if (!strncmp(q, "off", 3)) g_fs0Restore.store(1);
    else {
        g_fs0Mode.store(atoi(q));
        g_fs0DoneChr.store(0);  // re-arm on the current seal chr
        if (g_fs0Mode.load()) PartProbeInstall();
    }
    Log("FormSlot0 (pipe): mode=%d active=%d id=%X restorePending=%d", g_fs0Mode.load(), g_fs0Active.load(), g_fs0Id.load(), g_fs0Restore.load());
}
static __forceinline void FkcOff() {
    g_fs0Restore.store(1);
    g_fkOn.store(0);
    g_fkSwap.store(0);
    g_fkPendKey.store(0);
    g_fkCell = 0;
    Log("FormKey off (pipe)");
}
void FormKeyCmd(const char* line, char* reply, size_t n) {
    const char* p = strstr(line, "formkey");
    p = p ? p + 7 : "";
    while (*p == ' ') ++p;
    if (!strncmp(p, "on", 2)) {
        FkcOn(p);
    } else if (!strncmp(p, "appear", 6)) {
        FkcAppear(p);
    } else if (!strncmp(p, "slot0", 5)) {
        FkcSlot0(p);
    } else if (!strncmp(p, "fhmode", 6)) {  // pc #56435: live FormHide mode for a same-launch FormHide=0 vs 4 A/B
        g_fhMode.store(atoi(p + 6));
        FormHide4Install();
        Log("FormHide mode (pipe) = %d", g_fhMode.load());
    } else if (!strncmp(p, "follow", 6)) {  // pc #56910: live [Spirit] FormFollowSeal
        g_fhFollow.store(atoi(p + 6));
        Log("FormFollowSeal (pipe) = %d", g_fhFollow.load());
    } else if (!strncmp(p, "fh4mask", 7)) {  // pc #56435: live A/B of the FormHide=4 writes (bits as [Spirit] FH4Mask)
        g_fh4Mask.store((int)strtol(p + 7, nullptr, 0));
        Log("FormHide=4 mask (pipe) = %X", g_fh4Mask.load());
    } else if (!strncmp(p, "off", 3)) {
        FkcOff();
    }
    snprintf(reply, n, "ok formkey on=%d swapArmed=%d X=%X mgr=%llX state=%llX pendingKey=%llX lastHits=%ld slot0 mode=%d active=%d id=%X swaps=%ld clears=%ld", g_fkOn.load(), g_fkSwap.load(), g_fkX.load(),
             (unsigned long long)g_fkMgr.load(), (unsigned long long)g_fkState.load(), (unsigned long long)g_fkPendKey.load(), g_fkHits, g_fs0Mode.load(),
             g_fs0Active.load(), g_fs0Id.load(), g_fs0Swaps, g_fs0Clears);
}
