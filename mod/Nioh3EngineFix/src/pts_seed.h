// pts_seed.h - #292: the present thread entry (rvas.json 1A82298) as it looks once PTS (loading/ptstart.cpp) has patched it.
// PTS replaces `mov rcx,[rcx+7720h]` at entry+9 with `call stub ; nop2` (E8 rel32 66 90) during the boot loop, i.e. before
// gamerva::Verify resolves every rvas.json entry, so the stock pattern can no longer match on another build. dllmain resolves
// the entry from this hooked form instead (gamerva::ResolveAs). Wildcards: the rel32 only.
// tests/test_anybuild_selfoverlap.py applies the PTS bytes to both dumps and checks this is unique at the entry.
#pragma once

namespace pts_seed {
constexpr unsigned kEntryRva = 0x1A82298;  // v2.02 RVA (rvas.json key)
constexpr const char* kHookedEntryPattern = "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 66 90 EB 52 48 8B";
}  // namespace pts_seed
