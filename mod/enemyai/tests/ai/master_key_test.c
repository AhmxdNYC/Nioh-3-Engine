// master_key_test.c - what the shortcut for the whole overhaul says (ai/master_key.h), and the text of the message (common/switch_note.h).
#include <stdio.h>
#include <string.h>
#define MK_PURE
#include "../../ai/master_key.h"
#define N3_SWITCH_NOTE_TEXT_ONLY
#include "../../../common/switch_note.h"
static int bad, n;
#define CK(c) do { ++n; if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    const char* s = 0; char m[160];
    CK(MkSay(1, 1, 0, 0, 0, 1, &s) == 1 && !strcmp(s, MK_NEXT_ON)); N3SwitchText(m, sizeof m, MK_NAME, 1, s); CK(!strncmp(m, "Enemy Encounters: Enabled\n", 26) && strlen(m) < 150);
    CK(MkSay(0, 0, 0, 0, 0, 1, &s) == 0 && !strcmp(s, MK_NEXT_OFF)); N3SwitchText(m, sizeof m, MK_NAME, 0, s); CK(!strncmp(m, "Enemy Encounters: Disabled\n", 27) && strlen(m) < 150);
    CK(MkSay(1, 0, 0, 1, 0, 1, &s) == 1 && strstr(s, "plays with you")); CK(MkSay(1, 0, 0, 0, 1, 1, &s) == 1 && strstr(s, "boss fight"));   // chosen, but it waits: said
    CK(MkSay(1, 0, 0, 0, 0, 1, &s) == 0 && strstr(s, "could not"));   // chosen and not running for no known reason: never "Enabled"
    CK(MkSay(1, 0, 1, 0, 0, 1, &s) == 0 && strstr(s, "After it: Enabled")); CK(MkSay(0, 1, 1, 0, 0, 1, &s) == 1 && strstr(s, "After it: Disabled"));   // a run decides: what is true now
    CK(MkSay(1, 1, 0, 0, 0, 0, &s) == 0 && strstr(s, "tools is missing"));
    CK(MkPlan(1, 1, 1, 0) == MK_FLIP && MkPlan(1, 1, 0, 0) == MK_MOD_ON && MkPlan(1, 0, 0, 0) == MK_SAY_TOOL && MkPlan(1, 0, 1, 0) == MK_SAY_TOOL);
    CK(MkPlan(0, 1, 0, 0) == MK_NOTHING && MkPlan(2, 1, 1, 0) == MK_NOTHING && MkPlan(1, 1, 0, 1) == MK_NOTHING && MkPlan(3, 1, 1, 0) == MK_FLIP);
    CK(MkArrived(1, 0, 9000) == 1 && MkArrived(0, 0, 100) == 0 && MkArrived(0, 1, 100) == -1 && MkArrived(0, 0, 5001) == -1);
    CK(MkGive(0, 1, 1) == 1 && MkGive(0, 1, 0) == 0 && MkGive(1, 1, 1) == -1 && MkGive(1, 1, 0) == -1 && MkGive(0, 0, 1) == -1 && MkGive(0, 0, 0) == -1);   // Soft Lock: once, only when it is there, and only after the loader has written its switch
    N3SwitchText(m, sizeof m, "Camera Zoom Out", 1, ""); CK(!strcmp(m, "Camera Zoom Out: Enabled")); N3SwitchText(m, sizeof m, "Camera Zoom Out", 0, 0); CK(!strcmp(m, "Camera Zoom Out: Disabled"));
    printf("master_key: %d checks, %d bad\n", n, bad); return bad != 0; }
