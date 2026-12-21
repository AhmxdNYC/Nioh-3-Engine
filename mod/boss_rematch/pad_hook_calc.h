// pad_hook_calc.h - why the standalone Boss Rematch overlay did or did not hook the game's XInputGetState (ui.cpp HookPad), and the
// "pad ..." text of the "Menu: overlay on" log line. ControllerFeatures=0 ([General] in Nioh3EngineFix.ini, controller_features.h) is
// a choice, not a missing import: the log names the setting. Pure, no game access: Nioh3BossRematch/tests/pad_hook_test.cpp.
#pragma once

namespace brpad {

enum PadHook { kHooked, kSettingOff, kNoImport, kProtectFailed };

// controllerOn: ControllerFeaturesOn(); slotFound: the game's XInputGetState import slot; patched: the slot now points at our hook.
inline PadHook PadHookResult(bool controllerOn, bool slotFound, bool patched) {
    if (!controllerOn) return kSettingOff;
    if (!slotFound) return kNoImport;
    return patched ? kHooked : kProtectFailed;
}

inline const char* PadHookText(PadHook r) {
    switch (r) {
    case kHooked: return "via the game's XInputGetState (masked while the menu is open)";
    case kSettingOff: return "NOT hooked: ControllerFeatures=0 in Nioh3EngineFix.ini (Player > Controller features) - keyboard only";
    case kNoImport: return "NOT hooked (no xinput import) - keyboard only";
    default: return "NOT hooked (the XInputGetState import slot could not be patched) - keyboard only";
    }
}

}  // namespace brpad
