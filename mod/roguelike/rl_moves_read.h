// rl_moves_read.h - Roguelike: the moves on the screen, the game thread's part: ten times a second while they are wanted. Included by rl_driver.h, before RlFrame.
#pragma once
struct RlMoves { rl::MvNow n; bool ok; uint64_t at; };
SRWLOCK g_rlMovesLock = SRWLOCK_INIT;
RlMoves g_rlMoves;                   // g_rlMovesLock
volatile LONG g_rlMovesWant = 0;     // the worker: they are on and a fight is on
void RlMovesRead() {
    static uint64_t next = 0; static RlMoves m; const uint64_t t = GetTickCount64();
    if (!g_rlMovesWant || !g_ports.kit.moves || (t < next && next - t < 1000)) return;
    next = t + 100;
    memset(&m, 0, sizeof m); m.at = t;
    const PkHandNow h = PkHand(PlayerChar());
    m.ok = h.style >= 0 && g_ports.kit.moves(&m.n, PkArmOf(h.style * 2 + h.place), h.style, h.stance);
    AcquireSRWLockExclusive(&g_rlMovesLock); g_rlMoves = m; ReleaseSRWLockExclusive(&g_rlMovesLock);
}
