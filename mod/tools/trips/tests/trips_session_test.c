// trips_session_test.c - the service "session": leases of the modes and the answer (trips_session_calc.h).
#include <stdio.h>
#include "../trips_session_calc.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    static SsState s;
    CK(!SsAny(&s) && !SsHold(&s, "", 1) && !SsHold(&s, 0, 1) && SsHold(&s, "Nobody", 0) && !SsAny(&s));
    CK(SsHold(&s, "Training", 1) && SsAny(&s) && SsHold(&s, "ComboTrials", 1) && SsHold(&s, "Training", 0) && SsAny(&s) && SsHold(&s, "ComboTrials", 0) && !SsAny(&s));
    SsHold(&s, "BossRush", 1); for (int i = 0; i < 29; ++i) SsStep(&s, 100); CK(SsAny(&s)); SsStep(&s, 100); CK(!SsAny(&s));   // 3 s without a word
    SsHold(&s, "BossRush", 1); SsStep(&s, 60000); CK(SsAny(&s));   // a load of a minute is one frame
    SsHold(&s, "BossRush", 1); for (int i = 0; i < 20; ++i) SsStep(&s, 100); SsHold(&s, "BossRush", 1); for (int i = 0; i < 20; ++i) SsStep(&s, 100); CK(SsAny(&s)); SsHold(&s, "BossRush", 0);
    s.clock = 0xFFFFFF00u; SsHold(&s, "Wrap", 1); CK(SsAny(&s)); for (int i = 0; i < 29; ++i) SsStep(&s, 100); CK(SsAny(&s)); SsStep(&s, 100); CK(!SsAny(&s));
    char n[8]; for (int i = 0; i < SS_N; ++i) { snprintf(n, sizeof n, "M%d", i); CK(SsHold(&s, n, 1)); } CK(!SsHold(&s, "TooMany", 1)); for (int i = 0; i < 30; ++i) SsStep(&s, 100); CK(SsHold(&s, "TooMany", 1));
    CK(SsAnswer(0, 0, 0) == 0 && SsAnswer(1, 0, 0) == N3SESSION_MODE && SsAnswer(0, 1, 1) == (N3SESSION_TRIP | N3SESSION_RUN));
    printf(fails ? "trips_session_test: %d FAILED\n" : "trips_session_test: OK\n", fails); return fails != 0;
}
