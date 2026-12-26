// codes_client.h - a mod's side of the share codes (shared/abi/codes_abi.h; the Menu tool does the work). C and C++. Tools load before the mods, so it is asked once.
//   static const N3CodeKind kKind = {sizeof kKind, 1, "BR", "Boss Rush", "Bosses > Boss Rush", prime, NULL};
//   static N3Codes g_codes;  N3CodesStart(&g_codes, core, &kKind);   then: g_codes.api ? show the code rows : none
#ifndef N3_CODES_CLIENT_H
#define N3_CODES_CLIENT_H
#include "../n3engine/src/core_api.h"
#include "../shared/abi/codes_abi.h"
typedef struct { const N3CodesApi* api; int32_t kind; } N3Codes;
static inline int N3CodesStart(N3Codes* c, const Nioh3CoreApi* core, const N3CodeKind* k) {  // 0 = no code rows; the caller's log says it once: N3_CODES_NONE
    const N3CodesApi* a = (const N3CodesApi*)N3SvcGet(core, N3_CODES_SVC, 1);
    c->kind = a ? a->add(k) : 0;
    c->api = c->kind > 0 ? a : NULL;
    return c->api != NULL;
}
#define N3_CODES_NONE "codes: the Menu tool is missing or older (Mods\\Tools\\Menu, service 'codes'): no rows to copy or paste a code"
#endif
