// occlmemo.h - census memo on the custom-occluder raycast (TASK #189878, notes/redundant-work-188001.md row 5).
//
// [App]CustomOccluderRayCastThread job 3D7AA8 drains requests through FFF6C0. That function builds a query
// (start p1[1], end p1[2], flags p1[3..5], 16 hit slots) and calls 71C200 at site FFF915, which calls 71C280.
// The thread costs 0.11 core at 60 fps and 0.20 core at ~86 rendered fps. A memo can reuse a ray only when the
// same (start, end, flags) comes back. The note's ceiling is <=0.04 core, and only if <=20 % of rays repeat.
// That share is unmeasured, so the default is off and Verify defaults to 1.
//
// [Patches] OcclMemo = 0: nothing installed.
// [Patches] OcclMemo = 1, OcclMemoVerify = 1: always call 71C200, then count repeat / miss / mismatch.
//   mismatch stays 0 only when identical keys return identical hit bytes. One log line is the whole test.
// [Patches] OcclMemoVerify = 0: a repeated key copies the stored hits and skips 71C200. Do not use that until
//   a Verify=1 run has shown mismatch = 0. Stale hits on moving collision are the risk the note names.
#pragma once
#include <cstdint>

namespace occlmemo {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;
};

// Reads the two ini keys. OcclMemo = 0 returns without touching the game. Call after decryption.
void Start(const StartInfo& info);

bool Enabled();

// One status line (empty when not installed).
void StatusLine(char* buf, unsigned n, unsigned secs);

}  // namespace occlmemo
