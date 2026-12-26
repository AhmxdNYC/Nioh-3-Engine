// reset_client.h - a mod's side of "reset to defaults" (shared/abi/reset_abi.h; the Menu tool does the work). C and C++. Tools load before the mods: asked once.
//   static const N3ResetOwner kOwner = {sizeof kOwner, 0, "SoulCores", "Soul Cores", NULL, Differ, Reset, NULL};
//   static N3Reset g_reset;  N3ResetStart(&g_reset, core, &kOwner);
//   in the page: if (N3ResetHas(&g_reset, page)) a row N3ResetLabel(&g_reset, page) / N3ResetValue(..), help N3ResetHelp(..); on A: N3ResetPress(..)
// page 0 = "Reset this mod", for the mod's first page; other pages have "Reset this page".
#ifndef N3_RESET_CLIENT_H
#define N3_RESET_CLIENT_H
#include "../n3engine/src/core_api.h"
#include "../shared/abi/reset_abi.h"
typedef struct { const N3ResetApi* api; int32_t id; const N3ResetOwner* owner; } N3Reset;
static inline int N3ResetStart(N3Reset* r, const Nioh3CoreApi* core, const N3ResetOwner* o) {  // 0 = no reset rows; the caller's log says it once: N3_RESET_NONE
    const N3ResetApi* a = (const N3ResetApi*)N3SvcGet(core, N3_RESET_SVC, 1);
    r->id = a ? a->add(o) : 0;
    r->owner = o;
    r->api = r->id > 0 ? a : NULL;
    return r->api != NULL;
}
static inline int N3ResetHas(const N3Reset* r, int32_t page) { return r->api && (!page || r->owner->differ(page) >= 0); }
static inline const char* N3ResetText(const N3Reset* r, int32_t page, int32_t part) { return r->api ? r->api->text(page ? N3RESET_PAGE : N3RESET_MOD, part) : ""; }
static inline const char* N3ResetLabel(const N3Reset* r, int32_t page) { return N3ResetText(r, page, N3RESET_LABEL); }
static inline const char* N3ResetValue(const N3Reset* r, int32_t page) { return N3ResetText(r, page, N3RESET_VALUE); }
static inline const char* N3ResetHelp(const N3Reset* r, int32_t page) { return N3ResetText(r, page, N3RESET_HELP); }
static inline int32_t N3ResetPress(const N3Reset* r, int32_t page, char* say, int32_t n) {
    if (say && n > 0) say[0] = 0;
    return r->api ? r->api->press(r->id, page, say, n) : N3RESET_REFUSED;
}
#define N3_RESET_ROW 0x7FFF0000  // a page's row ids from here on are reset rows: + the owner's page
#define N3_RESET_NONE "reset: the Menu tool is missing or older (Mods\\Tools\\Menu, service 'reset'): no rows to reset the settings"
#endif
