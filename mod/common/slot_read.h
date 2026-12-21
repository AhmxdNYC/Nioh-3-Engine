// Gap-2 slot readers. No include guard: each Training site asks for one body.
// SlotOf closes over g_slot_act and N3T_SLOTS. SlotAlive also closes over
// g_slot_native, NativeSlotAlive, g_nsp, and g_sp_actor.
#if defined(N3_SLOT_OF_HERE)
static int SlotOf(uint64_t a) { for (int s = 0; a && s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) return s; return -1; }
#endif
#if defined(N3_SLOT_ALIVE_HERE)
static int SlotAlive(int s) { if (s < 0 || s >= N3T_SLOTS || !g_slot_act[s]) return 0; if (g_slot_native[s]) return NativeSlotAlive(s); for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] == g_slot_act[s]) return 1; return 0; }
#endif
