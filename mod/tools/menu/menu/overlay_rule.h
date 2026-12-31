// overlay_rule.h - the one place that decides whether a mod's overlay is on screen: hidden over the game's own menus ([Menu]
// HideOverlaysInGameMenus) and over the mod menu ([Menu] HideOverlaysInModMenu). Everybody gets this answer: a mod that asks the
// "menustate" service (overlay_hide), an image drawn through the "overlay" service (layer_set, card: nothing to ask), and the menu's own
// counter, controller and input display.
// While the mod menu shows a mod's own page, that mod's overlays stay: the player sees what a position / size / colour row does. Who asks is
// known by the address of the calling code, so no mod has to say its name and a new overlay needs nothing here.
#pragma once
#include <windows.h>
#include <atomic>

namespace ovrule {

struct State {
    bool gameMenu;    // the game's own menu is open
    bool hideInGame;  // HideOverlaysInGameMenus
    bool modMenu;     // our menu is open: it decides alone then (the game menu under it does not count)
    bool hideInMod;   // HideOverlaysInModMenu
};
constexpr bool Hide(const State& s, bool ownPage) { return s.modMenu ? s.hideInMod && !ownPage : s.gameMenu && s.hideInGame; }

inline std::atomic<const void*> g_pageModule{nullptr};  // the DLL whose page the menu shows now, null = none (present.h, once per picture)
inline std::atomic<bool> g_menuPage{false};             // one of the menu's own overlay pages (FPS, Controller, Input Display) is on screen
constexpr int kLayerMax = 16;
inline std::atomic<const void*> g_layerFrom[kLayerMax]{};  // code that sent the layer through the service, null = the menu itself (never hidden)

inline const void* ModuleOf(const void* code) {
    void* base = nullptr;
    return code ? RtlPcToFileHeader(const_cast<void*>(code), &base) : nullptr;
}
inline bool OnPageOf(const void* code) {
    const void* page = g_pageModule.load(std::memory_order_relaxed);
    return page && ModuleOf(code) == page;
}
inline void LayerFrom(int id, const void* code) {
    if (id >= 0 && id < kLayerMax) g_layerFrom[id].store(code, std::memory_order_relaxed);
}
inline const void* LayerFrom(int id) { return id >= 0 && id < kLayerMax ? g_layerFrom[id].load(std::memory_order_relaxed) : nullptr; }

}  // namespace ovrule
