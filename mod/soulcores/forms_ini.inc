// forms_ini.inc - [Spirit] ini keys read at load (bosslog.cpp 11248-11416).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog, same text as before.
// [Spirit] ini keys read at load
static void SpiritIniFormProbes() {
    g_fkPartMode.store(IniInt(L"Spirit", L"FormPart", 0));  // pc #54384: part-47 body id swap while FormModel is armed
    g_fkAppearMode.store(IniInt(L"Spirit", L"FormAppear", 0));  // pc #54368: seal body id -> player appearance [blk+4] + reload
    g_fkAppKick.store(IniInt(L"Spirit", L"FormAppearKick", 1));
    g_ppOn.store(IniInt(L"Spirit", L"PartProbe", 0));
    g_spMode.store(IniInt(L"Spirit", L"SlotProbe", 0));  // pc #54959: 3 s state sampler of the player kind-0 slot + 406668 DB lookup
    g_swMode.store(IniInt(L"Spirit", L"SlotWatch", 0));  // pc #54925: HW write watch on the staged player kind-0 slot (+2F8/+40)
    g_fs0Mode.store(IniInt(L"Spirit", L"FormSlot0", 0));  // pc2 #54828: player kind-0 part id -> seal's kind-0 id + one rebuild  // pc #54739: log every F3D78 / 2C4450 part load  // pc #54571: 1 = 846B3C reload flags, 2 = +804=1, 0 = none
    g_faMode.store(IniInt(L"Spirit", L"FormApply", 0));  // pc #54948: 2C4450(obj,0,-1) after the FormSlot0 swap (1 = slot obj, 2 = player chr)
    g_foxMode.store(IniInt(L"Spirit", L"FormObjFix", 0));  // ally #55149: copy the seal obj fields onto the player kind-0 obj after the commit
}
static void SpiritIniFormSize() {
    g_fhUntilEnd.store(IniInt(L"Spirit", L"FormHideUntilEnd", 0) != 0);
    g_fhSealKeep.store(IniInt(L"Spirit", L"FormSealKeep", 1));
    g_sealBodyPct.store((std::clamp)(IniInt(L"Spirit", L"SealBodyOpacity", 80), 0, 100));  // human #140631, default 80 (#177825)
    g_formPreloadSmoke.store(IniInt(L"Spirit", L"FormPreloadSmoke", 1) ? 1 : 0);  // TASK #143219
    g_formShrink.store(IniInt(L"Spirit", L"FormShrink", 1) ? 1 : 0); g_formShrinkPct.store((std::clamp)(IniInt(L"Spirit", L"FormShrinkPct", 20), 5, 90));  // TASK #143133
    g_formScaleAtk.store(IniInt(L"Spirit", L"FormScaleAttacks", 1) ? 1 : 0); g_formAtkPct.store((std::clamp)(IniInt(L"Spirit", L"FormAttackOpacity", 60), 0, 100));
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormAfterHitSpeed", L"3", tb, 32, IniPath()); const double x = wcstod(tb, nullptr);
      g_afterHitMul.store((float)(std::clamp)(std::isfinite(x) ? x : 3.0, 1.0, 8.0)); Log("FormAfterHit: x%.2f after the last hit until the turn back (human #143437)", (double)g_afterHitMul.load()); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormSizeTriggerX", L"2.5", tb, 32, IniPath()); const float x = (float)wcstod(tb, nullptr); g_formSizeTrigger.store(x >= 1.f && x <= 20.f ? x : 2.5f); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormHugeTriggerX", L"6", tb, 32, IniPath()); const float x = (float)wcstod(tb, nullptr); g_formHugeTrigger.store(x >= 1.f && x <= 50.f ? x : 6.f); }
    g_formHugePct.store((std::clamp)(IniInt(L"Spirit", L"FormHugeShrinkPct", 15), 0, 85));
    Log("FormSize: huge forms over x%.2f shrink %d%% more (human #143481)", (double)g_formHugeTrigger.load(), g_formHugePct.load());
    Log("FormSize: shrink %d by %d%% over x%.2f the player, scale attacks %d, attack opacity %d%% (TASK #143133)", g_formShrink.load(), g_formShrinkPct.load(), (double)g_formSizeTrigger.load(), g_formScaleAtk.load(), g_formAtkPct.load());
}
static void SpiritIniFormControl() {
    { wchar_t fb[32]; GetPrivateProfileStringW(L"Spirit", L"FormBlockPad", L"0xFF4F", fb, 32, IniPath()); g_fbMask.store((int)(wcstol(fb, nullptr, 0) & 0xFFFF)); }
    g_fbRT.store(IniInt(L"Spirit", L"FormBlockRT", 1));
    g_fbLS.store(IniInt(L"Spirit", L"FormBlockLS", 1));
    g_fbTabs.store(IniInt(L"Spirit", L"FormShortcutTabs", 1));  // GH #332
    g_fbLSIni = g_fbLS.load();
    g_formSteer.store(IniInt(L"Spirit", L"FormSteer", 0));  // human #130495
    g_formSteerCm.store(IniInt(L"Spirit", L"FormSteerCm", 10));  // human #130513: first try 10 cm, then live edits
    g_formSteerTravelCm.store(IniInt(L"Spirit", L"FormSteerTravelCm", 300));  // human #130619: moving yokai, not the 150 cm attack
    g_formSteerMove.store(IniInt(L"Spirit", L"FormSteerMove", 5));
    g_formSteerSpeed.store((std::clamp)(IniInt(L"Spirit", L"FormSteerSpeed", 1500), 0, 5000));  // TASK #139948  // human #130704: 5 = the stick moves the yokai five times as far
    g_formMaxDropCm.store(IniInt(L"Spirit", L"FormMaxDropCm", 1000));  // TASK #138833: 0 = off
    Log("FormMaxDropCm=%d", g_formMaxDropCm.load());
    Log("FormSteer=%d cm=%d travel=%d move=%d", g_formSteer.load(), g_formSteerCm.load(), g_formSteerTravelCm.load(), g_formSteerMove.load());
    {   // human #122288 crouch cancel window (ms, 0 = off) and the core count guard
        const int ms = IniInt(L"Spirit", L"FormCrouchCancel", 200);
        g_fccMs.store(ms < 0 ? 0 : ms > 1000 ? 1000 : ms);
        g_fccKeepCore.store(IniInt(L"Spirit", L"FormCrouchCancelKeepCore", 1));
        Log("FormCrouchCancel: window %d ms%s, core count guard %s", g_fccMs.load(), g_fccMs.load() ? "" : " (off)", g_fccKeepCore.load() ? "on" : "off");
    }
    g_fbStyle.store(IniInt(L"Spirit", L"FormStyleSwitch", 1));  // ally #57627
    g_fbStyleLive.store(IniInt(L"Spirit", L"FormStyleLive", 1));  // human #58381
    g_fbStyleFx.store(IniInt(L"Spirit", L"FormStyleFxHide", 1));  // human #58422
    g_fbStyleFxMs.store(IniInt(L"Spirit", L"FormStyleFxHideMs", 1000));
}
static void SpiritIniFormHideAct() {
    g_fhPress.store(IniInt(L"Spirit", L"FormHidePress", 0));  // pc #55704
    g_fhDelayMs.store(IniInt(L"Spirit", L"FormHideDelayMs", 400));  // human #58117; 400 = after the player's fade-out in the cover smoke (#58205)
    g_fhExtra.store(IniInt(L"Spirit", L"FormHideExtra", 1));
    g_fhActLog.store(IniInt(L"Spirit", L"FormHideActLog", 1));  // pc #55814
    g_fhActLearn.store(IniInt(L"Spirit", L"FormHideActLearn", 0));  // human #58330: ninja 1-frame throw -> learned 0x82A (run/walk) = fake forms
    {
        wchar_t ab[128] = {};
        // Ally #55835: 0x28FD preceded both seal captures; action-only press 2 applied the hide at +36 ms.
        // This fixes first-press action detection; the human-body visibility failure is a separate, still-open issue.
        GetPrivateProfileStringW(L"Spirit", L"FormHideSealAct", L"28FD,28B6", ab, 128, IniPath());
        int n = 0;
        for (wchar_t* p = ab; *p && n < 4;) {
            while (*p == L',' || *p == L' ') ++p;
            if (!*p) break;
            wchar_t* e = nullptr;
            const unsigned long v = wcstoul(p, &e, 16);
            if (e == p) break;
            if (v) g_fhActIds[n++].store((uint32_t)v);
            p = e;
        }
        g_fhActN.store(n);
    }
}
static void SpiritIniFormFollow() {
    g_fhRotOff.store(IniInt(L"Spirit", L"FormPinRot", 0x120));  // pc #55665: 0 = position-only pin
    g_fhWarp.store(IniInt(L"Spirit", L"FormPinWarp", 1));
    g_fhFollow.store(IniInt(L"Spirit", L"FormFollowSeal", 0));  // pc #56910
    g_fhFollowProbeMs.store(IniInt(L"Spirit", L"FormFollowProbeMs", 600));
    g_fhFaceOnSpawn.store(IniInt(L"Spirit", L"FormFaceOnSpawn", 1));  // human #61127
    g_fhFaceSetter.store(IniInt(L"Spirit", L"FormFaceSetter", 0));  // human #61168: the game setter froze the yokai
    g_fhFaceComp.store(IniInt(L"Spirit", L"FormFaceComp", 1));  // human #61241: facing source = [[seal+3B0]+30]+A4
    g_ywLeft.store(IniInt(L"Spirit", L"YawWatch", 0));  // human #122102: diagnostic off by default (its watchpoint crashed a live game)  // human #61219: find the writer of the seal yaw
    g_fhFollowCm.store(IniInt(L"Spirit", L"FormFollowCm", 400));  // pc #55842: 1 = move via the game's warp setter 669AB8
}
// SpiritIniSealLife helpers (split #162736)
static __forceinline void SpiritIniKeepOff(wchar_t (&kb)[128]) {
    for (wchar_t* p = kb; *p && g_slKeepN < 8;) {
        while (*p == L',' || *p == L' ') ++p;
        if (!*p) break;
        const bool ext = *p == L'e' || *p == L'E';
        if (ext) ++p;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(p, &e, 16);
        if (e == p) break;
        g_slKeepExt[g_slKeepN] = ext;
        g_slKeepOff[g_slKeepN++] = (uint32_t)v;
        p = e;
    }
}
static __forceinline void SpiritIniDebugHooks() {
    g_dbgHoldSeal.store(IniInt(L"Spirit", L"DebugHoldSeal", 0)); g_dbgHoldSec.store(IniInt(L"Spirit", L"DebugHoldSealSec", 35));
    g_dbgForceCut.store(IniInt(L"Spirit", L"DebugForceThrowCut", 0)); g_dbgForceCutMs.store(IniInt(L"Spirit", L"DebugForceThrowCutMs", 150));
    if (g_dbgHoldSeal.load() > 0 || g_dbgForceCut.load() > 0)
        Log("Spirit TEST hooks on: DebugHoldSeal=%d (%d s) DebugForceThrowCut=%d (%d ms)", g_dbgHoldSeal.load(), g_dbgHoldSec.load(), g_dbgForceCut.load(), g_dbgForceCutMs.load());
}
static __forceinline void SpiritIniSealHitFlags() {
    g_sehAtk.store(IniInt(L"Spirit", L"SealHitAtkOnly", 1)); Log("SealHitAtkOnly=%d", g_sehAtk.load());  // human #61056
    g_sealHitsData.store(IniInt(L"Spirit", L"SealHitsData", 1)); Log("SealHitsData=%d", g_sealHitsData.load());  // TASK #135148
    g_sealEndFrame.store(IniInt(L"Spirit", L"SealEndFrame", 1)); Log("SealEndFrame=%d", g_sealEndFrame.load());  // TASK #140119
    g_sealLiveEnd.store(IniInt(L"Spirit", L"SealLiveEnd", 1)); Log("SealLiveEnd=%d", g_sealLiveEnd.load());  // TASK #146322
}
static __forceinline void SpiritIniSealIdle() {
    g_sieMode.store(IniInt(L"Spirit", L"SealIdleEnd", 0)); g_sieLog.store(IniInt(L"Spirit", L"SealIdleLog", 1));  // human #61026
    g_sieMinMs.store(IniInt(L"Spirit", L"SealIdleMinMs", 0)); g_sieLoop.store(IniInt(L"Spirit", L"SealIdleLoop", 1));
    g_sieHold.store(IniInt(L"Spirit", L"SealIdleHold", 1)); g_sieHoldMs.store(IniInt(L"Spirit", L"SealIdleHoldMs", 100));
    Log("SealIdleEnd=%d (log %d, min %d ms, loop %d, hold %d/%d ms)", g_sieMode.load(), g_sieLog.load(), g_sieMinMs.load(), g_sieLoop.load(), g_sieHold.load(), g_sieHoldMs.load());
}
static void SpiritIniSealLife() {
    g_slMode.store(IniInt(L"Spirit", L"SealLife", 0));  // pc #55633
    {
        wchar_t kb[128] = {};
        GetPrivateProfileStringW(L"Spirit", L"SealKeepOff", L"", kb, 128, IniPath());
        SpiritIniKeepOff(kb);
        g_slKeepSec = IniInt(L"Spirit", L"SealKeepSec", 25);
        g_slLoop.store(IniInt(L"Spirit", L"SealLoop", 0));
        g_sdMode.store(IniInt(L"Spirit", L"SealDefer", 0));
        SpiritIniDebugHooks();
    g_fiFix.store(IniInt(L"Spirit", L"FormInvulnFix", 1));  // pc #56639
        g_seoMode.store(IniInt(L"Spirit", L"SealEndOnIdle", 0));
        g_sehMode.store(IniInt(L"Spirit", L"SealEndOnHit", 0));
        SpiritIniSealHitFlags();
        SpiritIniSealIdle();
        SealExitFxLoad();
        SealExitReplayLoad();
        g_ghostOn.store(IniInt(L"Spirit", L"SealGhostExit", 0));
        g_slScanAt = IniInt(L"Spirit", L"SealLifeScanAtMs", 300) / 1000.0;
        GetPrivateProfileStringW(L"Spirit", L"SealLoopMotion", L"0", kb, 128, IniPath());
        g_slLoopMotion = (uint32_t)wcstoul(kb, nullptr, 16);
        g_slLoopAt = IniInt(L"Spirit", L"SealLoopAtMs", 4000) / 1000.0;
        g_slLoopEvery = IniInt(L"Spirit", L"SealLoopEveryMs", 4000) / 1000.0;
    }
}
static void RegisterSpiritIni() {
    // report #22 (a): the key swap (game SetForm 74C2FC on the player with the yokai's chr pack key) never installs anything - a chr pack
    // has no kind-3 model (FkModel = 0), log 'swap ret al=0 A68 1909 -> 1909' in every session - but it rewrote the player's A68 form id
    // on the first use of each session. Research only now: [Spirit] FormKeySwap=1 (default 0) or the 'formkey on' pipe command.
    if (IniInt(L"Spirit", L"FormKey", 0)) { g_fkOn.store(1); g_fkSwap.store(IniInt(L"Spirit", L"FormKeySwap", 0) > 0 ? 1 : 0); }
    g_scForms.store(IniInt(L"Spirit", L"SoulCoreForms", 1) != 0);  // human #61869 (read before FormKeyInstall applies the gate patch)
    CoreOffLoad();  // human #81220
    CoreCallLoad();  // TASK #136197
    CoreTuneLoad();  // human #141372
    Log("SoulCoreForms=%d (FormKey=%d)", g_scForms.load() ? 1 : 0, g_fkOn.load());
    SpiritIniFormProbes();
    SpiritIniFormSize();
    SpiritIniFormControl();
    SpiritIniFormHideAct();
    SpiritIniFormFollow();
    SpiritIniSealLife();
    g_fhMode.store(IniInt(L"Spirit", L"FormHide", 0));
    g_fh4Mask.store(IniInt(L"Spirit", L"FH4Mask", 0x7F));  // 1=native hide, 2=+pin seal pos, 3=guarded direct byte hide/restore without fade, 4=full blend + root multiplier hold
    g_fzsMode.store(IniInt(L"Spirit", L"FormZeroSlot", 0));  // pc #55150: zero player kind-0 slot +2C0..+2F7 before the rebuild
    if (IniInt(L"Spirit", L"EquipDiff", 0)) EdStart();  // pc #55219: log what changes in the player chr/blk/slot objs on an equip change
    g_fatMode.store(IniInt(L"Spirit", L"FormAttach", 0));  // pc #55111: forced commit + seal request copy + state 1 -> slow path 903088/2C5FBC attach
    g_fcMode.store(IniInt(L"Spirit", L"FormCommit", 0));  // pc #55034: 3FD37C walk log + forced 3FD37C(player,1,0) per frame for ~1 s after the kick
    g_fkModelMode.store(IniInt(L"Spirit", L"FormModel", 0));  // ally #54309: model-only override + real LA transform  // [Spirit] FormKey=1: log + one swap; main installs via FormKeyInstall
}
