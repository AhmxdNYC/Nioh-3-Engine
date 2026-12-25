// charhelp_sites.h - v2.02 RVAs and checked bytes of CharHelpWait (see charhelp.h). tests/charhelp_test.cpp checks them
// against a decrypted dump when one is given.
#pragma once
#include <cstddef>
#include <cstdint>

namespace charhelp {

// ---- v2.02 RVAs ----
inline constexpr uint32_t kCallerFn = 0x39EE34;   // GameModeUpdateMain step: mgr = [4745348]; if (mgr) 90CA90(mgr, [ctx+8])
inline constexpr uint32_t kCallAt = 0x39EE4B;     // its `call 90CA90`, retargeted to the thunk
inline constexpr uint32_t kJoin = 0x90CA90;       // CharacterUpdateEventJoin(mgr, G): if mgr[1408h] && G: KtglEventWait(mgr+1448h)
inline constexpr uint32_t kEventWait = 0x3D7CC8;  // KtglEventWait(event): signalled byte event+99h
inline constexpr uint32_t kPhase5Join = 0x3963A8; // CharacterUpdateJoin(mgr, G): if mgr[1408h] && G: JobGroupWait(G, 0)
inline constexpr uint32_t kGroupWait = 0x3E7CC;   // JobGroupWait(G, mode): while [G+34h] > 1: JobHelpStep([G+8], G, &flag, mode)
inline constexpr uint32_t kHelpStep = 0x403A0;    // JobHelpStep(pool, G, flag*, mode): runs/steals one job of depth >= [G+20h]

struct MgrFields {
    uint32_t kicked;  // phase kicked, 90CA90 waits only when set
    uint32_t event;   // phase-6 join event
};
inline constexpr MgrFields kMgrNew = {0x1430, 0x1470}, kMgrOlder = {0x1408, 0x1448};  // 3.00.x / game 2.02
inline constexpr uint32_t kSignalledOff = 0x99;   // event: signalled byte (KtglEventWait 3D7CDE)

// masked byte checks (0x100 = any byte: rip displacements and call rel32 checked as targets instead)
inline constexpr uint16_t W = 0x100;
inline const uint16_t kCallerBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, W,    W,    W,    W,    0x48, 0x85, 0xC9,
                                 0x74, 0x09, 0x48, 0x8B, 0x52, 0x08, 0xE8, W,    W,    W,    W,    0x48, 0x83, 0xC4, 0x28, 0xC3};
inline const uint16_t kJoinBytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x30, 0x14, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9,
                               0x74, 0x18, 0x48, 0x85, 0xD2, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x70, 0x14, 0x00, 0x00, 0xE8, W,
                               W,    W,    W,    0xC6, 0x83, 0x30, 0x14, 0x00, 0x00, 0x00};
inline const uint16_t kJoinBytesOlder[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x08, 0x14, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9,
                                    0x74, 0x18, 0x48, 0x85, 0xD2, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x48, 0x14, 0x00, 0x00, 0xE8, W,
                                    W,    W,    W,    0xC6, 0x83, 0x08, 0x14, 0x00, 0x00, 0x00};
inline constexpr size_t kJoinCallOff = 30;
inline const uint16_t kPhase5Bytes[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x30, 0x14, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xC2,
                                 0x48, 0x8B, 0xD9, 0x74, 0x16, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8,
                                 W,    W,    W,    W,    0xC6, 0x83, 0x30, 0x14, 0x00, 0x00, 0x00};
inline const uint16_t kPhase5BytesOlder[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x08, 0x14, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xC2,
                                      0x48, 0x8B, 0xD9, 0x74, 0x16, 0x48, 0x85, 0xC0, 0x74, 0x0A, 0x33, 0xD2, 0x48, 0x8B, 0xC8, 0xE8,
                                      W,    W,    W,    W,    0xC6, 0x83, 0x08, 0x14, 0x00, 0x00, 0x00};
inline constexpr size_t kPhase5CallOff = 31;
// JobGroupWait 3E7CC .. its loop: rsi = [G+8]; flag = 1; ... r9d = mode; rdx = G; rcx = rsi; call 403A0; ... cmp eax,1; jg
inline const uint16_t kGroupWaitBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83,
                                    0xEC, 0x20, 0x48, 0x8B, 0x71, 0x08, 0x45, 0x33, 0xF6, 0x41, 0x8B, 0xFE, 0xC6, 0x44, 0x24, 0x48,
                                    0x01, 0x33, 0xC0, 0x0F, 0xB6, 0xEA, 0x48, 0x8B, 0xD9, W,    W,    W,    W,    W,    W,    0xEB,
                                    0x2A, 0x41, 0xB9, 0x02, 0x00, 0x00, 0x00, 0x4C, 0x8D, 0x44, 0x24, 0x48, 0x81, 0xFF, 0x00, 0x40,
                                    0x00, 0x00, 0x48, 0x8B, 0xD3, 0x48, 0x8B, 0xCE, 0x44, 0x0F, 0x42, 0xCD, 0xE8, W,    W,    W,
                                    W,    0xFF, 0xC7, 0x33, 0xC0, W,    W,    W,    W,    W,    W,    0x83, 0xF8, 0x01, 0x7F, 0xD1};
inline constexpr size_t kGroupWaitCallOff = 76;
// #170851: EF patch J1 (shipped default 1) turns the two `lock cmpxchg [reg+34h], r14d` reads of the group count in this
// loop (3E7F5, 3E821) into plain loads `mov eax, [reg+34h]; nop6`. Same value read, so both forms are accepted there;
// before this a J1 install (every shipped ini) made CharHelpWait refuse to install on PC2 ('code bytes differ').
inline constexpr size_t kGwJ1Off[2] = {0x3E7F5 - 0x3E7CC, 0x3E821 - 0x3E7CC};
inline const uint8_t kGwJ1Stock[2][6] = {{0xF0, 0x44, 0x0F, 0xB1, 0x71, 0x34}, {0xF0, 0x44, 0x0F, 0xB1, 0x73, 0x34}};
inline const uint8_t kGwJ1Plain[2][6] = {{0x8B, 0x41, 0x34, 0x0F, 0x1F, 0x00}, {0x8B, 0x43, 0x34, 0x0F, 0x1F, 0x00}};
// JobHelpStep head: push rbx,rsi,r13,r15; sub rsp,38h; movsx eax,word [rdx+20h]; xor r13d,r13d; mov r15,rcx; test r9d,r9d
inline const uint16_t kHelpStepBytes[] = {0x40, 0x53, 0x56, 0x41, 0x55, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x0F,
                                   0xBF, 0x42, 0x20, 0x45, 0x33, 0xED, 0x4C, 0x8B, 0xF9, 0x45, 0x85, 0xC9};

inline bool MatchBytes(const uint8_t* p, const uint16_t* pat, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (pat[i] != W && p[i] != (uint8_t)pat[i]) return false;
    return true;
}

// Which places the exe's own two join functions use for the manager's fields; null = neither set, all bytes of one have to match.
inline const MgrFields* MgrOf(const uint8_t* join, const uint8_t* phase5) {
    if (MatchBytes(join, kJoinBytes, sizeof kJoinBytes / 2) && MatchBytes(phase5, kPhase5Bytes, sizeof kPhase5Bytes / 2)) return &kMgrNew;
    if (MatchBytes(join, kJoinBytesOlder, sizeof kJoinBytesOlder / 2) && MatchBytes(phase5, kPhase5BytesOlder, sizeof kPhase5BytesOlder / 2))
        return &kMgrOlder;
    return nullptr;
}

// JobGroupWait 3E7CC: fixed bytes plus each count read either stock (lock cmpxchg) or J1 (plain mov)
inline bool MatchGroupWait(const uint8_t* p) {
    if (!MatchBytes(p, kGroupWaitBytes, sizeof kGroupWaitBytes / sizeof kGroupWaitBytes[0])) return false;
    for (int k = 0; k < 2; ++k) {
        bool stock = true, plain = true;
        for (int i = 0; i < 6; ++i) {
            stock = stock && p[kGwJ1Off[k] + i] == kGwJ1Stock[k][i];
            plain = plain && p[kGwJ1Off[k] + i] == kGwJ1Plain[k][i];
        }
        if (!stock && !plain) return false;
    }
    return true;
}

}  // namespace charhelp
