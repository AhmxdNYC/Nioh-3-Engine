// guests_test.c - adds.h AdGuests: enemies another mod called (Training > Spawn an enemy here) are nobody's natives and none of ours either.
#include <stdint.h>
#include <stdio.h>
#include <windows.h>
#define AI_STOP_REDEAL 1
static int AiStop(void) { return 0; }
static void Log(const char* f, ...) { (void)f; }
#include "../../ai/adds.h"
static int bad; static uint32_t s_q[200]; static int s_n;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static int Queued(uint32_t h) { for (int i = 0; i < s_n; ++i) if (s_q[i] == h) return 1; return 0; }
int main(void) {
    (void)MrPoll; (void)MrHold; (void)AdDecide;
    const uint32_t in[5] = {1, 2, 3, 0, 4}; s_q[0] = 2; s_q[1] = 3; s_q[2] = 0; s_n = 3; AdNoteOurs(3);
    AdGuests(in, 5, Queued); CK(g_guest_n == 1 && AdGuest(2)); CK(!AdGuest(1) && !AdGuest(3) && !AdGuest(0));   // 1: the game's own, 3: ours
    CK(g_ours_n == 1);                                                                                      // a guest never gets into the ring of ours (limits, clean-up)
    AdNoteOurs(2); AdGuests(in, 5, Queued); CK(!AdGuest(2)); g_ours_n = g_ours_w = 0;                         // ours after all: known a moment later
    s_n = 0; AdGuests(in, 5, Queued); CK(!g_guest_n && !AdGuest(2));                                       // gone, or the number is the game's again
    static uint32_t many[200]; for (int i = 0; i < 200; ++i) many[i] = s_q[i] = 100u + (uint32_t)i; s_n = 200; AdGuests(many, 200, Queued); CK(g_guest_n == 96);
    printf("guests_test: %d failed\n", bad); return bad != 0;
}
