// menu_input_svc.h - the v5 part of the "menustate" service (shared/abi/menustate_abi.h): what the menu's input hooks know, for
// modules without a menu. One block on purpose: it moves with the menu. Included by tool_services.h. The reading side is
// common/menu_link.h; both sides together: tests/menu_calls_test.cpp.
#pragma once
#include "../../../shared/abi/menustate_abi.h"
#include "../../../input/inputlog.h"

namespace menuinput {

inline int SwallowMessage(const void* msg) { return menu::SwallowMessage(static_cast<const tagMSG*>(msg)) ? 1 : 0; }
inline int ReportHeld() { return menu::ReportWindowHeld() ? 1 : 0; }
inline uint64_t ReportAnchorMs() { return menu::ReportAnchorMs(); }
inline int TipSkipAllowed() { return menu::CoverTipAllowed() ? 1 : 0; }
inline int LastRelease(int64_t* ageMs, int64_t* heldMs) {
    long long age = 0, held = 0;
    const bool have = inputlog::kReader.lastRelease(&age, &held);
    if (ageMs) *ageMs = age;
    if (heldMs) *heldMs = held;
    return have ? 1 : 0;
}
inline int AnyDown() { return inputlog::kReader.anyDown() ? 1 : 0; }
inline int InputTail(char* dst, int cap, int maxN, int* n) {
    if (n) *n = 0;
    if (!dst || cap <= 0 || maxN <= 0) return 0;
    const int bytes = inputlog::kReader.writeTail(dst, cap, maxN), have = inputlog::kReader.count();
    if (n && bytes > 0) *n = have < maxN ? have : maxN;
    return bytes;
}

}  // namespace menuinput
