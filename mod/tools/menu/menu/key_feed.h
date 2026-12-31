// ---- keyboard feed (DirectInput hook / own polling). keys = 256-byte DIK state -----------------------------------------
void KeyFeed(uint8_t* keys, bool own) {
    const ULONGLONG t = Now();
    uint32_t raw = 0;
    if (g_cfg.dik && (keys[g_cfg.dik] & 0x80)) raw |= K_TOGGLE;
    for (const NavKey& k : kNavKeys)
        if (keys[k.dik] & 0x80) raw |= k.bit;
    // #106087: + taps that went down and up between two reads (message-hook edges, see LatchKeyMsg)
    uint32_t tapped = (uint32_t)InterlockedExchange(&g_keyMsgEdge, 0) & ~raw & ~g_keyPrev;
    for (uint32_t b = tapped; b; b &= b - 1) {
        const int i = KeyBitIndex(b & (0u - b));
        if ((int32_t)((uint32_t)g_keyMsgAt[i] - g_keySeenDownAt[i]) <= 0) tapped &= ~(1u << i);  // that press was seen by a read
    }
    for (uint32_t b = raw; b; b &= b - 1) g_keySeenDownAt[KeyBitIndex(b & (0u - b))] = (uint32_t)t;
    const uint32_t pressed = (raw & ~g_keyPrev) | tapped;
    const uint32_t released = g_keyPrev & ~raw;
    g_keyPrev = raw;
    // UO #14; the press itself still acts below (#105941). #159254: injected keys (SendInput) never switch the modality either;
    // the LL hook verdict applies to own polls too (GetAsyncKeyState sees injected keys like real ones).
    const uint32_t injected = pressed & (uint32_t)g_keyInjected;
    if (injected && !InterlockedExchange(&g_injLogged, 1))
        MLOG("injected keyboard input (%s, SendInput): drives the menu but never switches input modality", KeyBitName(injected));
    const uint32_t realPressed = pressed & ~injected;
    if (realPressed && InputTrusted(1, 0, own)) ModalityToKey(realPressed, own);
    {
        const bool nav = g_open != 0;
        struct Hk { uint32_t bit; const char* name; int allow; };
        const Hk hks[] = {
            {K_TOGGLE, g_cfg.keyName[0] ? g_cfg.keyName : "menu", 1},
            {K_ESC, "esc", 1},
            {K_UP, "up", nav}, {K_DOWN, "down", nav}, {K_LEFT, "left", nav}, {K_RIGHT, "right", nav},
            {K_ENTER, "enter", nav}, {K_NPENTER, "enter", nav}, {K_BACKSP, "back", nav},
        };
        for (const Hk& k : hks) {
            if (!k.allow) continue;
            if (pressed & k.bit) inputlog::ObserveKey(k.name, 1, 1);
            if (released & k.bit) inputlog::ObserveKey(k.name, 0, 1);
        }
    }
    g_keyHeld = (LONG)raw;
    g_keyHeldAt = (LONG64)t;
    if(g_coverToken.load()) {
        if((pressed & K_ESC)!=0){CancelCoverInput();if(!own)keys[DIK_ESCAPE]=0;}
        if(!own && CoverCaptures(t))memset(keys,0,256);
        else if(!own && t<g_coverCancelUntil.load())keys[DIK_ESCAPE]=0;
        return;
    }
    if(!own && t<g_coverCancelUntil.load())keys[DIK_ESCAPE]=0;
    if (g_disabled) return;
    ForceCloseIfDead(t);
    if ((pressed & K_TOGGLE) && Alive(t, 1000)) Request(t, 1);
    if (g_cfg.ovDik) {  // [Menu] OverlayKey: press edge -> the Present thread shows / hides the top-right reminder
        const bool down = (keys[g_cfg.ovDik] & 0x80) != 0;
        if (down && !g_ovKeyPrev && !g_rbOn && !g_searchFocus) { InterlockedExchange(&g_ovKeySrc, 1); InterlockedExchange(&g_ovKeyReq, 1); }
        g_ovKeyPrev = down;
    }
    if (g_promptOn && !g_open) InterlockedOr(&g_promptPressed, (LONG)KeyNav(pressed));  // first-launch popup (menu/overlayprompt.h)
    if (g_open) {
        // Report box: typed keys come as window messages (SwallowMessage). The DirectInput edges only drive the box when this
        // session never delivered a key message (fallback), and Backspace there is never "back".
        uint32_t kp = pressed;
        if (g_searchFocus) kp = 0u;
        else if (g_rbOn) kp = g_rbKeyMsg ? 0u : (kp & ~(uint32_t)K_BACKSP);
        else if (t < (ULONGLONG)InterlockedCompareExchange64(&g_searchExitUntil, 0, 0))
            kp &= ~(uint32_t)(K_ESC | K_ENTER | K_NPENTER | K_DOWN);
        InterlockedOr(&g_pressed, (LONG)KeyNav(kp));
    }
    InterlockedAnd(&g_keyLatch, (LONG)raw);  // released keys leave the latch
    // Escape x3 opens the menu. The first presses are held back from the game for TapGapMs; a lone press (or two) is replayed
    // to it afterwards as one short press; a press that is still held after the gap is a real hold and passes at once.
    bool escHide = false, escSynth = false;
    if (g_cfg.escDik) {
        const bool down = (keys[g_cfg.escDik] & 0x80) != 0, wasDown = g_escPrevDown;
        g_escPrevDown = down;
        if (g_open && down && !wasDown) g_escMuteUntil = t + (ULONGLONG)g_cfg.tapWindowMs;  // Esc x3 toggles: 1st closes
        if (g_open || g_promptOn || (g_keyLatch & K_ESC) || t < g_escMuteUntil) {  // the open menu / popup (or the press that just opened/closed it) owns Escape
            if (!g_open && down) escHide = true;
            g_escTaps = 0;
            g_escPass = false;
            g_escSynth = 0;
        } else {
            if (g_escTaps && t - g_escLast >= (ULONGLONG)g_cfg.tapGapMs) {
                if (down && wasDown && g_escTaps == 1) g_escPass = true;
                else if (g_cfg.swallowTaps) g_escSynth = t + 120;
                g_escTaps = 0;
            }
            if (!down) g_escPass = false;
            if (down && !wasDown) {
                if (g_escTaps && t - g_escTap0 > (ULONGLONG)g_cfg.tapWindowMs) g_escTaps = 0;
                if (g_escTaps == 0) g_escTap0 = t;
                ++g_escTaps;
                g_escLast = t;
                g_escSynth = 0;
                if (g_escTaps >= 3) {
                    g_escTaps = 0;
                    if (Alive(t, 1000)) {
                        Request(t, 3);
                        InterlockedOr(&g_keyLatch, (LONG)K_ESC);  // the third press stays hidden until released
                        escHide = true;
                    } else {
                        g_escPass = true;
                    }
                }
            }
            if (g_cfg.swallowTaps && down && !g_escPass && g_escTaps) escHide = true;
            else if (t < g_escSynth && !down) escSynth = true;
        }
    }
    if (own) return;
    if (escHide) keys[g_cfg.escDik] = 0;
    else if (escSynth) keys[g_cfg.escDik] = 0x80;
    if (g_cfg.dik) keys[g_cfg.dik] = 0;  // the menu key belongs to the mod
    if (g_cfg.ovDik) keys[g_cfg.ovDik] = 0;  // so does the overlay key
    if (g_open && (g_rbOn || g_searchFocus)) { memset(keys, 0, 256); return; }  // the Report box or inline search owns the whole keyboard while active
    const uint32_t hide = (g_open || g_promptOn ? K_NAV : 0u) | (uint32_t)g_keyLatch;
    if (hide)
        for (const NavKey& k : kNavKeys)
            if (hide & k.bit) keys[k.dik] = 0;
}

void KeyFeedSafe(uint8_t* keys, bool own) {
    __try {
        KeyFeed(keys, own);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_disabled, 1);
        InterlockedExchange(&g_open, 0);
        SyncFreeze();
        MLOG("exception %08lX in the keyboard hook - mod menu disabled for this session (input passes through)", GetExceptionCode());
    }
}
