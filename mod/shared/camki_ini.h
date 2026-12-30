// camki_ini.h - the Nioh3CamKiProbe.ini contract between the CamKi add-on (reads it every 2 s, mod/camki/camera.cpp)
// and CamKi's own Camera Customization page (writes it, mod/camki/cam_pages.cpp; 2.0.28, was EngineFix's Camera page). Only
// CamKi reads or writes this file. Keys live in [CamKiProbe]. A missing key, or a value outside its range, leaves the game camera alone;
// the offsets are clamped instead.
#pragma once

#define CAMKI_INI_FILE "Nioh3CamKiProbe.ini"
#define CAMKI_INI_SECTION "CamKiProbe"
#define CAMKI_KEY_DIST "CamDist"            // camera boom length (camera +B0), world units
#define CAMKI_KEY_FOV "CamFovDeg"           // lens in degrees (camera +40 holds radians)
#define CAMKI_KEY_RIGHT "CamOffsetRight"    // eye + target moved along the camera's right vector, world units
#define CAMKI_KEY_UP "CamOffsetUp"          // ... along its up vector
#define CAMKI_KEY_LOCK "LockOnStrength"     // #178504: only moves with a partner (grabs, finishers): 0 they do not move the camera, 100 is the game.
#define CAMKI_KEY_PULL "LockOnPull"         // how hard lock-on turns the camera to the enemy: -100 not at all, 0 or missing the game, 100 strongest.
#define CAMKI_KEY_YAW "CamYawDeg"           // #178512: degrees added around the look target. 0 or missing = today's camera.
#define CAMKI_KEY_PITCH "CamPitchDeg"       // #178512: degrees of tilt around the look target. 0 or missing = today's camera.
#define CAMKI_KEY_MARGIN "CamFloorMargin"  // TASK #194554: world units the offset camera keeps from floors/walls. Missing = 15 (v1.9.13).
#define CAMKI_KEY_POSTFX "CamEffectsOff"   // 2.0.28: 0 game, 1 motion blur + depth of field off, 2 + bloom off (was EngineFix's
                                            // [ExtraPerf] XPOST; copied from there once while this key is missing, cam_post.cpp)
#define CAMKI_KEY_ZOOM_KEY "CamZoomKey"      // the shortcut (manifest.ini, Shift+Y) that switches CamDist off and on
#define CAMKI_KEY_ZOOM_OFF "CamZoomOff"      // 1 = CamDist is kept but not used: the game's own distance
#define CAMKI_KEY_DIAG_SHOT "DiagShotKey"   // diagnostic keys (camki/diag.cpp), read by the Input tool as manifest.ini declares them.
#define CAMKI_KEY_DIAG_KI "DiagKiKey"       // Missing or 0 = off.
#define CAMKI_KEY_ON_PROTON "OnProton"      // Linux/Proton only: 0 hooks after a player exists, 1 at startup, 2 never

namespace camki_ini {
constexpr float kDistMin = 50.f, kDistMax = 4000.f;
constexpr float kZoomFirst = 885.f;  // CamDist the shortcut starts with when none is saved (the game: 585)
constexpr float kFovMin = 20.f, kFovMax = 90.f;
constexpr float kOffsetMax = 400.f;  // offsets: -kOffsetMax..kOffsetMax
constexpr float kMarginDefault = 15.f, kMarginMin = 0.f, kMarginMax = 100.f;  // CamFloorMargin (15 = the game's own margin)
}  // namespace camki_ini
