// plugins_wait.h - a mod with BeforeGame=1 (n3engine/src/startgate.h) starts before the drop-in plugins of plugins\. Those look for the game's
// own code while they start, so what such a mod patches later must not be in yet. It asks Pending() in a loop before those patches:
//     N3PluginsWait plugins(core, "MyMod");
//     while (plugins.Pending()) Sleep(5);
// Pending() is false at once when no plugin is switched on, and with an older loader, which has no such key (it loads every mod after the
// plugins). kLimitMs is a backstop only: longer than the loader waits for the game's mutex (3 min). What must be in before the
// game starts, and the mod's "loader.ready." line, never wait for this: the plugins start only once the game runs. C++.
#pragma once
#include <windows.h>
#include "../n3engine/src/core_api.h"
#include "loader_ctx.h"

class N3PluginsWait {
    const Nioh3CoreApi* const core_;
    const char* const who_;
    const ULONGLONG limit_;
    ULONGLONG since_ = 0;  // 0 = did not have to wait yet
    bool over_ = false;

public:
    static constexpr ULONGLONG kLimitMs = 240000;
    N3PluginsWait(const Nioh3CoreApi* core, const char* who, ULONGLONG limitMs = kLimitMs) : core_(core), who_(who), limit_(limitMs) {}
    bool Pending() {
        if (over_) return false;
        const bool pending = NIOH3_CORE_HAS_V4(core_) && core_->ctx_get && core_->ctx_get(N3CTX_LOADER_PLUGINS, 1) == 0;
        const ULONGLONG now = GetTickCount64();
        if (pending && !since_) since_ = now;
        const ULONGLONG ms = since_ ? now - since_ : 0;
        if (pending && ms < limit_) return true;
        over_ = true;
        if (pending) core_->log(who_, N3_LOG_WARN, "the plugins in plugins\\ are not through their start after %llu s: going on without waiting for them", ms / 1000);
        else if (since_) core_->log(who_, N3_LOG_INFO, "the rest of its start waited %llu ms for the plugins in plugins\\", ms);
        return false;
    }
};
