// rl_moves_read.h - Roguelike: the moves on the screen, the game thread's part: ten times a second while they are wanted. Included by rl_driver.h, before RlFrame.
#pragma once
struct RlMoves { rl::MvNow n; bool ok; uint64_t at; };
SRWLOCK g_rlMovesLock = SRWLOCK_INIT;
RlMoves g_rlMoves;                   // g_rlMovesLock
volatile LONG g_rlMovesWant = 0;     // the worker: they are on and a fight is on
// What he is in the middle of, every frame: the follow-up that works now lights up, and a use of an art and its hit count for the move he is learning (rl_learn_show_calc.h)
struct { rl::LearnUse use; uint16_t doing = 0; uint8_t flow = 0; struct { uint16_t art; bool hit; } ev[16]; int n = 0; } g_rlDoing;  // g_rlMovesLock
void RlLearnEvent(uint16_t art, bool hit) { if (art && g_rlDoing.n < 16) { g_rlDoing.ev[g_rlDoing.n].art = art; g_rlDoing.ev[g_rlDoing.n++].hit = hit; } }  // under the lock
void RlLearnHit(uint16_t art) {  // a hit of the player on an enemy (rl_fx.h RlFxSeen)
    if (!g_rlMovesWant) return;
    AcquireSRWLockExclusive(&g_rlMovesLock); RlLearnEvent(rl::LearnHit(g_rlDoing.use, art, GetTickCount64()), true); ReleaseSRWLockExclusive(&g_rlMovesLock);
}
void RlDoingRead() {
    uint16_t art = 0; int flow = 0, dodge = 0;
    const N3FramesApi* const f = g_pkFrames.load(); const PkAct* const a = PkActNow(f);
    if (a) {
        const AoSkillName* const s = AoSkill(a->word);
        if (s) { if (s->kind == AO_K_MA || s->kind == AO_K_TA) { art = rl::ArtRoot((uint16_t)a->word); flow = rl::kMvfAttack; } }
        else if (SmDodgeRow(static_cast<const FmSlot*>(f->fp)[N3FR_PLAYER].ctrl, a->act, &dodge)) flow = rl::kMvfDodge;
        else flow = RlLabelHas(*a, "Quick") ? rl::kMvfQuick | rl::kMvfAttack : RlLabelHas(*a, "Strong") ? rl::kMvfStrong | rl::kMvfAttack : 0;
    }
    AcquireSRWLockExclusive(&g_rlMovesLock);
    g_rlDoing.doing = art; g_rlDoing.flow = (uint8_t)flow;
    if (a && rl::LearnSee(g_rlDoing.use, art, a->act, a->t0, GetTickCount64())) RlLearnEvent(art, false);
    ReleaseSRWLockExclusive(&g_rlMovesLock);
}
void RlMovesRead() {
    static uint64_t next = 0; static RlMoves m; const uint64_t t = GetTickCount64();
    if (g_rlMovesWant) RlDoingRead();
    if (!g_rlMovesWant || !g_ports.kit.moves || (t < next && next - t < 1000)) return;
    next = t + 100;
    memset(&m, 0, sizeof m); m.at = t;
    const PkHandNow h = PkHand(PlayerChar());
    m.ok = h.style >= 0 && g_ports.kit.moves(&m.n, PkArmOf(h.style * 2 + h.place), h.style, h.stance);
    AcquireSRWLockExclusive(&g_rlMovesLock); g_rlMoves = m; ReleaseSRWLockExclusive(&g_rlMovesLock);
}
