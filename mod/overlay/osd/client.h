// client.h - the overlay as a client of the Present tool (shared/abi/present_abi.h). The tool holds the hooks, decides which thread and
// which queue are safe, and calls one stage at a time; the overlay never waits for or meets another call of its own.
//   INSTALLED     the engine renders and the hooks are in (or could not be put in)
//   TICK          once per frame of the game: rates, menu input and switches
//   DRAW          once per displayed frame (on the frame-generation presenter's own context while that runs)
//   CONTEXT_LOST  finish and release what was made with that context
//   PRESENTED     what became of the frame that was drawn
#pragma once

struct {  // what the last DRAW of the game's own frame put on screen (the menu's cover)
    uint64_t call = 0;
} g_drawn;

void ClientInstalled(bool ok) {
    if (!g_info.known) PSkip_UnknownBuild(g_info.owner, "overlay engine readouts (frame / CPU-thread numbers)", nullptr);  // #169438
    if (!ok) {
        OLOG("the Present tool could not hook the game - no overlay this session (the patches are unaffected)");
        g_menu->disable("the game's Present could not be hooked");
    } else if (g_menu->enabled()) {
        g_menu->install_input();
    }
}
void ClientTick(const N3PrFrame& f) {
    if (f.context != g_tickContext) {
        g_tickContext = f.context;
        g_st = Stats{};
    }
    g_lastTick = f.qpc;
    if (!g_firstDraw) g_firstDraw = f.qpc;  // popup clock starts at the first hooked game frame
    UpdateStats(f);
    g_menu->tick();
}
int32_t ClientDraw(const N3PrFrame& f) {
    static bool logged = false;
    const bool fg = (f.flags & N3PR_FF_FG_CONTEXT) != 0;
    if (!DrawFrame(fg ? g_fgCtx : g_ctx, f)) return 0;
    ++g_st.draws;
    if (!fg) {
        g_menu->cover_drawn((uint64_t)f.swapchain, f.generation);
        g_drawn.call = f.call;
    }
    if (!logged) {
        logged = true;
        OLOG("first overlay frame drawn (%d quads)", g_n);
    }
    return 1;
}
void ClientPresented(const N3PrFrame& f) {
    if (g_drawn.call && g_drawn.call == f.call) {
        g_drawn.call = 0;
        g_menu->cover_presented(f.generation, f.result);
    }
}
int32_t OnFrame(void*, const N3PrFrame* f) {
    switch (f->stage) {
        case N3PR_ST_INSTALLED: ClientInstalled(f->result != 0); break;
        case N3PR_ST_CONTEXT_LOST: DestroyCtx(f->flags & N3PR_FF_FG_CONTEXT ? g_fgCtx : g_ctx); break;
        case N3PR_ST_TICK: ClientTick(*f); break;
        case N3PR_ST_DRAW: return ClientDraw(*f);
        case N3PR_ST_PRESENTED: ClientPresented(*f); break;
    }
    return 0;
}
// Why the GPU was removed, if it was. Engine Fix's crash record has the long version.
void LogGpu(ID3D12Device* dev) {
    if (!dev) {
        OLOG("gpu no game device (nothing was drawn yet)");
        return;
    }
    __try {
        const unsigned long hr = (unsigned long)dev->GetDeviceRemovedReason();
        const char* n = hr == 0 ? "S_OK (device not removed)" : hr == 0x887A0005 ? "DXGI_ERROR_DEVICE_REMOVED"
                      : hr == 0x887A0006 ? "DXGI_ERROR_DEVICE_HUNG (GPU timeout / TDR)" : hr == 0x887A0007 ? "DXGI_ERROR_DEVICE_RESET"
                      : hr == 0x887A0020 ? "DXGI_ERROR_DRIVER_INTERNAL_ERROR" : hr == 0x887A002B ? "DXGI_ERROR_ACCESS_DENIED" : "?";
        OLOG("gpu GetDeviceRemovedReason = %08lX %s", hr, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        OLOG("gpu GetDeviceRemovedReason faulted: device already destroyed");
    }
}
// The overlay or the menu crashed: the tool logged where and calls nothing here any more. GitHub #97: whether the GPU was gone tells such
// a crash from an overlay bug (short lines: the crash upload keeps 120 characters of each).
void OnOff(void*, int32_t) {
    InterlockedExchange(&g_disabled, 1);
    OLOG("the overlay or the menu failed (see the PRESENT: line in Nioh3Engine.log) - both are off for this session");
    g_menu->disable("it failed");  // the player's input goes to the game again
    LogGpu(g_ctx.dev ? g_ctx.dev : g_fgCtx.dev);
}

enum class Tool { Ok, Missing, Old };
// Asks the Present tool for the frames. wanted: the player has something to see, so the game is hooked for it. Without that the overlay
// still draws when another module has the game hooked.
Tool AddClient(bool wanted) {
    const auto* t = static_cast<const N3PresentApi*>(N3SvcGet(g_info.core, N3_PRESENT_SVC, 3));
    if (!t) return N3SvcGet(g_info.core, N3_PRESENT_SVC, 1) ? Tool::Old : Tool::Missing;
    if (!(t->delivered() & N3PR_ST_DRAW)) return Tool::Old;
    N3PrFrameClient c{};
    c.size = sizeof c;
    c.order = 0;
    c.fn = OnFrame;
    c.off = OnOff;
    c.stages = N3PR_ST_INSTALLED | N3PR_ST_CONTEXT_LOST | N3PR_ST_TICK | N3PR_ST_DRAW | N3PR_ST_PRESENTED;
    c.flags = wanted ? N3PR_CF_HOOK : 0;
    return t->frame_add(&c, "Overlay") ? Tool::Ok : Tool::Old;
}
