// ---- pad feed (game input thread via the IAT hook; Present thread for own polling) ------------------------------------
// No C++ objects with destructors here: called inside __try.
volatile LONG g_lastStickRx = 0, g_lastStickRy = 0;
volatile LONG64 g_lastStickMs = 0;
void PadFeed(DWORD idx, XINPUT_STATE* st, bool own) {
    const ULONGLONG t = Now();
    PadSlot& s = g_pad[idx];
    XINPUT_GAMEPAD& g = st->Gamepad;
    InterlockedExchange(&g_lastStickRx, (LONG)g.sThumbRX);
    InterlockedExchange(&g_lastStickRy, (LONG)g.sThumbRY);
    InterlockedExchange64(&g_lastStickMs, (LONG64)t);
    padviz::Feed((int)idx, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, g.bLeftTrigger, g.bRightTrigger, t);  // raw, before any masking
    padcard::Feed(idx, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, t);  // UO #8 status card, raw, read-only
    paddebug::Record(idx, st->dwPacketNumber, g.wButtons, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY, g.bLeftTrigger, g.bRightTrigger, own, t);  // #97485 raw, read-only
    inputlog::ObservePad((int)idx, g.wButtons, g.bLeftTrigger, g.bRightTrigger, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY);
    if (g.wButtons || g.bLeftTrigger > 30 || g.bRightTrigger > 30 || g.sThumbLX > 8000 || g.sThumbLX < -8000 || g.sThumbLY > 8000 ||
        g.sThumbLY < -8000 || g.sThumbRX > 8000 || g.sThumbRX < -8000 || g.sThumbRY > 8000 || g.sThumbRY < -8000)
        InterlockedExchange64(&g_opPadInputAt, (LONG64)t);  // first-launch popup: "player idle" (menu/overlayprompt.h)
    const uint32_t prev = s.prev;
    uint32_t raw = g.wButtons;
    if (g.sThumbLY > ((prev & B_SU) ? 12000 : 20000)) raw |= B_SU;  // hysteresis: no edge flicker at the threshold
    if (g.sThumbLY < -((prev & B_SD) ? 12000 : 20000)) raw |= B_SD;
    if (g.sThumbLX < -((prev & B_SL) ? 12000 : 20000)) raw |= B_SL;
    if (g.sThumbLX > ((prev & B_SR) ? 12000 : 20000)) raw |= B_SR;
    const BYTE trigOn = g_open ? 100 : 30;
    const BYTE trigOff = g_open ? 40 : 30;
    if (g.bLeftTrigger > ((prev & B_LT) ? trigOff : trigOn)) raw |= B_LT;
    if (g.bRightTrigger > ((prev & B_RT) ? trigOff : trigOn)) raw |= B_RT;
    const N3GameStateApi* const gs = g_gsTool;
    const int stops = gs ? gs->stop_flags() : -1, loadPad = g_loadPad;
    const bool loading = gamegate::LoadRuns(loadPad, stops), noMenu = gamegate::NoMenuYet(loadPad, g_stopPaused, stops);
    AcquireSRWLockExclusive(&g_modalLock);         // #105887: vs ModalityToKey on the keyboard thread
    s.prev = raw;
    s.loadHeld = gamegate::LoadHeld(s.loadHeld, raw, loading);
    s.modalSnap &= raw;                            // UO #14: a released snapshot bit is live again
    const uint32_t live = raw & ~s.modalSnap;      // what the menu may act on (gestures and the game side still see raw)
    ReleaseSRWLockExclusive(&g_modalLock);
    const uint32_t pressed = live & ~prev;
    g_padHeld[idx] = (LONG)live;
    if (pressed && InputTrusted(0, idx, own)) ModalityToPad(idx, pressed, own);
    g_padHeldAt[idx] = (LONG64)t;
    if(g_coverToken.load()) {
        if((pressed & XINPUT_GAMEPAD_B)!=0){CancelCoverInput();if(!own)g.wButtons&=~XINPUT_GAMEPAD_B;}
        const bool cov = !own && CoverCaptures(t); if (!own) paddebug::RecordBlock(cov ? paddebug::kMenuOpen : 0u);
        if(cov){memset(&g,0,sizeof(g));st->dwPacketNumber+=0x40000000u;}
        else if(!own && t<g_coverCancelUntil.load())g.wButtons&=~XINPUT_GAMEPAD_B;
        return; // cover cancellation/staleness must not leave normal menu latches capturing
    }

    if (g_disabled) { if (!own) paddebug::RecordBlock(0u); return; }  // #97559: a disabled menu hides nothing; clear stale bits
    ForceCloseIfDead(t);
    const bool alive = Alive(t, 1000);
    // open/close gesture
    const uint32_t hm = g_cfg.holdMask;
    bool tapModified = false;
    if (g_open && (hm & (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK))) {
        // While open, Start/Options does nothing: never the open gesture, and Home is View / Create now (#44181).
        s.nTaps = 0; s.tap0 = s.lastTap = s.synthUntil = 0;
        s.holdStart = 0; s.holdFired = false; s.passHold = false;
        g_holdSince = 0;
    } else if (hm && g_cfg.gesture == 1) {
        const bool down = (raw & hm) == hm, wasDown = (prev & hm) == hm;
        if (s.nTaps && t - s.lastTap >= (ULONGLONG)g_cfg.tapGapMs) {  // no further press in time: decide what the game sees
            if (down && wasDown && s.nTaps == 1) s.passHold = true;       // still held: a real hold, the game gets it now
            else if (!g_open && g_cfg.swallowTaps) s.synthUntil = t + 120;  // finished tap(s): replay one tap
            s.nTaps = 0;
        }
        if (!down) s.passHold = false;
        if (down && !wasDown) {
            if (s.nTaps && t - s.tap0 > (ULONGLONG)g_cfg.tapWindowMs) s.nTaps = 0;
            if (s.nTaps == 0) s.tap0 = t;
            ++s.nTaps;
            s.lastTap = t;
            s.synthUntil = 0;
            if (s.nTaps >= 3) {
                s.nTaps = 0;
                if (alive) Request(t, 2);
                else s.passHold = true;
            }
        }
        if (!own && g_cfg.swallowTaps && down && !s.passHold && s.nTaps) {
            g.wButtons &= (WORD)~hm;
            tapModified = true;
        } else if (!own && t < s.synthUntil && !down) {
            g.wButtons |= (WORD)hm;
            tapModified = true;
        }
    } else if (hm) {
        if ((raw & hm) == hm) {
            if (g_cfg.holdMs <= 0) {
                if ((pressed & hm) && alive) Request(t, 2);
            } else {
                if (!s.holdStart) {
                    s.holdStart = t;
                    s.holdFired = false;
                }
                if (!s.holdFired && alive) {
                    g_holdSince = (LONG64)s.holdStart;
                    g_holdSeen = (LONG64)t;
                    if (t - s.holdStart >= (ULONGLONG)g_cfg.holdMs) {
                        s.holdFired = true;
                        g_holdSince = 0;
                        Request(t, 2);
                    }
                }
            }
        } else {
            if (s.holdStart && !s.holdFired) g_holdSince = 0;
            s.holdStart = 0;
            s.holdFired = false;
        }
    }
    // [Menu] OverlayPad: hold View (Back / Select / Create) + press D-pad Down = OverlayKey (show / hide the top-right reminder).
    // The D-pad Down of the chord never reaches the game (hidden until released); View itself passes as usual.
    if (s.ovEat && !(raw & XINPUT_GAMEPAD_DPAD_DOWN)) s.ovEat = false;
    if (g_cfg.ovPad && !g_open && !g_rbOn && (raw & ~prev & XINPUT_GAMEPAD_DPAD_DOWN) && (raw & XINPUT_GAMEPAD_BACK)) {
        s.ovEat = true;
        if (alive) { InterlockedExchange(&g_ovKeySrc, 2); InterlockedExchange(&g_ovKeyReq, 1); }
    }
    if(!own && t<g_coverCancelUntil.load())g.wButtons&=~XINPUT_GAMEPAD_B;
    if (g_open) { InterlockedOr(&g_pressed, (LONG)PadNav(pressed)); InterlockedOr(&g_padPressed, (LONG)PadNav(pressed)); }
    else if (g_promptOn) InterlockedOr(&g_promptPressed, (LONG)PadNav(pressed));  // first-launch popup (menu/overlayprompt.h)
    if (own) return;
    uint32_t dbgBlock = tapModified ? (uint32_t)paddebug::kTapSwallow : 0u;  // #97485
    if (tapModified) st->dwPacketNumber += 0x40000000u;
    {   // #9324 lease; #9909: a masked button held when the lease ends stays hidden until released (unmasking a held A = a fresh press for the game)
        const WORD shared = g_gameMask && t < (ULONGLONG)g_gameMaskUntil ? (WORD)g_gameMask : (WORD)0;
        const WORD mk = masklease::Hide((WORD)(shared | masklease::Active(g_maskLeases, t)), g.wButtons, s.maskHeld);
        if (mk) { g.wButtons &= (WORD)~mk; st->dwPacketNumber += 0x40000000u; dbgBlock |= paddebug::kMaskLease; }
    }
    if (!loading && (g.wButtons & s.loadHeld)) {
        if (!InterlockedExchange(&g_loadHeldLogged, 1)) MLOG("after a load: a button held since then stays hidden from the game until it is released (pad %lu, bits %04X)", idx, s.loadHeld);
        g.wButtons &= (WORD)~s.loadHeld; st->dwPacketNumber += 0x40000000u; dbgBlock |= paddebug::kMaskLease;
    }
    {   // #137071: hold-to-repeat in the game's own menus (menurepeat.h); never while the mod menu or a latch owns the pad
        const bool act = g_cfg.gmRepeat && g_gameMenuOpen && !g_open && !s.latch && !noMenu;
        const uint32_t rel = menurepeat::Step(g_mrep[idx], raw, act, t, g_cfg.gmRepeatSpeed);
        if (rel) {
            g.wButtons &= (WORD)~(rel & 0xFFFFu);
            if (rel & menurepeat::kLT) g.bLeftTrigger = 0;
            if (rel & menurepeat::kRT) g.bRightTrigger = 0;
            if (rel & (menurepeat::kSU | menurepeat::kSD)) g.sThumbLY = 0;
            if (rel & (menurepeat::kSL | menurepeat::kSR)) g.sThumbLX = 0;
            st->dwPacketNumber += 0x40000000u;
            if (g_mrep[idx].repeats == 1 && !InterlockedExchange(&g_mrepLogged, 1))
                MLOG("game menu hold-repeat: first repeat (pad %lu, bits %06X, speed %s)", idx, rel, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        }
        // #138311: a held left stick direction pulses the matching D-pad button (the stick itself: #140978 below)
        // #192: only while a game menu still holds the pad at this poll (not in the gate's 150 ms tail, not after the game's
        // input-block list empties: the field reads the pad again then, ~0.5 s before the menu signal drops)
        const uint32_t dp = menurepeat::StickPulseGate(
            menurepeat::StickStep(g_mstk[idx], menurepeat::StickDominant(raw, g.sThumbLX, g.sThumbLY),
                                  raw & (menurepeat::kDUp | menurepeat::kDDown | menurepeat::kDLeft | menurepeat::kDRight), act, t, g_cfg.gmRepeatSpeed),
            g_gameMenuLive != 0);
        if (dp) {
            g.wButtons |= (WORD)dp;
            st->dwPacketNumber += 0x40000000u;
            if (g_mstk[idx].pulses == 1 && !InterlockedExchange(&g_mstkLogged, 1))
                MLOG("game menu left stick as D-pad: first pulse (pad %lu, bits %04X, speed %s)", idx, dp, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
        }
        // #140978: the game's menu keeps game time running and its player movement still reads the left stick, so a held stick
        // walked the character behind the menu. Centre it for the game; the menu still steps from the D-pad pulses above (the
        // StickStep input is the raw stick, read before this). Time-stopped / control-off-only screens keep the stick (menurepeat.h).
        if (act && alive && g_gameMenuStick && (g.sThumbLX || g.sThumbLY)) {  // alive: a stalled overlay never leaves the stick stuck
            if (!InterlockedExchange(&g_mstkBlockLogged, 1))
                MLOG("game menu open (game time running): left stick held back from the game so the character stays still; menu steps come from the stick D-pad pulses (pad %lu, stick %d,%d, #140978)",
                     idx, (int)g.sThumbLX, (int)g.sThumbLY);
            g.sThumbLX = 0; g.sThumbLY = 0;
            st->dwPacketNumber += 0x40000000u;
            dbgBlock |= paddebug::kGameMenuStick;
        }
    }
    if (s.ovEat && (g.wButtons & XINPUT_GAMEPAD_DPAD_DOWN)) { g.wButtons &= (WORD)~XINPUT_GAMEPAD_DPAD_DOWN; st->dwPacketNumber += 0x40000000u; }
    bool blank = g_open != 0 || (g_promptOn != 0 && alive);  // the popup holds the pad like the menu (only while the overlay presents)
    if (blank) dbgBlock |= paddebug::kMenuOpen;
    if (s.latch) {
        if ((raw & ~B_STICKS) == 0) s.latch = false;
        else { blank = true; dbgBlock |= paddebug::kLatch; }
    }
    paddebug::RecordBlock(dbgBlock);
    if (blank) {
        st->dwPacketNumber += 0x40000000u;  // the neutral state gets its own packet numbers (games may cache by packet)
        const SHORT rx = g.sThumbRX, ry = g.sThumbRY;
        memset(&g, 0, sizeof(g));
        if ((g_open || g_promptOn) && !s.latch) { g.sThumbRX = rx; g.sThumbRY = ry; }  // #38155: the right stick (camera) stays live in the menu; the menu only navigates with the left stick/D-pad
    }
}

void PadFeedSafe(DWORD idx, XINPUT_STATE* st, bool own) {
    __try {
        PadFeed(idx, st, own);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_disabled, 1);
        InterlockedExchange(&g_open, 0);
        SyncFreeze();
        MLOG("exception %08lX in the pad hook - mod menu disabled for this session (input passes through)", GetExceptionCode());
    }
}
