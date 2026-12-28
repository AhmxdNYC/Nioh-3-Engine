// sc_menu.h - what the Soul Cores translation units share besides sc_addon.h (tools plan S25).
// soulcores.cpp / crouchcancel.c are the C side (common/gamerva.h); sc_menu.cpp / sc_overlay.cpp / sc_dlc.cpp the C++ side.
#pragma once
#include <stdint.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "../n3engine/src/core_api.h"

extern "C" {
// soulcores.cpp: the swap entry points by name ("SoulCoreState" ...; nullptr = not one of ours)
void* ScSwapExport(const char* name);
// crouchcancel.c: 1 on a loading screen (game state byte [2], common/game_readers.h)
int ScGameLoading(void);
// crouchcancel.c: the crouch cancel trainer (all of it is Soul Cores'): get / set as the old Boss Rematch row; the Core tick that binds
// the Frames tool; its settings, read once the ini is there
int Nioh3SoulCores_CcGet(void);
int Nioh3SoulCores_CcSet(int on);
void ScCcTick(void* ctx);
void N3CcLoadIni(const wchar_t* ini);
// soulcores.cpp (soul_damage_game.h): soul core damage in %, which = 0 summons, 1 transformations; set = live + saved, returns the value
// now; state 1 = on, 0 = not asked yet, -1 = no Combat tool / not on this game version
int ScDmgGet(int which);
int ScDmgSet(int which, int pct);
int ScDmgState(void);
int ScGlowPut(uint64_t chr, const float* v);  // second_press_glow.h: r, g, b, how narrow; 1 = on, 2 = recoloured one of the game's, 0 = not possible
void ScGlowOff(int present);  // 0 = the actor is gone: nothing is written
// sc_overlay.cpp: 1 while the mod menu is open (any tab); the crouch cancel panel hides then
int ScMenuOpenAny(void);
}
#define ScCcGet() Nioh3SoulCores_CcGet()
#define ScCcSet(on) Nioh3SoulCores_CcSet(on)

namespace addon {
// sc_base.cpp: paths, image, Grva (DllMain); ini + defaults (DllMain, before any read); the Core table (Nioh3Mod_Init)
void ScBaseInit(HMODULE self);
const wchar_t* IniPath();  // sc_base.cpp: Nioh3SoulCores.ini beside the DLL
void ScRemoteStart();      // sc_remote.cpp: \\.\pipe\nioh3soulcores, [Remote] Pipe = 1 (dev commands spirit / tenshin)
void ScIniInit();
void ScSetCore(const Nioh3CoreApi* core);
const Nioh3CoreApi* ScCore();
// forms.cpp: resolves the sites and installs the form hooks on its own thread (code decrypted, Core claims first)
void ScFormsStart();
// sc_menu.cpp
int ScMenuStart(const Nioh3CoreApi* core);  // the "page.SoulCores" tab (0 = no Core v4: keys still run, no tab)
bool ScMenuOpen();                           // this DLL's tab is open in the mod menu
int ScOverlayLines(char (*lines)[64], uint32_t* colors, int max);
void ScOverlayLook(int* v);
// sc_overlay.cpp
void ScOverlayStart();
void ScOverlayKick();
// sc_dlc.cpp
const char* DlcLockCoreItem(int itemId);
}  // namespace addon
