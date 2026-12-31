// game_time.h - the game's time scale (0 = frozen), moved out of training/training_debug.h unchanged; shared by Training and the Combat
// tool (Boss Rush event clock). Needs B, Grva, GrRd64, TrIsDlc2 in scope.
#ifndef N3_GAME_TIME_H
#define N3_GAME_TIME_H
static __attribute__((noinline)) float DbgTimeScale(void) { uint64_t g = 0; float v = -1.0f; if (GrRd64(Grva(0x4759910), &g) && g) { __try { v = *(volatile float*)(g + (TrIsDlc2() ? 0x62Cu : 0x624u)); } __except (EXCEPTION_EXECUTE_HANDLER) { } } return v; }
#endif
