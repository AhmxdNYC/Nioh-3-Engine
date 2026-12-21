// #177453 / #177454: AIDEC logs a plan change, a new AI request, and a chosen attack.
// Timer values are on that line. A timer-only change does not log. No game.
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/ai_decision_log.h"

static AiDecSnap Snap(int plan, int req, int attack) {
    AiDecSnap s;
    memset(&s, 0, sizeof s);
    s.ok = 1; s.plan = plan; s.req = req; s.attack = attack; s.idx = attack >= 0 ? 2 : -1;
    s.beh = 17; s.atk = 840; s.recast = 2.5f;
    s.t1554 = 0.10f; s.t1930 = 0; s.t1938 = 0; s.t1558 = 1.20f; s.t1568 = 0; s.t1db8 = 0; s.t192c = 3.40f;
    return s;
}

int main(void) {
    AiDecSnap plan = Snap(12, -1, -1);
    assert(AiDecWant(0, &plan) == 1);
    assert(AiDecWant(&plan, &plan) == 0);
    AiDecSnap timers = plan; timers.t1554 = 9.0f; timers.atk = 1;
    assert(AiDecWant(&plan, &timers) == 0);
    AiDecSnap req = plan; req.req = 30;
    assert(AiDecWant(&plan, &req) == 1);
    AiDecSnap cleared = req; cleared.req = -1;
    assert(AiDecWant(&req, &cleared) == 0);
    AiDecSnap atk = plan; atk.attack = 0x4E2C; atk.idx = 2;
    assert(AiDecWant(&plan, &atk) == 1);
    AiDecSnap idle; memset(&idle, 0, sizeof idle); idle.ok = 1; idle.plan = idle.req = idle.attack = -1;
    assert(AiDecWant(0, &idle) == 0);
    AiDecSnap bad = plan; bad.ok = 0;
    assert(AiDecWant(0, &bad) == 0);
    char line[512];
    assert(AiDecFormat(line, sizeof line, "Yasha", 373762, &atk) > 0);
    assert(strstr(line, "AIDEC Yasha (chr 373762)"));
    assert(strstr(line, "plan 12"));
    assert(strstr(line, "beh 17"));
    assert(strstr(line, "req none"));
    assert(strstr(line, "attack 0x4E2C idx 2"));
    assert(strstr(line, "timers atk 840"));
    assert(strstr(line, "recast 2.50"));
    assert(strstr(line, "1554 0.10"));
    assert(strstr(line, "1930 0.00"));
    assert(strstr(line, "1938 0.00"));
    assert(strstr(line, "1558 1.20"));
    assert(strstr(line, "1568 0.00"));
    assert(strstr(line, "1DB8 0.00"));
    assert(strstr(line, "192C 3.40"));
    assert(AiDecFormat(line, sizeof line, "Yasha", 373762, &req) > 0);
    assert(strstr(line, "req 30"));
    assert(strstr(line, "attack none"));
    assert(AiDecFormat(line, sizeof line, "", 1, &plan) > 0);
    assert(strstr(line, "AIDEC boss (chr 1)"));
    printf("ai_decision_log_test ok\n");
    return 0;
}
