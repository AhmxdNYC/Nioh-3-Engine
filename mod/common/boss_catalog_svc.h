// boss_catalog_svc.h - the boss catalogue's text from the Bosses tool ("bosses" service v4 catalogue(), shared/abi/bosses_abi.h), for the
// mods that list bosses (Boss Rush, Training's menu); parse it with common/boss_catalog.h. Nobody opens the tool's files.
// Include n3engine/src/core_api.h first. Tests: tools/bosses/tests/boss_catalog_test.cpp.
#pragma once
#include <string>
#include "../shared/abi/bosses_abi.h"

namespace n3cat {
// false (out empty) = no Core v4, no Bosses tool, one older than v4, or its table is missing. Any thread; it reads a file, so not every frame.
inline bool CatalogueText(const Nioh3CoreApi* core, std::string& out) {
    out.clear();
    const auto* b = static_cast<const N3BossesApi*>(N3SvcGet(core, N3_BOSSES_SVC, 1));
    if (!N3_SVC_HAS(b, N3BossesApi, catalogue) || !b->catalogue) return false;
    const int need = b->catalogue(nullptr, 0);
    if (need <= 0) return false;
    std::string text((size_t)need + 1, '\0');
    if (b->catalogue(&text[0], need + 1) != need) return false;  // the file changed in between: the next try reads it
    text.resize((size_t)need);
    out.swap(text);
    return true;
}
}  // namespace n3cat
