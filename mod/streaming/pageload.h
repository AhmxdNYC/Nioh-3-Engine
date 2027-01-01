// pageload.h - [Patches] PageLoad: the two narrow places of the game's page loader (models and textures in 64 KB pages) made wider, and the
// "Pages:" line that says where pages wait (pageload_calc.h).
#pragma once
#include "ioctx.h"

namespace pageload {
bool Wants(const ioctx::Ctx& io);  // the patch or the line
void Boot(const ioctx::Ctx& io);   // once the game's code is unpacked, before it creates its graphics device; too late = no effect
void Start(const ioctx::Ctx& io);  // after gamerva::Verify: the "Pages:" line
uint32_t ToRead();                 // pages that have memory and wait for their file, as of the last look (at most 50 ms old); 0 = not known
}
