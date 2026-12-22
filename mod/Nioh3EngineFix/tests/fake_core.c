/* fake_core.c - stand-in Core.dll (API v4) for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py): the service registry
   (svc_publish / svc_get), per-name live flags (mod_flag, fake_core_set_flag) and the module finder. Enough for EngineFix's
   Page Provider host (menu_rematch_host.h) and the providers in fake_stylemeter.c / fake_extraweapons.c. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
static struct { char name[64]; const void* t; uint32_t v, sz; } reg[32];
static int nreg;
static struct { char name[64]; volatile long v; } flags[64];
static int nflags;
static int Publish(const char* name, uint32_t v, const void* t, uint32_t sz, const char* owner) {
    int i;
    (void)owner;
    if (!name || !t || sz < 8) return 0;
    for (i = 0; i < nreg; ++i) if (!strcmp(reg[i].name, name)) return reg[i].t == t;
    if (nreg >= 32) return 0;
    snprintf(reg[nreg].name, sizeof reg[nreg].name, "%s", name); reg[nreg].t = t; reg[nreg].v = v; reg[nreg].sz = sz; ++nreg;
    return 1;
}
static const void* Get(const char* name, uint32_t minv, uint32_t* sz) {
    int i;
    for (i = 0; name && i < nreg; ++i)
        if (!strcmp(reg[i].name, name) && reg[i].v >= minv) { if (sz) *sz = reg[i].sz; return reg[i].t; }
    return NULL;
}
static volatile long* Flag(const char* name) {
    int i;
    if (!name || !name[0]) return NULL;
    for (i = 0; i < nflags; ++i) if (!_stricmp(flags[i].name, name)) return &flags[i].v;
    if (nflags >= 64) return NULL;
    snprintf(flags[nflags].name, sizeof flags[nflags].name, "%s", name); flags[nflags].v = 1;
    return &flags[nflags++].v;
}
__declspec(dllexport) void fake_core_set_flag(const char* name, int v) { volatile long* f = Flag(name); if (f) *f = v; }
__declspec(dllexport) void fake_core_unpublish(const char* name) {
    int i;
    for (i = 0; i < nreg; ++i) if (!strcmp(reg[i].name, name)) { reg[i] = reg[--nreg]; return; }
}
static struct { char k[48]; int64_t v; } ctx[32];
static int nctx;
static void CtxSet(const char* k, int64_t v) {
    int i;
    for (i = 0; i < nctx; ++i) if (!strcmp(ctx[i].k, k)) { ctx[i].v = v; return; }
    if (nctx < 32) { snprintf(ctx[nctx].k, sizeof ctx[nctx].k, "%s", k); ctx[nctx++].v = v; }
}
static int64_t CtxGet(const char* k, int64_t def) {
    int i;
    for (i = 0; i < nctx; ++i) if (!strcmp(ctx[i].k, k)) return ctx[i].v;
    return def;
}
static void* Module(const wchar_t* base) { wchar_t b[MAX_PATH]; _snwprintf(b, MAX_PATH, L"%s.dll", base); return GetModuleHandleW(b); }
static void Lg(const char* tag, int lvl, const char* fmt, ...) { (void)tag; (void)lvl; (void)fmt; }
static void Changed(void) {}
static uint32_t Gen(void) { return 1; }
static int Acq(const char* n, const char* u) { (void)n; (void)u; return 1; }
static int Refs(const char* n) { (void)n; return 0; }
static uintptr_t Base(void) { return (uintptr_t)GetModuleHandleW(NULL); }
static Nioh3CoreApi api;
__declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    if (want < 4) return NULL;
    api.version = 4; api.size = sizeof api; api.log = Lg; api.game_base = Base; api.module = Module; api.mod_flag = Flag; api.mods_changed = Changed;
    api.generation = Gen; api.svc_publish = Publish; api.svc_get = Get; api.svc_acquire = Acq; api.svc_release = Acq; api.svc_refs = Refs;
    api.ctx_set = CtxSet; api.ctx_get = CtxGet;
    return &api;
}
