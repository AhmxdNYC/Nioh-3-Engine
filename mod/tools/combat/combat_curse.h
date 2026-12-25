// combat_curse.h - the cursed look of an enemy that got up again (N3ER_RISES): the game's own curse, effect kind 0xF, as a naturally cursed enemy
// carries it. The fields and their values were found by Hennadiy1 (PR #359, mod/enemyai/ai/secondwind.h). Game thread only; written once per step.
// Look only: health, Ki, speed and damage come from the rule itself, so a version without these addresses plays the same without the look.
#pragma once
static struct { int st; uint32_t curse, stop; } g_cu;  // offsets in the character's status; st 0 = not looked yet, 1 = known, -1 = no
static __attribute__((noinline)) int CuReady(void) {
    if (g_cu.st) return g_cu.st > 0;
    const uint32_t c = Grva(0x5A4BED), s = Grva(0x5A4C22); g_cu.st = -1;  // lea r9,[status + curse block]; lea rcx,[status + suppressed effects]
    if (!c || !s) { Log("RUN LEVEL: the curse is not on this game version: an enemy that rises again does not look cursed"); return 0; }
    __try { memcpy(&g_cu.curse, (const void*)(B + c + 13), 4); memcpy(&g_cu.stop, (const void*)(B + s + 9), 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (g_cu.curse < 0x1000 || g_cu.curse > 0x8000 || g_cu.stop < 0x1000 || g_cu.stop > 0x8000) return 0;
    return g_cu.st = 1;
}
static __attribute__((noinline)) void CuSet(uint64_t st) {
    if (!CuReady()) return;
    __try {
        const uint64_t c = st + g_cu.curse; volatile uint32_t* stop = (volatile uint32_t*)(st + g_cu.stop);
        if (*stop & 0xC000u) *stop &= ~0xC000u;  // a grapple switches the effect off
        *(volatile float*)(c + 0x24) = 1.25f; *(volatile float*)(c + 0x2C) = 0.15f; *(volatile float*)(c + 0x34) = 1.05f; *(volatile uint32_t*)(c + 0x3C) = 1;
        *(volatile uint32_t*)(c + 0x48) |= 0x00010101u; *(volatile uint32_t*)(c + 0x4C) |= 0x8000u; *(volatile uint32_t*)(c + 0x50) |= 0x00010000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_cu.st = -1; Log("RUN LEVEL: the curse look raised an exception and is off"); }
}
