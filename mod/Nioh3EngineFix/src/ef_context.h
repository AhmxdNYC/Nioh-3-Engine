// ef_context.h - what Engine Fix tells the other mods through Core's context keys (shared/ef_ctx_keys.h).
#pragma once
#include <windows.h>

#include <cstdint>

#include "../../n3engine/src/core_api.h"  // audit #25: Core v4 ctx_set for the ef.* keys
#include "../../shared/abi/start_abi.h"

namespace efctx {

const Nioh3CoreApi* Core();  // nullptr = no Core v4 (yet)
void Set(const char* key, int64_t v);
const N3StartApi* Start();  // Core's service "start": how far our patches are, for whoever patches the same code after us
void Stage(int32_t stage);  // N3START_*
int64_t ReadKey(const char* key, int64_t def);  // def = nobody has written it, or no Core v4
DWORD WINAPI Thread(LPVOID);  // writes the keys that change, every 100 ms

}  // namespace efctx
