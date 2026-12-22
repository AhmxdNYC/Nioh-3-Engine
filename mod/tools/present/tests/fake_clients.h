// fake_clients.h - the users of the Present tool as they are in the game, for the real present.c in the fake game (present_world.h):
// one submit client and two frame clients for Engine Fix, one frame client for the menu and overlay, a v2 observer and a filter.
#pragma once

// ---- Engine Fix as a client ----
static void EfSubmit(void* x, const N3PrSubmit* s) {
    Obj* const q = (Obj*)s->queue;
    Obj* const* l = (Obj* const*)s->lists;
    const EclFnW next = (EclFnW)g_api.submit;
    const int game = (s->flags & N3PR_SF_GAME) != 0;
    Obj* arr[130];
    UINT n = s->count;
    const UINT stamped = EfStampBefore(q, n, l, arr);
    (void)x;
    if (stamped) {
        n = stamped;
        l = arr;
    }
    EfTiles(q, n, game);
    if (g_ef.heads) EfHead(q, n, game);
    if (game) EfScene(q);
    if (!EfCbv(q, n, l, next) && !(game && EfMirror(q, n, l, next))) next(q, n, l);
    if (g_ef.heads) EfHeadDone();
    if (stamped) EfStampAfter(q);
}
static int32_t EfStages(void* x, const N3PrFrame* f) {
    (void)x;
    switch (f->stage) {
        case N3PR_ST_INSTALLED:
            if (!f->result) {
                Say("ef upmirror stopped");
                Say("ef scenemirror stopped");
                Say("ef cbvupload stopped");
            }
            Say("ef gpuopt install at %lld ms", (long long)SleptMs());
            Say("ef pso install");
            break;
        case N3PR_ST_CONTEXT: Say("ef new device"); break;
        case N3PR_ST_CONTEXT_LOST:
            if (!(f->flags & N3PR_FF_FG_CONTEXT)) Say("ef framewarp reset");
            break;
        case N3PR_ST_FRAME:
            EfFrame((Obj*)f->queue);
            Say("ef frame: gpuopt");
            Say("ef frame: gimerge");
            Say("ef frame: samelook");
            break;
        case N3PR_ST_RATES: EfRates(f->rates->rendered, f->rates->ticks); break;
        case N3PR_ST_BEFORE_DRAW:
            if (!g_ef.warp) break;
            if (f->flags & N3PR_FF_PROXY) EfWarpProxy((Obj*)f->proxy_queue);
            else if (!(f->flags & (N3PR_FF_FSR | N3PR_FF_FOREIGN))) {
                EfWarpBottom();
                EfWarpApply((Obj*)f->queue, (Obj*)f->swapchain);
            }
            break;
    }
    return 0;
}
static int32_t EfStampFrame(void* x, const N3PrFrame* f) { (void)x; (void)f; Say("ef frame: fgstamp"); return 0; }

// ---- the menu and overlay as a client ----
static int32_t OverlayStages(void* x, const N3PrFrame* f) {
    static __declspec(thread) uint64_t call, generation;
    Obj* l[1] = {&O_ov};
    Obj* const q = (Obj*)(f->proxy_queue ? f->proxy_queue : f->queue);
    (void)x;
    switch (f->stage) {
        case N3PR_ST_INSTALLED: Say(f->result ? "menu input hooks" : "menu off: no hook"); return 0;
        case N3PR_ST_TICK: Say("menu tick"); return 0;
        case N3PR_ST_DRAW:
            Say("overlay draw");
            ((EclFnW)q->vt[10])(q, 1, l);
            ((WaitFnW)q->vt[14])(q, &O_fence, 7);
            if (f->flags & N3PR_FF_FG_CONTEXT) return 1;
            Say("menu cover drawn on %s", ((Obj*)f->swapchain)->name);
            call = f->call;
            generation = f->generation;
            return 1;
        case N3PR_ST_PRESENTED:
            if (call && f->call == call) Say("menu cover presented %08X same%d", (unsigned)f->result, f->generation == generation);
            return 0;
    }
    return 0;
}

// ---- Diagnostics and Frame Pacing (v2) ----
static void DiagEvent(void* x, int32_t ev, int64_t a, int64_t b) { (void)x; ModEvent(ev, a, b); }
static int32_t PaceFilter(void* x, void* sc, uint32_t* s, uint32_t* f, const void* c, int32_t role) { (void)x; (void)sc; (void)c; return ModFilter(s, f, role); }
static void PaceRefused(void* x, void* sc, int32_t hr) { (void)x; (void)sc; (void)hr; Say("filter refused"); }

static int32_t AddFrames(int32_t order, uint32_t stages, N3PrFrameFn fn, const char* owner) {
    N3PrFrameClient c = {sizeof c};
    c.order = order;
    c.stages = stages;
    c.fn = fn;
    c.flags = N3PR_CF_HOOK;
    return g_api.frame_add(&c, owner);
}
static int32_t AddSubmits(int32_t order, uint32_t flags, N3PrSubmitFn fn, const char* owner) {
    N3PrSubmitClient c = {sizeof c};
    c.order = order;
    c.flags = flags;
    c.fn = fn;
    return g_api.submit_add(&c, owner);
}
static void AddClients(void) {  // any order: the `order` numbers decide
    AddFrames(200, N3PR_ST_FRAME, EfStampFrame, "EngineFix");
    g_api.observer_add(100, DiagEvent, 0, 0, 1, "Diagnostics");
    AddFrames(10, N3PR_ST_INSTALLED | N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST | N3PR_ST_FRAME | N3PR_ST_RATES | N3PR_ST_BEFORE_DRAW, EfStages, "EngineFix");
    AddFrames(0, N3PR_ST_INSTALLED | N3PR_ST_TICK | N3PR_ST_DRAW | N3PR_ST_PRESENTED, OverlayStages, "MenuOverlay");
    AddSubmits(1000, N3PR_CF_HOOK | N3PR_CF_NESTED, EfSubmit, "EngineFix");
    g_api.filter_add(0, PaceFilter, PaceRefused, 0, 0, "FramePacing");
}
