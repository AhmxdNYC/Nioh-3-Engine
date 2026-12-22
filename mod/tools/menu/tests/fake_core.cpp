// fake_core.cpp - a Core.dll that hands out the table menu_dll_test.cpp gives it: the parts of the menu that find Core by its file name.
#include <windows.h>
#include "../../../n3engine/src/core_api.h"

static const Nioh3CoreApi* g_api;
extern "C" __declspec(dllexport) void FakeCore_Set(const Nioh3CoreApi* api) { g_api = api; }
extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) { return g_api && g_api->version >= want ? g_api : nullptr; }
