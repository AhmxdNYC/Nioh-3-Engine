// bossrush_catalog.h - the one place Boss Rush names the boss catalogue: the T-static Boss Catalogue (common/boss_catalog.h,
// namespace n3cat; tools plan section 5, batch A2). Boss Rush's code still spells it rcore:: (the names it had inside Boss Rematch);
// reopening rcore with the same using-directive Boss Rematch's rematch_core.h has keeps both spellings valid in one TU.
#pragma once
#include "../common/boss_catalog.h"
namespace rcore { using namespace n3cat; }
