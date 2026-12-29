// cancel_punish.h - [CancelPunish] the seal and crouch cancel on every weapon (user 2026-12-29 12:07; the players' name: The More the Merrier cancel). A Summoning Seal thrown out of an attack is cut off at once by a crouch: the seal is not
// spent and the attack has no recovery left. The cancel itself is not touched. What it costs now:
//   1. each one counts as repeating yourself (repeat_esc.h): everybody attacks faster, one level more per cancel, whatever attack it was used on. One alone is over after [Repeat] HoldMs;
//   2. the nearest one who can hits the crouch with his fastest poke, carried up to you if need be (spin_punish.h). The crouch has no event that protects you (FINDINGS 2026-12-29 11:50) and takes about 0.27 s.
// Not out of the Severing Spin or an armoured spin, and not while you have used the Severing Spin in the last 10 s: its next deflect comes from its first frame, spin_punish.h and axe_loop.h know what to do there.
// How a cancel is told: common/tmtm.h (the Style Meter's), an attack before it wanted, the crouch acts of 3.1.1 added: out of 28B4 lead 6D4-6D7, 82A, 82B, 830-833. Pure part: tests/ai/cancel_punish_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../common/tmtm.h"
enum { CA_FH = 24, CA_REACH = 700, CA_SPIN_MS = 10000 };   // the poke hits within so many frames; who is asked at all; so long after a Severing Spin nobody runs in
static void CaCfg(SmTmtmCfg* c) { static const uint32_t k[SM_TMTM_IDS] = {0x830, 0x831, 0x832, 0x833, 0x82A, 0x82B, 0x6D4, 0x6D5}; SmTmtmCfgDefaults(c); memcpy(c->crouch, k, sizeof k); c->nCrouch = SM_TMTM_IDS; c->needAttack = 1; }
static uint32_t CaAct(uint32_t act) { return act == 0x6D6 || act == 0x6D7 ? 0x6D5 : act; }   // four stances, one crouch: the list holds eight
static int CaMayPoke(uint64_t now, uint64_t last, int gap, uint64_t spin) { return now - last >= (uint64_t)gap && (!spin || now - spin > CA_SPIN_MS); }
#ifndef RX_PURE_ONLY
static int g_ca_on = 1, g_ca_poke = 1, g_ca_gap = 700; static struct { SmTmtmCfg c; SmTmtm m; uint64_t who; ULONGLONG last; int n, pokes; uint32_t cut; } g_ca;   // cut: his last attack
static void CaLoadIni(const char* ini) { g_ca_on = GetPrivateProfileIntA("CancelPunish", "Enable", 1, ini) != 0; g_ca_poke = GetPrivateProfileIntA("CancelPunish", "Poke", 1, ini) != 0; g_ca_gap = EcClamp((int)GetPrivateProfileIntA("CancelPunish", "GapMs", 700, ini), 0, 10000); memset(&g_ca, 0, sizeof g_ca); CaCfg(&g_ca.c);
    Log("CANCELPUNISH ini: Enable %d: a seal and crouch cancel counts as repeating yourself%s", g_ca_on, g_ca_poke ? ", and the nearest one hits the crouch" : ""); }
static void CaTick(void) {   // after AlTick, before SlotTick
    if (!g_ca_on || !g_am_state) return; const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; uint16_t mo = 0; if (!row || !RxRd16(row + 0x20, &mo)) return; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    if (g_ca.who != me) { g_ca.who = me; SmTmtmReset(&g_ca.m); } const uint32_t raw = ActIdOf(pc), a = raw >= 0xFFFFu ? 0 : CaAct(raw), was = g_ca.m.act; int attack = g_ca.m.atk;
    if (a != was || !attack) { const int f = RxFileOf(me, row, now32); attack = !N3SealThrow(a) && ((f >= 0 && f < RX_NFILES && DaFirstHitM(kRxFileKey[f], raw, mo) >= 0) || DaPlayerSwing(mo)); if (attack) g_ca.cut = raw; }
    if (!SmTmtmStep(&g_ca.m, &g_ca.c, (double)now, a, attack)) return; ++g_ca.n; const int lvl = g_re_on ? ReAdd(&g_re, &g_re_c, now32) : 0; uint64_t spin = 0; for (int i = 0; i < 8; ++i) if (g_sp.old[i] > spin) spin = g_sp.old[i]; static int nl; const char* why = "";
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, CA_REACH); float pp[4]; int did = 0;
    if (!g_ca_poke || !g_sp_on) why = "off"; else if (g_sp.on || g_sp.endT || g_al.on || g_al.endT || !CaMayPoke(now, g_ca.last, g_ca_gap, spin)) why = "a spin, or too soon after the last one"; else if (g_if_safe) why = "you cannot be hit"; else if (!n || !PlayerPos(pp)) why = "nobody near"; else {
        SpInstall(); if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u; why = "nobody who is free reaches you";
        for (int used = 0; used < n && !did; ++used) {   // the nearest first
            int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) break; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
            int s = -1, fr = -1; for (int i = 0; i < SP_N; ++i) { if (g_sp.e[i].c == c) { s = i; break; } if (fr < 0 && (!g_sp.e[i].c || g_sp.e[i].left <= 0)) fr = i; } if (s < 0) s = fr; if (s < 0) continue; SpEn* e = &g_sp.e[s]; if (e->c == c && e->left > 0) continue; memset(e, 0, sizeof *e); e->c = c;
            int f = -1, fh = 0, br = 0; if (!SpAble(c, e, now, &f)) continue; const uint32_t id = SpStabOf(c, f, CA_FH, 0, &fh, &br); if (!id) continue; e->at = SpAtOf(c, br); if (br > 0 && e->at < SP_AT_CM && !SpGets(c, pp, bd, fh, e->at)) e->at = SP_AT_CM;
            if (!SpGets(c, pp, bd, fh, e->at) || !SpGo(c, id, pp, now32)) continue; SpIn(c, e, pp, bd, fh * 1000 / 60 - 20, 1, now); did = 1; g_ca.last = now; ++g_ca.pokes;
            if (nl++ < 400) Log("CANCELPUNISH you cut act 0x%X short with a seal and a crouch (0x%X): level %d, enemy %p at %d cm hits the crouch: 0x%X (first hit frame %d); %d cancels, %d answered", g_ca.cut, raw, lvl, (void*)c, bd, id, fh, g_ca.n, g_ca.pokes); } }
    if (!did && nl++ < 400) Log("CANCELPUNISH you cut act 0x%X short with a seal and a crouch (0x%X): level %d, no answer: %s; %d cancels, %d answered", g_ca.cut, raw, lvl, why, g_ca.n, g_ca.pokes); }
#endif
