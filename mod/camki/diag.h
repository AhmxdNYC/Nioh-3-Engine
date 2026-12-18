// diag.h - read-only research tools behind F7 / F8 (nothing here changes the game):
//   F7: three shots (camera stick LEFT, RIGHT, STILL) of the camera objects and every float near the player, then a diff.
//   F8: dump of the Ki-pulse ring (the player's action/Ki fields sampled every worker tick).
// Two diagnostic hooks feed the shots: the CameraModeTps constructor (3b4288) and a view helper (9fd530).
#pragma once
#include <stdint.h>

void InstallDiagHooks(uint64_t base);  // tried once each, before the camera hooks
void DiagWatchCamera(uint64_t base);   // worker tick: a camera the constructor hook saw becomes the F7 camera
void DiagSearchStep(uint64_t base);    // worker tick once a player exists: next slice of the camera search (after the first F7)
void DiagKeys(uint64_t base);          // worker tick: F7 / F8 edges, then one Ki ring sample
void DiagHeartbeat(uint64_t base);     // every 10 s: the "alive" line
