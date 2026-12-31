// cam_post.h - "Camera effects off" (motion blur / depth of field / bloom): CamKi's own hook since 2.0.28 (cam_post_calc.h).
#pragma once
#include <stdint.h>

struct Nioh3CoreApi;

void CamPostSetCore(const Nioh3CoreApi* core);  // Nioh3Mod_Init: the Core hook ledger (hook_claim); null = no ledger
// Worker, every 2 s: reads CamEffectsOff (first call: copies EngineFix's old XPOST once when the key is missing) and installs
// the hook the first time a level > 0 is wanted. base = Nioh3.exe; playerSeen = a player exists (the code is decrypted by then).
void CamPostTick(uint64_t base, int playerSeen);
int CamPostLevel(void);
void CamPostSetLevel(int level);  // the page: live, and saved to the ini
// 1 = hooked, 0 = not yet (nothing wanted, or waiting for the code), -1 = not on this game version / refused (see the log)
int CamPostState(void);
