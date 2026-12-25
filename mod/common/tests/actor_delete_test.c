// actor_delete_test.c - removing a boss while the game still uses it (crash 2026-12-22 21:44:03, Nioh3.exe+0x25FB6C, auto retry).
// A small model of the game's frame around the real common/boss_spawn.h: join the last character job, empty the despawn queue, start the
// jobs (a real thread holds the actor), then the mods' tick. The game's direct delete frees at once; its queue frees at the next frame.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int g_n, g_fail;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

typedef struct { uint32_t h0, h1; uint32_t state; } Act;  // first 8 bytes = the actor's handle, as in the game
enum { ST_NONE, ST_LIVE, ST_FREED = 0x38 };
static Act g_a[3]; static int g_in[3];
static uint64_t g_queue[8]; static int g_nq, g_direct, g_freed;
static HANDLE g_job, g_go; static volatile LONG g_jobBad;

static void Destroy(uint64_t a) {
    for (int i = 0; i < 3; ++i) if ((uint64_t)&g_a[i] == a && g_in[i]) { g_in[i] = 0; g_a[i].state = ST_FREED; ++g_freed; }
}
static void GameDirectDelete(uint64_t a) { ++g_direct; Destroy(a); }
static void GameQueueDelete(uint64_t a) { for (int i = 0; i < g_nq; ++i) if (g_queue[i] == a) return; g_queue[g_nq++] = a; }
static void Nop(void) {}
static uint32_t Grva(uint32_t r) { return r; }
static int GrRd64(uint32_t r, uint64_t* o) { (void)r; *o = 0; return 0; }
static void* GrFn(uint32_t r) { return r == 0x2BF7E8 ? (void*)GameDirectDelete : r == 0x681E9C ? (void*)GameQueueDelete : (void*)Nop; }
static int Rd64(uint64_t p, uint64_t* o) { *o = *(uint64_t*)p; return 1; }
static int Actors(uint64_t* o, int max) { int n = 0; for (int i = 0; i < 3; ++i) if (g_in[i] && n < max) o[n++] = (uint64_t)&g_a[i]; return n; }
static uint64_t PlayerChar(void) { return 0; }
static void Log(const char* f, ...) { (void)f; }
#include "../boss_spawn.h"

static DWORD WINAPI Job(void* p) {  // the character job of this frame: still reads its actors after the mods' tick
    (void)p; WaitForSingleObject(g_go, INFINITE);
    for (int i = 0; i < 3; ++i) if (g_a[i].state == ST_FREED) InterlockedIncrement(&g_jobBad);
    return 0;
}
static void JobJoin(void) { if (!g_job) return; SetEvent(g_go); WaitForSingleObject(g_job, INFINITE); CloseHandle(g_job); g_job = 0; }
static void FrameStart(void) {
    JobJoin();
    for (int i = 0; i < g_nq; ++i) Destroy(g_queue[i]);
    g_nq = 0;
    for (int i = 0; i < 3; ++i) if (!g_in[i]) g_a[i].state = ST_NONE;  // not in this frame's job list
    ResetEvent(g_go); g_job = CreateThread(0, 0, Job, 0, 0, 0);
}
static void Add(int i) { g_a[i].h0 = 0x3EE60; g_a[i].h1 = 0x100580EC; g_a[i].state = ST_LIVE; g_in[i] = 1; }

int main(void) {
    g_go = CreateEventA(0, TRUE, FALSE, 0);
    Add(0); Add(1); FrameStart();
    const uint64_t boss = (uint64_t)&g_a[0];
    CHECK(!ActorDeletePending());
    ActorDelete(boss);                             // the retry, in the tick, while this frame's job holds the boss
    CHECK(g_a[0].state == ST_LIVE && !g_direct);   // it stays whole until the job is done
    CHECK(ActorDeletePending());                   // the next boss of the same owner waits
    ActorDelete(boss);                             // a second request (gate + quit) is one removal
    FrameStart();
    CHECK(g_jobBad == 0);
    CHECK(!g_in[0] && g_in[1] && g_freed == 1 && !ActorDeletePending());  // gone in the very next frame
    Add(0); FrameStart(); CHECK(!ActorDeletePending());                   // a new boss at the same address is not "still leaving"
    ActorDelete(0); CHECK(g_nq == 0);
    for (int k = 0; k < 40; ++k) { ActorDelete((uint64_t)&g_a[k & 1]); FrameStart(); Add(k & 1); }  // many deaths
    FrameStart(); JobJoin();
    CHECK(g_jobBad == 0 && !g_direct && g_freed == 41);
    printf("actor_delete: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
