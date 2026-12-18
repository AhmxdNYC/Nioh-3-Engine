// Fills the EnemyAI host after every Training object exists (TASK #195909).
// Included from training_pump.h, which training.c includes last.
#ifndef N3_EA_FILL_H
#define N3_EA_FILL_H
static void EaFillHost(EaHost* h) {
    h->SlotOf = SlotOf;
    h->SlotAlive = SlotAlive;
    h->IhAlive = IhAlive;
    h->MvRepeatId = MvRepeatId;
    h->MvSeqBusy = MvSeqBusy;
    h->MvRepFind = MvRepFind;
    h->GetMoveRepeatSeq = Nioh3Training_GetMoveRepeatSeq;
    h->tr = (EaTr*)&g_tr;
    h->ih = (EaIh*)&g_ih;
    h->bm = (EaBm*)&g_bm;
    h->bh = (EaBh*)&g_bh;
    h->sph = (EaSph*)g_sph;
    h->dr = (EaDr*)&g_dr;
    h->dr_state = &g_dr_state;
    h->ih_drill_ai = &g_ih_drill_ai;
    h->ih_chase_t = &g_ih_chase_t;
    h->dr_hold = &g_dr_hold;
    h->slot_aggro = g_slot_aggro;
    h->slot_act = g_slot_act;
    h->slot_chr = g_slot_chr;
    h->slot_sp = g_slot_sp;
    h->slot_sp_ok = g_slot_sp_ok;
    h->slot_ih = g_slot_ih;
    h->mv_chase = g_mv_chase;
    h->rep_seq = g_rep_seq;
    h->rep_phase = g_rep_phase;
    _Static_assert(sizeof(g_tr) == sizeof(EaTr), "EaTr layout");
    _Static_assert(sizeof(g_ih) == sizeof(EaIh), "EaIh layout");
    _Static_assert(sizeof(g_bm) == sizeof(EaBm), "EaBm layout");
    _Static_assert(sizeof(g_bh) == sizeof(EaBh), "EaBh layout");
    _Static_assert(sizeof(g_sph[0]) == sizeof(EaSph), "EaSph layout");
    _Static_assert(sizeof(g_dr) == sizeof(EaDr), "EaDr layout");
    _Static_assert((char*)&g_tr.face - (char*)&g_tr == __builtin_offsetof(EaTr, face), "EaTr.face");
    _Static_assert((char*)&g_tr.bp - (char*)&g_tr == __builtin_offsetof(EaTr, bp), "EaTr.bp");
    _Static_assert((char*)&g_ih.ctrl - (char*)&g_ih == __builtin_offsetof(EaIh, ctrl), "EaIh.ctrl");
    _Static_assert((char*)&g_bm.actor - (char*)&g_bm == __builtin_offsetof(EaBm, actor), "EaBm.actor");
    _Static_assert((char*)&g_bh.phase - (char*)&g_bh == __builtin_offsetof(EaBh, phase), "EaBh.phase");
    _Static_assert((char*)&g_sph[0].chase - (char*)&g_sph[0] == __builtin_offsetof(EaSph, chase), "EaSph.chase");
    _Static_assert((char*)&g_dr.chr - (char*)&g_dr == __builtin_offsetof(EaDr, chr), "EaDr.chr");
}
#endif
