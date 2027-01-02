// master_key_live_test.c - Shift+U from the press to the message (ai/master_key.h), with a Core and an ini of the test's own: the mod on, switched off during the game, off from the start, a file that
// refuses, a missing tool. The loader's part (LiveToggle=1 = loaded while off) is n3engine/tests/loader_smoke.cpp "dormant". Not a game test.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/livegate.h"
#define N3_INPUT_LINK_H
#define N3_SWITCH_NOTE_H
typedef struct { int x; } N3Key;
static volatile LONG t_press; static int t_menu, t_tools = 1, t_notes, t_on, t_online; static char t_second[160], t_store[8]; static wchar_t t_dir[MAX_PATH], t_ini[MAX_PATH];
static uint32_t N3KeyPressed(N3Key* k, const char* m, const char* s, const char* key) { (void)k; return !strcmp(m, "EnemyAI") && !strcmp(s, "AiMaster") && !strcmp(key, "SwitchKey") ? (uint32_t)InterlockedExchange(&t_press, 0) : 0; }
static int N3SwitchBusy(void) { return t_menu; }
static int N3SwitchNote(const char* n, int on, const char* s) { (void)n; ++t_notes; t_on = on; snprintf(t_second, sizeof t_second, "%s", s); return 1; }
static DWORD N3P_EngineExeW(wchar_t* p, DWORD n) { return (DWORD)_snwprintf(p, n, L"%ls\\Nioh3.exe", t_dir); }
static void Log(const char* f, ...) { (void)f; }
static volatile long t_flag; static int t_core;   // the test's Core: reads the ini again when it is told to
static void Changed(void) { ++t_core; t_flag = GetPrivateProfileIntW(L"Mods", L"EnemyAI", 1, t_ini) != 0; }
static Nioh3CoreApi t_api; static const Nioh3CoreApi* g_ea_core = &t_api;
static int g_am_ready = 1, g_am_want, g_am_state, g_ai_asked, g_ai_tier, g_mw_on, g_applied; static volatile LONG g_mw_ready; static struct { int on; } g_on;
static int t_given; static char t_own[MAX_PATH], t_dll[MAX_PATH]; static void AiPath(char* o, size_t n, const char* f) { snprintf(o, n, "%s", strstr(f, ".dll") ? t_dll : t_own); }
static int AiKnowsBosses(void) { return t_tools; }
static void SdStore(const char* k, const char* v) { if (!strcmp(k, "AiMaster.Enable")) snprintf(t_store, sizeof t_store, "%s", v); if (!strcmp(k, "AiMaster.SoftLockGiven")) { ++t_given; WritePrivateProfileStringA("AiMaster", "SoftLockGiven", v, t_own); } }
static int AiWanted(void) { return g_am_want; }
static int AiMayRun(int w, int mod, int tools, int online, int tier) { return w && mod && tools && !online && !tier; }
static void AiMasterApply(int on) { if (on != g_am_state) ++g_applied; g_am_state = on; }
#include "../../ai/master_key.h"
static int bad, n;
#define CK(c) do { ++n; if (!(c)) { ++bad; printf("FAIL %d: %s (on %d, \"%s\")\n", __LINE__, #c, t_on, t_second); } } while (0)
static void Frames(int ms) { for (int i = 0; i < ms / 10; ++i) { MkTick(); AiMasterApply(AiMayRun(AiWanted(), lg_on(), AiKnowsBosses(), g_on.on, g_ai_tier)); Sleep(10); } }
static void Press(void) { t_notes = 0; t_core = 0; g_applied = 0; t_store[0] = 0; InterlockedIncrement(&t_press); Frames(400); }
static int Ini(const wchar_t* k) { return GetPrivateProfileIntW(L"Mods", k, -1, t_ini); }
static void Off(void) { WritePrivateProfileStringW(L"Mods", L"EnemyAI", L"0", t_ini); Changed(); }
int main(void) {
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); _snwprintf(t_dir, MAX_PATH, L"%lsn3mk_%lu", tmp, GetCurrentProcessId()); CreateDirectoryW(t_dir, 0); _snwprintf(t_ini, MAX_PATH, L"%ls\\Nioh3Engine.ini", t_dir);
    WritePrivateProfileStringW(L"Mods", L"Training", L"0", t_ini); WritePrivateProfileStringW(L"Mods", L"EnemyAI", L"0", t_ini);
    _snprintf(t_own, MAX_PATH, "%ls\\own.ini", t_dir); _snprintf(t_dll, MAX_PATH, "%ls\\sl.dll", t_dir); { FILE* f = fopen(t_dll, "w"); if (f) fclose(f); } WritePrivateProfileStringW(L"Mods", L"SoftLock", L"0", t_ini);
    t_api.version = NIOH3_CORE_API_VERSION; t_api.size = sizeof t_api; t_api.mods_changed = Changed; lg_bind_ptr(&t_flag); g_am_want = 1; Frames(100);   // the game started with the mod off
    CK(!g_am_state && Ini(L"SoftLock") == 0 && !t_given); Press(); Frames(700); CK(Ini(L"SoftLock") == 1 && t_given == 1);   // off as shipped: Soft Lock waits; on for the first time: it comes too
    CK(Ini(L"EnemyAI") == 1 && lg_on() && t_core == 2 && g_am_want == 1 && g_am_state == 1 && g_applied == 1 && t_notes == 1 && t_on == 1 && !strcmp(t_second, MK_NEXT_ON) && !strcmp(t_store, "1"));
    CK(Ini(L"Training") == 0);   // nobody else is switched
    Press(); CK(Ini(L"EnemyAI") == 1 && lg_on() && !t_core && !g_am_want && !g_am_state && g_applied == 1 && t_notes == 1 && !t_on && !strcmp(t_store, "0"));   // on: only [AiMaster] Enable, as ever
    CK(Ini(L"SoftLock") == 1); WritePrivateProfileStringW(L"Mods", L"SoftLock", L"0", t_ini);   // off again leaves it alone; then the player switches it off: it stays off, also in the next game
    InterlockedExchange(&g_mk_sl, 0); Press(); Frames(700); CK(g_am_state && Ini(L"SoftLock") == 0 && t_given == 1 && g_mk_sl == 4); Press(); CK(!g_am_state);
    WritePrivateProfileStringA("AiMaster", "SoftLockGiven", 0, t_own); WritePrivateProfileStringW(L"Mods", L"SoftLock", 0, t_ini); InterlockedExchange(&g_mk_sl, 0); Press(); Frames(700); CK(Ini(L"SoftLock") == -1 && g_mk_sl == 1);   // the loader has not written its switch yet: wait
    WritePrivateProfileStringW(L"Mods", L"SoftLock", L"0", t_ini); Frames(700); CK(Ini(L"SoftLock") == 1 && t_given == 2); Press();
    WritePrivateProfileStringA("AiMaster", "SoftLockGiven", 0, t_own); WritePrivateProfileStringW(L"Mods", L"SoftLock", L"0", t_ini); DeleteFileA(t_dll); InterlockedExchange(&g_mk_sl, 0); Press(); Frames(700); CK(Ini(L"SoftLock") == 0 && t_given == 2 && g_mk_sl == 4); Press();   // not installed
    Off(); Frames(50); Press(); CK(Ini(L"EnemyAI") == 1 && lg_on() && g_am_want && g_am_state && t_notes == 1 && t_on);   // both were off: one press
    Off(); Frames(50); CK(!g_am_state); InterlockedIncrement(&t_press); Frames(60); InterlockedIncrement(&t_press); Frames(400); CK(lg_on());   // off during the game, a hasty second press
    if (!g_am_state) Press(); CK(g_am_state);
    Off(); Frames(50); g_on.on = 1; Press(); CK(lg_on() && !g_am_state && t_on == 1 && strstr(t_second, "plays with you")); g_on.on = 0; Frames(50); CK(g_am_state);   // co-op: it waits
    Off(); Frames(50); t_tools = 0; Press(); CK(!Ini(L"EnemyAI") && !lg_on() && t_notes == 1 && !t_on && !strcmp(t_second, MK_NO_TOOL)); t_tools = 1;
    t_menu = 1; Press(); CK(!lg_on() && !t_notes); t_menu = 0;   // the mod menu is open
    SetFileAttributesW(t_ini, FILE_ATTRIBUTE_READONLY); g_am_want = 0; Press(); Frames(1200); CK(!lg_on() && t_notes == 1 && !t_on && !strcmp(t_second, MK_NO_FILE) && !g_am_want && !t_store[0]);   // it says so and changes nothing
    SetFileAttributesW(t_ini, FILE_ATTRIBUTE_NORMAL); Press(); CK(lg_on() && g_am_state && t_on == 1);
    DeleteFileA(t_own); DeleteFileA(t_dll); DeleteFileW(t_ini); RemoveDirectoryW(t_dir); printf("master_key_live: %d checks, %d bad\n", n, bad); return bad != 0; }
