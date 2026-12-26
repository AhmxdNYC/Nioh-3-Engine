// diag.h - read-only research tools behind two keys that are off until set (nothing here changes the game):
//   DiagShotKey: three shots (camera stick LEFT, RIGHT, STILL) of the camera objects and every float near the player, then a diff.
//   DiagKiKey: dump of the Ki-pulse ring (the player's action/Ki fields sampled every worker tick).
// Two diagnostic hooks feed the shots: the CameraModeTps constructor (3b4288) and a view helper (9fd530).
#pragma once
#include <stdint.h>

void InstallDiagHooks(uint64_t base);  // tried once each, before the camera hooks
void DiagWatchCamera(uint64_t base);   // worker tick: a camera the constructor hook saw becomes the shot's camera
void DiagSearchStep(uint64_t base);    // worker tick once a player exists: next slice of the camera search (after the first shot)
void DiagKeys(uint64_t base);          // worker tick: the two keys, then one Ki ring sample
void DiagHeartbeat(uint64_t base);     // every 10 s: the "alive" line
