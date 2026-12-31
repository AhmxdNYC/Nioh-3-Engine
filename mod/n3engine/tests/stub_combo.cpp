// stub_combo.cpp - loader_smoke "combos": two made-up mods from one DLL, as a contributor would write them. PairB gives away a service;
// PairA has Combo=PairB in its manifest and this one N3ComboBind call. Nothing else knows them.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/core_api.h"
#include "../../common/combo_bind.h"

typedef struct PairSvc { N3SvcHeader hdr; int (*bonus)(void); } PairSvc;
N3_SVC_ASSERT_HDR(PairSvc);
static int Bonus(void) { return 42; }
static const PairSvc g_svc = {N3_SVC_HDR(PairSvc, 1), Bonus};
static const Nioh3CoreApi* g_core;

extern "C" __declspec(dllexport) int PairBonus(void) {  // PairA's code: 0 = as without the combo
    static N3ComboSlot slot;
    const PairSvc* p = (const PairSvc*)N3ComboBind(&slot, g_core, "PairA", "PairB", "pairb", 1, GetTickCount64());
    return p ? p->bonus() : 0;
}
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    HMODULE me = nullptr;
    wchar_t p[MAX_PATH] = L"";
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)&Bonus, &me);
    GetModuleFileNameW(me, p, MAX_PATH);
    g_core = api;
    if (wcsstr(p, L"PairB.dll")) api->svc_publish("pairb", 1, &g_svc, sizeof g_svc, "PairB");
    return 7;
}
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int) {}
