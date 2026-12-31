// bitflipguard.h - BitFlipGuard ([General] BitFlipGuard = 1 by default): one wrong bit in a pointer of a std::map / std::set.
//
// 24 Dec 2026, 3.00.02: +4E538 `cmp byte ptr [rax+19h],0` (std::map lower_bound) crashed on two CollisionUpdate threads at once with
// rax = 020001FF61176410. The tree in memory says 000001FF61176410: bit 57. The same day +768B37 (iterator --) crashed with r8 =
// 00000254EFD8AFB0, its neighbours are at 00000244EFD8....: bit 36. Six crashes in this same step since 4 Dec 2026 had bit 36 set, always
// in a left link. The cause is not proven: memory that reads wrong, or something that writes there. The log line says which of the two it
// looks like: whether the tree still holds the wrong value when it is read again.
//
// Every walk through such a tree asks "is this node the end?" (`cmp byte [node+19h], 0` or a zero register) before it uses a node, so
// that is where a wrong pointer faults. The guard is a vectored exception handler. It acts only on a READ access violation of that
// instruction in the game's own code, recognised by decoding it: no address list, no version. Then it looks for the right pointer:
//   - every address that differs from the wrong one in exactly one bit is a candidate;
//   - it has to be a node whose parent links lead to the tree's head, with a correct link back at every step;
//   - a register of the faulting code must hold a node above or below it in that same tree, or the node itself;
//   - exactly one candidate may pass.
// The true pointer is always among the candidates when one bit is wrong, so "exactly one" means the true one. Every register that holds
// the wrong pointer gets the right one (walks copy it before they ask), and the instruction runs again.
//
// Memory is left alone the first time. When the wrong value is still in the tree at a second fault on the same link, it is not a passing
// read error, and the link gets the proven pointer (compare and swap: only while the wrong one is in it). Otherwise each lookup would
// fault until the cap is used up, and the next insert or erase would write through the wrong pointer.
//
// Not repaired, so the crash and its report come as before: writes, other instructions, two or more wrong bits, freed or unreadable
// trees, no register in the tree, two possible answers, more than kMax repairs in a session. A wrong pointer that happens to be readable
// does not fault, so nobody sees it.
//
// Nothing runs while nothing faults. The handler takes no lock and no memory and reads through ReadProcessMemory, which fails instead of
// faulting. A thread that sleeps until the first repair writes the log lines.
#pragma once
#include <cstddef>
#include <cstdint>

namespace bitflipguard {

constexpr long kMax = 64;  // repairs in a session

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] BitFlipGuard (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // not used: nothing here depends on the build
    void (*onRepair)(long repairs, const char* last) = nullptr;  // after each repair, on the guard's own thread
};

// The instruction `cmp byte [base+19h], 0 / zero register`.
struct NilCheck {
    uint8_t base = 0;  // register number, 0 = rax .. 15 = r15
    int8_t reg = -1;   // the 8-bit register it is compared with, -1 = the constant 0
    bool high = false; // that register is ah / ch / dh / bh
    uint8_t len = 0;
};
bool Decode(const uint8_t* code, size_t n, NilCheck* out);

void Start(const StartInfo& info);
bool Installed();
long Repairs();
long WrittenBack();
void ResetForTest();  // the counts and the cap; only while nothing faults

}  // namespace bitflipguard
