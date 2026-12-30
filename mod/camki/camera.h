// camera.h - the player-facing camera feature: distance, lens and right/up offset from Nioh3CamKiProbe.ini, released while
// a game screen is open (screen.h), plus the soul-core follow (height and distance from Nioh3BossRematch's exports).
#pragma once
#include <stdint.h>

int CamKiOn(void);                       // main.cpp: [Mods] CamKi, live (1 without a Core that has live flags)
void InstallCameraHooks(uint64_t base);  // tried once each; DllMain (Windows) or the worker (Proton, after a player exists)
int CamDistOn(void);                     // 1 = a distance of the ini is in use (and a hook is there to set it)
void LoadCamIni(void);                   // worker, every 2 s
void CameraHeartbeat(uint64_t base);     // worker, every 10 s: HOOK / OFFSET / BOOM / CHAIN lines (+ the newest CAM line)
void CamRecSample(uint64_t base);        // #123844 worker tick: one camera line a second into Nioh3CamKiProbe.log
