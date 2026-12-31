// audio_page.h - In-game F10 "Audio & Live Music" page provider ("page.Audio").
#pragma once
#include <cstdint>
#include <string>
#include "../shared/abi/pages_abi.h"

namespace audiopage {

struct HostOps {
    bool (*playBgm)(uint32_t hash);
    bool (*stopBgm)();
    bool (*victorySting)();
    uint32_t (*currentBgmHash)();
    bool (*bgmReady)();
};

void Init(volatile long* onFlag, const std::wstring& gameRoot, const HostOps& ops);
const N3PageProvider* Provider();
void Off();

}  // namespace audiopage
