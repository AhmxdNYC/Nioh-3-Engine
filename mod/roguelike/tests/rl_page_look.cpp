// rl_page_look.cpp - a stand-in Nioh3Roguelike.dll for the menu's own test (Nioh3EngineFix/tests/menu_look_test.cpp): the real page (rl_page.h) with moments of a run that
// RlLook_Scene sets. For the pictures of the pages; the mod itself has no such thing.
#include "rl_scenes.h"
#include "../../n3engine/src/core_api.h"
extern "C" __declspec(dllexport) int RlLook_Scene(int scene) { if (scene < 0 || scene >= roguelike::kScenes) return 0; roguelike::SetScene(scene); return 1; }
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    roguelike::SceneData(); roguelike::SetScene(0);
    api->svc_publish("page.Roguelike", N3PAGES_VERSION, &roguelike::RlPages_provider, (uint32_t)sizeof roguelike::RlPages_provider, "Roguelike");
    return 7;
}
