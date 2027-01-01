// ct_mod_test.cpp - Combo Trials as a whole with a stand-in Core, Frames, Input, overlay, menu state and GameState: a player who records a combo with the
// key and from the menu, plays it right and wrong, the freeze and everything that ends it, the page's orders, and every partner missing. Not a game test: the places in the game's code are bytes in this
// program (the mod searches the program it runs in), the "game window" is a hidden window far off the screen, no key is pressed. Built and run by ../build.bat.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
static HWND g_front; static bool g_key; static unsigned char g_vk[256];
static HWND TestFront() { return g_front; }
static SHORT TestAsync(int vk) { return g_vk[vk & 255] ? (SHORT)0x8000 : 0; }
static FARPROC WINAPI TestProc(HMODULE h, const char* n);
static HMODULE TestModule(const wchar_t* n) { return n && !wcscmp(n, L"Core.dll") ? (HMODULE)2 : ::GetModuleHandleW(n); }
#define GetForegroundWindow TestFront
#define GetAsyncKeyState TestAsync
#define GetModuleHandleW TestModule
#define GetProcAddress TestProc
#define CT_TEST_TONE
#define CT_ONE_MS 2500  // instead of ten seconds
#include <stdint.h>
struct N3Tone { int open; };  // instead of common/tone_out.h
static volatile long g_tones; static int g_toneLen; static int16_t g_tonePx[70000];
static bool N3ToneOpen(N3Tone* t) { t->open = 1; return true; }
static void N3ToneClose(N3Tone* t) { t->open = 0; }
static bool N3TonePlay(N3Tone* t, const int16_t* px, int n) { t->open = 1; g_toneLen = n; for (int i = 0; i < n; ++i) g_tonePx[i] = px[i]; InterlockedIncrement(&g_tones); return true; }
#define CT_TEST_BACK
#define CT_TEST_BODY
#define CD_STILL TestStill
#define CD_START TestStart
#define CT_FOE_PUT TestFoePut
static void TestFoePut(uint64_t a, uint64_t ctrl, const float* p, const float* m);
static void TestStart(uint64_t ctrl, uint32_t act); static bool DoublePut(uint64_t a, float x, float y, float z, float yaw);
static void TestStill(uint64_t a);
// instead of common/player_put.h and item_counts.h: the player, his direction, being put somewhere (the game makes him idle), the camera, his items
static uint8_t g_actor[0xAA00], g_status[0x3900]; static float g_yaw = 90; static int g_puts, g_cams, g_rides; static float g_putAt[4];
static void TestIdle();
static uint64_t N3PlayerNow() { return (uint64_t)g_actor; }
static float N3PlayerYaw(uint64_t) { return g_yaw; }
static int N3PlayerRideOff() { return 0x100; }
static int N3PlayerRides(uint64_t) { return g_rides; }
static void N3PlayerPut(uint64_t pl, float x, float y, float z, float yaw) { if (DoublePut(pl, x, y, z, yaw)) return; float* p = (float*)(pl + 0x110); p[0] = g_putAt[0] = x; p[1] = g_putAt[1] = y; p[2] = g_putAt[2] = z; g_yaw = g_putAt[3] = yaw; ++g_puts; TestIdle(); }
static int N3CameraReset() { ++g_cams; return 1; }
struct TItem { uint16_t id, id2; uint32_t n; }; static TItem g_items[4];
static uint8_t* N3Items(int* n, uint32_t* size) { *n = 4; *size = sizeof(TItem); return (uint8_t*)g_items; }
static uint16_t N3ItemId(const uint8_t* r) { const TItem* t = (const TItem*)r; return t->id == t->id2 ? t->id : 0; }
// instead of common/game_readers.h and boss_spawn.h: the list of characters, a character's files, the game's removal (from the next frame on)
static uint64_t g_chars[4]; static int g_nchars, g_refs3, g_deletes, g_filesAt = -1; static uint64_t g_deleted, g_foe, g_foeHp = 5;
static int Actors(uint64_t* out, int max) { int n = 0; for (int i = 0; i < g_nchars && n < max; ++i) out[n++] = g_chars[i]; if (g_foe) out[n++] = g_foe; return n; }
static const uint32_t g_wantChar = 0x2F4D5;  // the game's double of the player
static int ResReady(uint32_t c) { return c == g_wantChar && g_refs3 && g_filesAt >= 0 && --g_filesAt < 0 ? (g_filesAt = 0, 1) : 0; }
static void ResRequest(uint32_t c) { if (c == g_wantChar) ++g_refs3; } static void ResRelease(uint32_t c) { if (c == g_wantChar) --g_refs3; }
static void ActorDelete(uint64_t a) { ++g_deletes; g_deleted = a; } static int ActorTeam(uint64_t a) { return (int)*(int32_t*)(a + 0x400); }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { *m = 1; *c = a == g_foe ? g_foeHp : 1; return 1; }
// the clipboard of this test, not the one of whoever builds it
#include "../../common/tests/codes_fake.h"
using fakeclip::g_clip; static volatile int& g_clipBusy = fakeclip::g_busy;
#include "../combotrials.cpp"
static int CodeRead(const wchar_t* s, CtTrial* t) { static CtCode w; char why[200]; if (!codesvc::Read(g_ctpCodes.kind, s, CtCodeWalk, &w, why, sizeof why) || !CtCodeDone(&w, why, sizeof why)) return 0; *t = w.t; return 1; }
#include "../../shared/tests/game_aligned.h"
#include <share.h>
#include <string>

static int g_fail, g_checks;
static volatile int g_line;  // the check it is at: Watchdog says it, should one of them never end
#define CHECK(c) do { ++g_checks; g_line = __LINE__; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
// It is over as soon as it is so; ms on an idle PC, eight times that on a busy one; slack 1 = exactly ms, where it must not be so.
template <class F> static bool Within(int ms, F&& f, int slack = 8) { for (const ULONGLONG end = GetTickCount64() + (ULONGLONG)ms * slack; GetTickCount64() < end; Sleep(10)) if (f()) return true; return f(); }

// ---- the game's code (offsets as in the game)
__attribute__((section(".text"), used)) static const uint8_t k_skill[] = {
    0x48,0x8B,0x89,0xE8,0,0,0,0x33,0xD2,0x48,0x85,0xC9,0x74,0x11,0x48,0x8B,0x49,0x20,0x8B,0x81,0xDC,0,0,0,0xC1,0xE8,0x1F,0x84,0xC0,0x74,0x04,
    0x0F,0xB7,0xC2,0xC3,0x0F,0xB7,0x81,0xDC,0,0,0,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_rowid[] = {
    0x48,0x8B,0x80,0xE8,0,0,0,0x48,0x85,0xC0,0x74,0x10,0x48,0x83,0x78,0x20,0,0x74,0x09,0x48,0x8B,0x40,0x20,0x0F,0xB7,0x40,0x0C,0xC3,0x33,0xC0,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_stance[] = {
    0x48,0x8B,0x41,0x08,0x89,0x90,0x6C,0x08,0,0,0x48,0x8B,0x01,0x4C,0x8B,0x80,0x70,0x08,0,0,0x4D,0x85,0xC0,0x74,0x11,0x41,0x83,0x78,0x10,0,0x75,0x0A,
    0x48,0x8B,0x41,0x08,0x89,0x90,0x5C,0x08,0,0,0xC3};

// The input object's questions, where front is and the stick's direction: only the bytes, nobody runs them. Offsets of this test: input at ctrl +18 / +10, went down +4A8,
// down +4C8, stick +18; front = [ctrl+A0 or +20]+A4 plus ctrl+310.
__attribute__((section(".text"), used)) static const uint8_t k_input[] = {0x4C,0x8B,0x4E,0x18,0x66,0x89,0x4D,0x50,0x4D,0x85,0xC9,0x75,0x04,0x4C,0x8B,0x4E,0x10,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_press[] = {0x4A,0x8D,0x04,0x21,0x48,0x85,0x9C,0xC7,0xA8,0x04,0,0,0xE9,0,0,0,0,0x48,0x85,0x9C,0xCF,0x48,0x05,0,0,0xE9,0,0,0,0};
__attribute__((section(".text"), used)) static const uint8_t k_held[] = {0x4A,0x8D,0x04,0x21,0x48,0x85,0x9C,0xC7,0xC8,0x04,0,0,0xEB,0x08,0x48,0x85,0x9C,0xCF,0xC8,0x04,0,0,0x0F,0x94,0xC0,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_front[] = {0x48,0x8B,0x81,0xA0,0,0,0,0x48,0x85,0xC0,0x75,0x04,0x48,0x8B,0x41,0x20,0xF3,0x0F,0x10,0x98,0xA4,0,0,0,0x33,0xFF,0xF3,0x0F,0x58,0x99,0x10,0x03,0,0,0xC3};
__attribute__((section(".text"), used)) static const uint8_t k_stick[] = {0x8B,0x41,0x18,0xF3,0x0F,0x11,0x49,0x18,0x89,0x81,0x1C,0,0,0,0xC3};
// The moves of the weapon in hand (common/weapon_hand.h): character +3A0, style +2470, F70 bytes each, +14F8 which weapon, +2C the style again; sets at ctrl +178, count +1F0, list +1E8, valid +38
__asm__(".text\n.byte 0x83,0xF8,0x0F,0x75,0x3D,0x49,0x8B,0x8A,0xA0,3,0,0,0x48,0x85,0xC9,0x74,0x1A,0x48,0x63,0x81,0x70,0x24,0,0,0x48,0x69,0xD0,0x70,0x0F,0,0,0x44,0x38,0x8C,0x0A,0xF8,0x14,0,0,0x41,0x0F,0x94,0xC1,0x49,0x8B,0xCA,0xE8\n.long 0\n"
        ".byte 0x48,0x8B,0x81,0xA0,3,0,0,0x48,0x85,0xC0,0x74,4,0x8B,0x40,0x2C,0xC3,0xC3\n"
        ".byte 0x4C,0x8B,0x14,0xD8,0x4D,0x85,0xD2,0x74,0x3A,0x45,0x8B,0x8A,0xF0,1,0,0,0x45,0x33,0xC0,0x45,0x85,0xC9,0x74,0x2B,0x4D,0x8B,0x92,0xE8,1,0,0,0x0F,0x1F,0,0x4B,0x8B,0x14,0xC2,0x48,0x85,0xD2,0x74,0x10,0x80,0x7A,0x38,0,0xC3\n"
        ".byte 0x48,0x8D,0x8E,0x78,1,0,0,0x8B,0xD0,0x44,0x8D,0x4B,0xFF,0x4C,0x8D,0x44,0x24,0x24,0xE8,0,0,0,0,0xC3\n");
// The game's pause counter and its online check: the code the mod finds them by (common/rvas_gen.h), pointing at the test's own variables.
extern "C" { __attribute__((used)) uint64_t t_manager, t_mode, t_scene; }
__asm__(".text\n.byte 0x48,0x8D,0x8F\n.long 0x100\n.byte 0xE8,0,0,0,0,0x48,0x8B,0x0D,0,0,0,0,0xE8,0,0,0,0,0x48,0x8B,0x0D,0,0,0,0,0x48,0x8B,0xD3,0xE8,0,0,0,0,0x8B,0x87,0x28,6,0,0,0x44,0x8B\n"
        ".byte 0x48,0x8B,0x15\n.long t_manager - . - 4\n.byte 0x33,0xC0,0x48,0x85,0xD2,0x74,0x06,0x8B,0x82,0xE0,6,0,0\n"
        ".byte 0x48,0x8B,0x05\n.long t_mode - . - 4\n.byte 0x48,0x85,0xC0,0x74,0x08,0x83,0x78,0x34,1,0x0F,0x94,0xC0,0xC3\n"
        ".byte 0x48,0x8B,0x0D\n.long t_scene - . - 4\n.byte 0x48,0x85,0xC9,0x0F,0x85,4,0,0,0,0x32,0xC0,0xC3,0xCC,0x8B,0x11,0x8D,0x42,1,0xB0,1,0xC3\n");  // is a scene on
// "Show me": the input object's update, byte for byte the game's and really run; the places in "what is down" and "where is the stick" are only bytes (the push into the
// history and the camera's angle are called by the mod), everything they stand for is TBits .. TStick below.
extern "C" { void t_update(uint64_t, float); void t_push(uint8_t*, const uint8_t*); float t_camera(); void TBits(uint64_t); }
__asm__(".text\n.p2align 4\n.globl t_update\nt_update: .byte 0x40,0x53,0x48,0x83,0xEC,0x30,0x48,0x8B,0x01,0x48,0x8B,0xD9,0x0F,0x29,0x74,0x24,0x20,0x0F,0x28,0xF1,0xFF,0x90,0x78,1,0,0\n"
        ".byte 0x48,0x8B,0x03,0x0F,0x28,0xCE,0x48,0x8B,0xCB,0xFF,0x90,0x80,1,0,0,0x0F,0x28,0x74,0x24,0x20,0x48,0x83,0xC4,0x30,0x5B,0xC3\n"
        ".p2align 4\n.globl t_bits\nt_bits: jmp TBits\n"
        ".byte 0x48,0x8D,0xBB,0xB0,9,0,0,0xF2,0x0F,0x10,0x4D,0xB0,0x48,0x8D,0x55,0xE0,0x48,0x8B,0xCF,0x0F,0x29,0x74,0x24,0x20\n"
        "call t_push\n.byte 0x48,0x8B,0x03,0x48,0x8B,0xCB,0xFF,0x90,0x10,1,0,0,0x48,0x8B,0x43,0x08,0xF6,0x00,0x02,0x0F,0x84,0,0,0,0\n"
        ".byte 0x48,0x8B,0xD0,0x48,0x89,0x83,0xB8,0x0F,0,0,0x48,0x8D,0x4C,0x24,0x20,0xE8,0,0,0,0,0x44,0x0F,0x28,0x4C,0x24,0x50\n"
        ".byte 0xFF,0x50,0x38,0x48,0x8B,0x03,0x40,0x8A,0xD6,0x48,0x8B,0xCB,0xFF,0x90,0x30,1,0,0,0x48,0x8B,0xCB,0xE8,0,0,0,0\n"
        ".byte 0x66,0x44,0x89,0x87,0xA2,9,0,0,0xE8,0,0,0,0\ncall t_camera\n.byte 0x0F,0x28,0xC8,0x48,0x8D,0x4D,0xC7,0xE8,0,0,0,0\n"
        ".byte 0x41,0x0F,0x2F,0xB5,0x48,2,0,0,0x73,0x1D,0x41,0x0F,0x2F,0x75,0x04,0x73,0x16,0x45,0x38,0xA5,0xB1,3,0,0\n");
extern "C" void t_bits();
__asm__(".text\n.byte 0x0F,0xB6,0xC2,0xF3,0x0F,0x10,0x44,0x81,0x60,0xC3,0xCC,0xCC,0x0F,0xB6,0xC2,0x8B,0x44,0x81,0x7C,0xC3,0x66,0x83,0xF8,0x9A,0x75,9,0x0F,0xBF,0x8A,2,1,0,0\n");  // a move's frame and the end of its window
__asm__(".text\n.byte 0x4A,0x8B,0x84,0xE7,0x90,2,0,0,0x4A,0x8B,0x8C,0xE7,0x60,2,0,0,0x48,0x89,0x45,0xCF,0x4A,0x89,0x8C,0xE7,0x90,2,0,0\n"  // the follow-up a move came from, and what one asks for
        ".byte 0x8A,0x43,0x16,0x0F,0xB7,0x4B,0x10,0xEB,0x15,0x41,0x3B,0xFC,0x75,9,0x8A,0x43,0x17,0x0F,0xB7,0x4B,0x12,0xEB,7,0x8A,0x43,0x18,0x0F,0xB7,0x4B,0x14\n");
// The ghost: the game's "look after a model's copies" and "make a copy of this model" begin with its own bytes and run; the rest are places the mod reads offsets from.
extern "C" { void t_pose(uint64_t, float); void TPose(uint64_t, float); uint8_t* t_row(uint64_t, int); extern uint64_t t_table; float TFrame(); void TSettle(uint64_t, float, char, char); __attribute__((used)) extern const float t_ten = 10; }
__asm__(".text\n.p2align 4\n.globl t_pose\nt_pose: .byte 0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x55,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x68,0xB8,0x48,0x81,0xEC,0x20,1,0,0\n"
        ".byte 0x0F,0x29,0x70,0xC8,0x0F,0x29,0x78,0xB8,0x44,0x0F,0x29,0x40,0xA8,0x44,0x0F,0x29,0x48,0x98,0x48,0x8B,0x05\n.long t_table - . - 4\n.byte 0x48,0x33,0xC4,0x48,0x89,0x45,0xD0,0x48,0x8B,0x79,0x60,0x44,0x0F,0x28,0xC9\n"
        "call TPose\n.byte 0x44,0x0F,0x28,0x4D,0xE0\n.byte 0x48,0x81,0xC4,0x20,1,0,0,0x41,0x5F,0x41,0x5E,0x41,0x5D,0x5F,0x5D,0xC3\n"
        ".byte 0xFF,0x90,0x88,0,0,0,0xFF,0x90,0x90,0,0,0,0xFF,0x90,0x98,0,0,0,0xF3,0x0F,0x58,0x47,0x14,0xF3,0x0F,0x11,0x47,0x14,0x48,0x83,0xC7,0x50\n"
        ".p2align 4\n.byte 0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,0x8A,0x44,0x24,0x50,0x48,0x8B,0xD9,0x48,0x8B,0x7C,0x24,0x58,0x88,0x41,0x25,0x48,0x8B,0xD7,0xF3,0x0F,0x11,0x49,0x18\n"
        ".byte 0xF3,0x0F,0x11,0x51,0x1C,0xF3,0x0F,0x11,0x59,0x20,0xC6,0x41,0x24,0x01,0x48,0x8B,0x5C,0x24,0x30,0x48,0x83,0xC4,0x20,0x5F,0xC3\n"
        ".byte 0x48,0x8B,0x83,0x60,0xA9,0,0,0xF3,0x0F,0x7F,0x45,0xE0,0x48,0x85,0xC0,0x74,0x09,0x83,0xBB,0x6C,0xA9,0,0,0,0x75,0x07,0x48,0x8D,0x83,0x20,0x0A,0,0,0x48,0x8B,0x4D,0xE8,0x48,0x8D,0xB8,0x40,0x9F,0,0\n"
        ".byte 0xF6,0x86,0x0C,6,0,0,0x10,0x74,0xBD,0xC6,0x81,0xF1,0,0,0,1,0x49,0x8B,0xCE,0x49,0x8B,0x9F,0xE0,0x0E,0,0,0xF3,0x44,0x0F,0x10,0x0D,0,0,0,0,0x48,0x8B,0x1B,0x49,0x3B,0x9F,0xE0,0x0E,0,0\n"
        ".byte 0x48,0x8B,0x0D\n.long t_table - . - 4\n.byte 0x0F,0x10,0x85,0x80,0,0,0,0x0F,0xBE,0x56,0x1D,0x0F,0x10,0x8D,0x90,0,0,0,0x0F,0x29,0x44,0x24,0x30,0x0F,0x29,0x4C,0x24,0x40,0x48,0x8B,0x89,0x10,4,0,0\ncall t_row\n"
        ".byte 0x48,0x8B,0x5D,0x10,0x48,0x8B,0xBB,0x60,1,0,0,0x48,0x85,0xFF,0x0F,0x84,0,0,0,0,0x83,0xBD,0x48,0x83,0xBB,0x68,1,0,0,0,0x0F,0x85,0,0,0,0,0xF6,0x87,0x94,0,0,0,2,0x0F,0x85,0,0,0,0\n"
        "call TFrame\n.byte 0xF3,0x0F,0x59,0x05\n.long t_ten - . - 4\n.byte 0x41,0xB1,1,0x48,0x8B,0x8E,0x60,1,0,0,0x45,0x8A,0xC1,0x0F,0x28,0xC8\ncall TSettle\n"
        ".byte 0x45,0x84,0xF6,0x74,9,0x80,0xBB,0xF8,2,0,0,0,0x75,0x45,0x48,0x8B,0x03,0x48,0x85,0xC0,0x74,0x3D,0x48,0x8B,0x50,0x20\n");
// A body of its own: "fill in a request" and "queue it" begin with the game's bytes and run; the switches are only bytes (no damage +EB4, no hit +EB5, no push +124, no lock-on +B3BC).
extern "C" { void TInitReq(uint8_t*); uint32_t TAskReq(const uint8_t*); __attribute__((used)) uint64_t t_queue = 1; __attribute__((used)) extern const float t_zero[4] = {}; }
__asm__(".text\n.p2align 4\nt_initreq: .byte 0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20,0x33,0xF6,0x48,0x8B,0xD9,0x48,0x89,0x31\ncall t_origin\n.byte 0x0F,0x28,0x00\n"
        "movq %rbx, %rcx\ncall TInitReq\nmovq 0x30(%rsp), %rbx\nmovq 0x38(%rsp), %rsi\naddq $0x20, %rsp\npopq %rdi\nret\n.p2align 4\nt_origin: leaq t_zero(%rip), %rax\nret\n"
        ".p2align 4\nt_askreq: .byte 0x48,0x83,0xEC,0x28,0x4C,0x8B,0xC1,0x48,0x8B,0x0D\n.long t_queue - . - 4\n.byte 0x48,0x85,0xC9,0x74,0x15,0x48,0x81,0xC1,0xC0,0x0B,0,0,0x48,0x8D,0x54,0x24,0x38\ncall t_queueit\naddq $0x28, %rsp\nret\n"
        ".p2align 4\nt_queueit: subq $0x28, %rsp\nmovq %r8, %rcx\ncall TAskReq\naddq $0x28, %rsp\nret\n"
        ".byte 0xCC,0x48,0x8B,0x41,8,0x88,0x90,0xB3,0x0E,0,0,0xC3,0xCC,0x88,0x91,0xB3,0x0E,0,0,0xC3,0xCC,0x48,0x8B,0x41,8,0x88,0x90,0xB4,0x0E,0,0,0xC3,0xCC,0x88,0x91,0xB4,0x0E,0,0,0xC3,0xCC,0x48,0x8B,0x41,8,0x88,0x90,0xB5,0x0E,0,0,0xC3,0xCC,0x88,0x91,0xB5,0x0E,0,0,0xC3\n"
        ".byte 0xCC,0x4C,0x8B,0x82,0xC0,3,0,0,0x4D,0x85,0xC0,0x74,0x0A,0x8A,0x41,8,0x41,0x88,0x80,0x24,1,0,0,0xC3\n"
        ".byte 0xC2,0,0,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0x0F,0xB6,0x41,8,0x88,0x82,0x60,8,0,0,0xC3,0xCC,0xCC,0xCC,0xCC,0xCC,0x0F,0xB6,0x41,8,0x88,0x82,0xD0,0xAB,0,0,0xC3,0xCC,0xCC,0xCC,0xCC,0xCC\n"
        ".byte 0x0F,0xB6,0x41,8,0x88,0x82,0xC2,0xAD,0,0,0xC3,0xCC,0xCC,0xCC,0xCC,0xCC,0x0F,0xB6,0x41,8,0x88,0x82,0xBC,0xB3,0,0,0xC3\n");
static LONG g_mgr[0x60]; static int32_t g_modeObj[0x20];
static LONG& Stops() { return g_mgr[(0x100 + 8 + 12) / 4]; }  // > 0 = the game stands still

// ---- the player: a controller, its current action, the sword's move table with the real labels' ids; stance numbers 2 / 1 / 0 = low / mid / high here
enum { kRows = 40 };
static uint8_t g_ctrl[0x1000]; alignas(16) static uint8_t g_in0[0x1100]; static uint8_t g_body[0x200], g_action[0x40], g_tab[(kRows + 4) * AO_ROW];
static uint8_t* TRow(int i) { return g_tab + (size_t)i * AO_ROW; }
static int g_used;
static void MakeTable() {
    memset(g_tab, 0x55, sizeof g_tab);
    for (int i = 2; i < 2 + kRows; ++i) {
        for (int k = 0; k < AO_SIG_N; ++k) TRow(i)[k_ao_sig[k].off] = k_ao_sig[k].v;
        *(uint16_t*)(TRow(i) + AO_ROW_ANIM) = (uint16_t)i;
        *(uint16_t*)(TRow(i) + 0x0C) = 1; TRow(i)[CT_ROW_STANCE] = 3;
    }
    *(uint16_t*)(TRow(3) + AO_ROW_ANIM) = AO_ANIM_SAMURAI;
    *(uint32_t*)(TRow(3) + AO_ROW_WEAPON) = 0x987020A5;
    g_used = 4;
    for (int st = 0; st < 3; ++st)
        for (int i = 0, n = 0; i < k_ao_weapons[1].n && n < 7; ++i)
            if (CtLabelStance(k_ao_weapons[1].lab[i].name) == st) { *(uint16_t*)(TRow(g_used) + 0x0C) = k_ao_weapons[1].lab[i].id; TRow(g_used++)[CT_ROW_STANCE] = (uint8_t)(2 - st); ++n; }
    *(uint8_t**)(g_ctrl + 0xE8) = g_action;
    *(int32_t*)(g_ctrl + 0x85C) = 1;
    *(uint8_t**)(g_ctrl + 0x10) = g_in0; *(uint8_t**)(g_ctrl + 0x20) = g_body;  // the first choices are empty
    *(float*)(g_in0 + 0x18) = 6.2831853f;
    static uint64_t comp[2] = {(uint64_t)g_actor, (uint64_t)g_ctrl};
    static uint8_t none[0x40]; *(uint8_t**)(g_actor + 0x870) = none;  // what k_stance looks at before it sets the stance
    *(uint64_t*)(g_actor + 0x3B0) = (uint64_t)comp; *(uint64_t*)(g_actor + 0x3A0) = (uint64_t)g_status;
    *(float*)(g_status + 0xAC) = *(float*)(g_status + 0xB0) = 100; *(uint64_t*)(g_status + 0x50) = *(uint64_t*)(g_status + 0x58) = 1000;
    static uint8_t set[0x200], move[0x40]; static void* list[2] = {nullptr, move};  // the first weapon of the Samurai style: the sword
    move[0x38] = 1; *(uint8_t**)(move + 0x20) = TRow(5); *(void***)(set + 0x1E8) = list; *(uint32_t*)(set + 0x1F0) = 2;
    *(uint8_t**)(g_ctrl + 0x178 + 15 * 8) = set; g_status[0x14F8] = 1;
    g_items[0] = {0x1111, 0x1111, 8}; g_items[1] = {0x2222, 0x2222, 3}; g_items[2] = {0x3333, 0x3333, 1};
}

// ---- stand-in tools
alignas(4096) static FmSlot g_slots[N3FR_SLOTS + 1];  // pages of its own: FirstFrame makes reading the player slow
static double g_gms = 1000; static uint32_t g_frame; static uint32_t g_need; static int g_feeds;
static N3FrFeedFn g_fn; static void* g_fnCtx; static volatile long* g_gate;
static SRWLOCK g_frLock = SRWLOCK_INIT;  // the Frames tool holds its lock over a feed and takes it to remove one
static uint32_t FrCaps() { return N3FR_CAP_PROBE; }
static uint32_t FrNeed(const char* who, uint32_t f) { CHECK(!strcmp(who, "ComboTrials")); g_need = f; return FrCaps(); }
static int FrAdd(int, N3FrFeedFn fn, void* c, volatile long* gate, const char*) { AcquireSRWLockExclusive(&g_frLock); g_fn = fn; g_fnCtx = c; g_gate = gate; ++g_feeds; ReleaseSRWLockExclusive(&g_frLock); return 7; }
static void FrDel(int h) { AcquireSRWLockExclusive(&g_frLock); CHECK(h == 7); g_fn = nullptr; --g_feeds; ReleaseSRWLockExclusive(&g_frLock); }
static N3FramesApi g_frames = {};
static int g_paints, g_live = 1, g_accept = 1; static bool g_layer; static std::string g_toast; static int g_lh, g_lx; static float g_see = 1.f;
static int OvSet(int id, int x, int, int w, int h, int W, int H, const void* px, int stride, float a) {
    CHECK(id == N3OV_LAYER_TRIALS && W == 1920 && H == 1080 && stride == w * 4 && a > 0.f && a <= 1.f);
    g_see = a;
    if (!g_accept) return 0;
    g_layer = true; g_lh = h; g_lx = x; g_paints += px != nullptr;
    return 1;
}
static void OvHide(int id) { CHECK(id == N3OV_LAYER_TRIALS); g_layer = false; }
static int OvLive() { return g_live; }
static int OvToast(const char* t, uint32_t, int) { g_toast = t; return 1; }
static N3OverlayApi g_overlay = {};
static int g_panel[6];  // the Input Display
static int OvPanel(int i, int r[6]) { if (i > N3OV_PANEL_PAD) return -1; if (i != N3OV_PANEL_INPUTS || !g_panel[2]) return i == N3OV_LAYER_TRIALS; memcpy(r, g_panel, sizeof g_panel); return 1; }
static int g_hide, g_menuOpen;
static int MsHide() { return g_hide; }
static int MsOpen() { return g_menuOpen; }
static int MsStyle() { return 1; }
static N3MenuStateApi g_mstate = {};
static uint32_t g_gsOn;
static int32_t GsGet(N3GameState* s) { s->known = 0xFF; s->on = g_gsOn; return 1; }
static N3GameStateApi g_gstate = {};
extern uint16_t g_padNow;
static int32_t InPad(uint32_t, N3InputPads* o) { o->connected = 1; o->pad[0].buttons = g_padNow; return 1; }
static int32_t InBind(const char* mod, const char* s, const char* k) { CHECK(!strcmp(mod, "ComboTrials") && !strcmp(s, "ComboTrials") && !strcmp(k, "HotKey")); return 5; }
static volatile long g_polls, g_block, g_blocked;  // g_block: the mod's thread waits here, with no lock held
static uint32_t InPressed(int32_t) { InterlockedIncrement(&g_polls); while (g_block) { g_blocked = 1; Sleep(1); } g_blocked = 0; static bool was; static uint32_t n; const bool d = g_key && g_front; if (d && !was) ++n; was = d; return n; }
static uint32_t InState(int32_t) { return (uint32_t)'K' << 8; }
static const N3InputApi g_input = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION), InPad, InBind, InPressed, InState};

// ---- stand-in Core
static volatile long g_flag = 1;
static bool g_has[5] = {true, true, true, true, false}; static int g_refs[5];
// the refill service of the Trips tool (trips_abi.h version 15): what the mod asks it for
static int g_tryBegin, g_tryAgain, g_tryEnd, g_tryCan = 1;
static bool Mine15(const char* o) { return o && !strcmp(o, "ComboTrials"); }
static int TrBegin(const char* o) { CHECK(Mine15(o)); ++g_tryBegin; return g_tryCan; }
static int TrAgain(const char* o) { CHECK(Mine15(o)); ++g_tryAgain; if (g_tryCan == 1) { *(float*)(g_status + 0xAC) = 100; *(uint64_t*)(g_status + 0x58) = 1000; } return g_tryCan; }
static void TrEnd(const char* o) { CHECK(Mine15(o)); ++g_tryEnd; }
// version 17: his save. 1 = held, 0 = it cannot be protected
static int g_saveCan = 1; static volatile LONG g_saveOn, g_saveOff;
static int TrSaves(const char* o, int on) { CHECK(Mine15(o)); InterlockedIncrement(on ? &g_saveOn : &g_saveOff); return on ? g_saveCan : 0; }
static int TrWhy(char* w, int n) { snprintf(w, (size_t)n, "your save backups cannot be protected on this game version"); return 1; }
static N3TripsApi g_tripsSvc = {};
static const char* const kSvc[5] = {N3_FRAMES_SVC, N3_OVERLAY_SVC, N3_MENUSTATE_SVC, N3_GAMESTATE_SVC, N3_TRIPS_SVC};
static const void* const kTab[5] = {&g_frames, &g_overlay, &g_mstate, &g_gstate, &g_tripsSvc};
static const void* CGet(const char* n, uint32_t, uint32_t* size) {
    if (!strcmp(n, N3_INPUT_SVC)) { if (size) *size = sizeof g_input; return &g_input; }
    if (!strcmp(n, N3_CODES_SVC)) { if (!g_has[1]) return nullptr; if (size) *size = sizeof codesvc::kCodes; return &codesvc::kCodes; }  // the Menu tool's, as "overlay"
    for (int i = 0; i < 5; ++i) if (g_has[i] && !strcmp(n, kSvc[i])) { if (size) *size = ((const N3SvcHeader*)kTab[i])->size; return kTab[i]; }
    return nullptr;
}
static int CRef(const char* n, int d) { for (int i = 0; i < 5; ++i) if (!strcmp(n, kSvc[i])) return g_refs[i] += d; CHECK(!"unknown service"); return 0; }
static int CAcq(const char* n, const char*) { return CRef(n, 1); }
static int CPub(const char* n, uint32_t, const void*, uint32_t, const char*) { CHECK(!strcmp(n, "page.ComboTrials")); return 1; }
static int CRel(const char* n, const char*) { return CRef(n, -1); }
static volatile long* CFlag(const char*) { return &g_flag; }
static int64_t CCtx(const char*, int64_t def) { return def; }
static Nioh3CoreApi g_api = {};
static const Nioh3CoreApi* TestCore(uint32_t) { return &g_api; }
static FARPROC WINAPI TestProc(HMODULE h, const char* n) { return h == (HMODULE)2 ? !strcmp(n, "Nioh3Core_GetApi") ? (FARPROC)(void*)TestCore : nullptr : ::GetProcAddress(h, n); }

static void (*g_tick)(void*); static volatile long* g_tickGate; static void (*g_tick2)(void*); static volatile long* g_tick2Gate;  // the second one: the double's (ct_double.h)
static int CTick(int, void (*fn)(void*), void*, volatile long* gate, const char* who) { CHECK(gate && !strcmp(who, "ComboTrials")); if (g_tick) { CHECK(!g_tick2 && fn == CdTick); g_tick2 = fn; g_tick2Gate = gate; return 4; } g_tick = fn; g_tickGate = gate; return 3; }
static float* Pos() { return (float*)(g_actor + 0x110); }
static float& Ki() { return *(float*)(g_status + 0xAC); }
static uint64_t& Hp() { return *(uint64_t*)(g_status + 0x58); }

// ---- one game frame / one move
uint16_t g_padNow;
#define g_pad g_padNow
static float g_camera = .7f; static uint64_t g_real[4]; static uint32_t g_realX = 127, g_realY = 127; static bool g_keeps; static int g_updates; static uint64_t g_seen[4];
extern "C" __attribute__((used)) void t_push(uint8_t* r, const uint8_t* s) {  // as 4F0ECC: the same buttons are one entry that gets older
    GAME_ALIGNED(s, 16); GAME_ALIGNED(r, 16);  // the game copies from one to the other with movaps: this crashed in the real game
    uint32_t& at = *(uint32_t*)(r + 0x600); uint8_t* e = r + at * 0x60;
    if (*(int*)(e + 0x58) == 0xFFFF || memcmp(e, s, 32)) { at = (at + 1) & 15; *(int*)(r + ((at + 1) & 15) * 0x60 + 0x58) = 0xFFFF; e = r + at * 0x60; memcpy(e, s, 0x58); *(int*)(e + 0x58) = 0; }
    ++*(int*)(e + 0x58);
}
extern "C" __attribute__((used)) float t_camera() { return g_camera; }
static uint64_t g_padWas[4];  // the pad itself: what was down when it was read last
static uint64_t Vt(uint64_t o, int off) { return *(uint64_t*)(*(uint64_t*)o + (uint32_t)off); }
extern "C" __attribute__((used)) void TBits(uint64_t o) {  // as 321208
    alignas(16) uint8_t s[0x60] = {};
    for (int i = 0; i < 4; ++i) { ((uint64_t*)s)[i] = g_real[i]; ((uint64_t*)s)[4 + i] = g_real[i] & ~g_padWas[i]; g_padWas[i] = g_real[i]; }
    uint32_t* st = (uint32_t*)(s + 0x40); st[0] = st[1] = 127; st[2] = g_realX; st[3] = g_realY;
    uint8_t* ring = (uint8_t*)(o + 0x9B0);
    t_push(ring, s);
    ((void (*)(uint64_t))Vt(o, 0x110))(o);
    if (g_keeps) for (int i = 0, age = 0; i < 16; ++i) {  // he cannot act now: the last press of the last 6 frames
        uint8_t* e = ring + ((*(uint32_t*)(ring + 0x600) - (uint32_t)i) & 15) * 0x60;
        if ((age += *(int*)(e + 0x58)) > 6) break;
        if (*(uint64_t*)(e + 0x20)) { *(uint64_t*)(o + 0xFB8) = (uint64_t)e; memcpy(s, e, 64); break; }
    }
    ((void (*)(uint64_t, const void*))Vt(o, 0x38))(o, s);
}
static void THist(uint64_t o) { *(uint64_t*)(o + 0xFB8) = 0; }
static void TSet(uint64_t o, const void* s) {
    GAME_ALIGNED(s, 16);
    memcpy(g_seen, s, 32);
    for (int i = 0; i < 4; ++i) { const uint64_t now = ((const uint64_t*)s)[i], was = ((uint64_t*)(o + 0x4C8))[i]; ((uint64_t*)(o + 0x4A8))[i] = now & ~was; ((uint64_t*)(o + 0x4C8))[i] = now; }
}
static void TStick(uint64_t o, float) {  // as 321D9C: turned by the camera, atan2(x, y)
    const uint32_t* e = (const uint32_t*)*(uint64_t*)(o + 0xFB8); double x = g_realX, y = g_realY; GAME_ALIGNED(e, 16);
    if (e) { x = e[18]; y = e[19]; }
    x -= 127; y -= 127;
    *(float*)(o + 0x18) = x * x + y * y < 900 ? 6.2831853f : (float)CtWrap(atan2(x, y) + g_camera);
    ++g_updates;
}
static uint64_t g_vt[90];
static void TNothing(uint64_t) {}
static void MakeInput() {
    for (uint64_t& v : g_vt) v = (uint64_t)TNothing;
    g_vt[89] = 0; g_vt[1 + 3] = (uint64_t)t_update; g_vt[1 + 7] = (uint64_t)TSet; g_vt[1 + 0x110 / 8] = (uint64_t)THist; g_vt[1 + 0x178 / 8] = (uint64_t)t_bits; g_vt[1 + 0x180 / 8] = (uint64_t)TStick;
    *(uint64_t*)g_in0 = (uint64_t)&g_vt[1];
    for (int i = 0; i < 16; ++i) *(int*)(g_in0 + 0x9B0 + i * 0x60 + 0x58) = 0xFFFF;
}
static void PadRead() {  // the made-up game's own key settings: X or the left mouse button = 0 (and 9, picking up), Y = 1, RB or Shift = 0x40, A = 4
    uint64_t now[4] = {};
    if (g_pad & 0x4000 || g_vk[1]) now[0] |= 1ull << 0 | 1ull << 9;
    if (g_pad & 0x8000) now[0] |= 1ull << 1;
    if (g_pad & 0x1000) now[0] |= 1ull << 4;
    if (g_pad & 0x200 || g_vk[0xA0]) now[1] |= 1;
    memcpy(g_real, now, 32);
}
static void GameInput() {
    PadRead();
    ((void (*)(uint64_t, float))Vt((uint64_t)g_in0, 0x18))((uint64_t)g_in0, 1.f);
}
static void Models(float dt);
static void GameSummons(); static void DoubleModels(float dt);
static bool g_tickOff;    // Core's tick does not come
static bool g_stillAsks;  // true = as in the real game: nobody asks for the buttons while time stands still
static void Tick(double ms = 16.7) {
    AcquireSRWLockExclusive(&g_frLock);
    if (Stops() > 0) ms = 0;
    if (!g_stillAsks || Stops() <= 0) GameInput(); else { PadRead(); memcpy(g_padWas, g_real, 32); }  // the pad is read on
    g_gms += ms; ++g_frame; if (g_fn && *g_gate) g_fn(g_fnCtx, ms);
    ReleaseSRWLockExclusive(&g_frLock);
    Models((float)ms); DoubleModels((float)ms);
    if (g_tick && *g_tickGate && !g_tickOff) g_tick(nullptr);
    GameSummons();
    if (g_tick2 && *g_tick2Gate) g_tick2(nullptr);
}
static void TestIdle() { FmSlot& p = g_slots[N3FR_PLAYER]; FpRunStart(&p.run, 0x6224, g_gms, g_frame); *(uint32_t*)g_action = 0x6224; *(uint8_t**)(g_action + 0x20) = TRow(2); *(uint16_t*)(TRow(2) + 0x0C) = 0x6224; *(uint32_t*)(TRow(2) + 0xDC) = 0xFFFFFFFFu; }
static void Begin(uint32_t act, uint32_t word = 0xFFFFFFFFu) {
    FmSlot& p = g_slots[N3FR_PLAYER];
    int row = 2;
    for (int i = 4; i < g_used; ++i) if (*(uint16_t*)(TRow(i) + 0x0C) == act) row = i;
    p.valid = 1; p.ctrl = (uint64_t)g_ctrl;
    FpRunStart(&p.run, act, g_gms, g_frame);
    *(uint32_t*)g_action = act;
    *(uint8_t**)(g_action + 0x20) = TRow(row);
    *(uint32_t*)(TRow(row) + 0xDC) = word;
    *(uint16_t*)(TRow(row) + 0x0C) = (uint16_t)act;
    Tick();
}
static void Push(uint16_t b, uint32_t act, uint32_t word = 0xFFFFFFFFu, double wait = 300) { g_pad = 0; Tick(wait); g_pad = b; Tick(); Begin(act, word); }
static CtTrial Now() { AcquireSRWLockShared(&g_lock); const CtTrial t = g_rec.t; ReleaseSRWLockShared(&g_lock); return t; }
static void SetIni(const char* key, const char* v) { Sleep(20); WritePrivateProfileStringA("ComboTrials", key, v, g_set.ini); }
static int Row() { return (int)GetPrivateProfileIntA("ComboTrials", "Record", -1, g_set.ini); }
static bool Off() { return !g_feeds && !g_need && !g_refs[0] && !g_refs[1] && !g_refs[2] && !g_refs[3] && !g_layer && !g.pic.wnd && !g.pic.px && !g.tone.open && g.mode == kIdle && !g.saved && Stops() == 0 && !g_bk.on; }
static bool Ready() { return Within(3000, [] { return g_offsOk && (g.mode == kRec || g.mode == kPlay) && g_gate && *g_gate; }); }
static void Polled() { const long n = g_polls; Within(3000, [&] { return g_polls >= n + 2; }); }
static void Press() { g_key = true; Polled(); g_key = false; Polled(); }
static std::string P(const std::string& f) { return std::string(g_set.dir) + "\\" + f; }
static std::string File(const std::string& n) {
    FILE* f = fopen(P(n).c_str(), "rb"); if (!f) return "";
    static char b[CT_FILE_MAX]; const size_t k = fread(b, 1, sizeof b, f); fclose(f);
    return std::string(b, k);
}
static std::string File(int n) { return File("Sword " + std::to_string(n) + ".txt"); }
static void NoFiles() {  // whatever an earlier run left there, too
    char p[MAX_PATH + 280]; WIN32_FIND_DATAA d; snprintf(p, sizeof p, "%s\\*", g_set.dir); HANDLE h = FindFirstFileA(p, &d);
    if (h != INVALID_HANDLE_VALUE) { do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { snprintf(p, sizeof p, "%s\\%s", g_set.dir, d.cFileName); DeleteFileA(p); } while (FindNextFileA(h, &d)); FindClose(h); }
    RemoveDirectoryA(g_set.dir);
}
static void Combo() {
    g_pad = 0x4000; Tick(); g_pad = 0;             // X was down when it began: no press
    Begin(0x6224);                                 // standing
    CHECK(Now().n == 0 && g_weapon == 1);
    Push(0x4000, 0x61CC);
    Push(0x4000, 0x630E, 0x0EC1);
    Push(0x1200, 0x61B0); Begin(0x63AC, 0x4A8E);   // RB + A: a Ki Pulse that turns into Frost Moon
    g_pad = 0; Tick();
}
static void Good(const std::string& s, int steps) {
    static CtTrial t; CtErr e = {};
    CHECK(CtParse(s.data(), s.size(), &t, &e)); CHECK(t.n == steps && t.weapon == 1);
    CHECK(t.s[0].press.nin == 1 && t.s[0].press.in[0] == 0 && t.s[0].press.word == CTW_LIGHT && t.s[1].press.word == CTW_LIGHT && !strcmp(t.s[0].name, "Mid Quick 1") && t.s[0].stance == CT_ST_MID && t.s[0].act == 0x61CC && t.s[0].hold > 0);
    CHECK(s.find(":\\") == s.npos && s.find("Users") == s.npos);  // no path, no name of a player
}

static void Normal() {
    CHECK(Within(2000, [] { return g_polls > 2; }) && Off() && Row() == 0);  // nothing runs until it is asked for; a left-over Record = 1 is taken back
    Press(); CHECK(Within(3000, [] { return g_gate && *g_gate; }) && g_offsOk);  // the first recording after the start: the inputs are known before it begins
    CHECK(Ready() && Row() == 1 && g_need == N3FR_NEED_PLAYER && g_feeds == 1 && g_refs[0] == 1);
    Combo();
    CHECK(Now().n == 3 && g_stOk && g_stMap[0] == CT_ST_HIGH && g_stMap[1] == CT_ST_MID && g_stMap[2] == CT_ST_LOW);
    CHECK(Within(2000, [] { Tick(0); return g_layer && g_paints > 0 && !strcmp(g.view.head, "Recording - Sword") && g.view.n == 3; }) && g.style == 1 && !g.pic.wnd);
    g_hide = 1; CHECK(Within(1000, [] { return !g_layer; })); g_hide = 0; CHECK(Within(1000, [] { return g_layer; }));
    g_live = 0; CHECK(Within(1000, [] { return g.pic.wnd && g.pic.wndUp && !g_layer; })); g_live = 1; CHECK(Within(1000, [] { return g_layer && !g.pic.wndUp; }));
    Press(); CHECK(Within(1000, [] { return g.saved; }) && !g_feeds && !g_need && !g_refs[0] && Row() == 0);
    Good(File(1), 3);
    CHECK(Within(1000, [] { return g_layer; }) && !strcmp(g.view.head, "Saved: Sword trial 1, 3 steps"));
    // a second one, from the menu: buttons in the menu do not count, rest saves it, the first file stays
    const std::string first = File(1);
    g_menuOpen = 1; SetIni("Record", "1"); CHECK(Ready() && Within(500, [] { return g_menu; }));
    Push(0x4000, 0x61CC); g_menuOpen = 0; CHECK(Within(500, [] { return !g_menu; }));
    const int before = Now().n; CHECK(before <= 1);  // the move came, but without a button
    SetIni("Record", "0"); CHECK(Within(1500, [] { return g.mode == kIdle; }));
    Press(); CHECK(Ready()); Combo(); for (int i = 0; i < 300; ++i) Tick(); CHECK(Within(1000, [] { return g.saved; }) && Row() == 0);
    CHECK(File(1) == first); Good(File(before ? 3 : 2), 3);
    // keys and mouse
    Press(); CHECK(Ready()); Tick(); Begin(0x6224);
    Tick(300); g_vk[1] = 1; g_vk['W'] = 1; Tick(); Begin(0x61CC); g_vk[1] = 0; Tick(200);
    g_vk[0xA0] = 1; Tick(300); g_vk[1] = 1; Tick(); Begin(0x630E, 0x0EC1); memset(g_vk, 0, sizeof g_vk); Tick();
    { const CtTrial t = Now(); CHECK(t.n == 2 && t.s[0].press.in[0] == 0 && t.s[1].press.in[0] == 0 && t.s[1].press.nheld == 1 && t.s[1].press.held[0] == 0x40);
      CHECK(g_dev == 1 && CtShow(&g_map[1], &t.s[1].press).code == (CT_KEY | 1) && CtShow(&g_map[1], &t.s[1].press).held[0] == (CT_KEY | 0xA0) && CtShow(&g_map[0], &t.s[0].press).code == CTB_X); }  // the same inputs, the buttons of whoever plays
    // what ends it: a load saves what there is; the mod turned off drops it
    g_gsOn = N3GS_LOADING; CHECK(Within(1000, [] { return g.mode == kIdle; }) && Within(1000, Off)); g_gsOn = 0;
    Press(); CHECK(Ready()); CHECK(Within(1000, [] { Tick(0); return g_fedAt != 0; })); for (int i = 0; i < 1900; ++i) Tick(); CHECK(Within(1000, Off) && g_toast == "Combo Trials: nothing recorded");
    Press(); CHECK(Ready()); Combo(); g_slots[N3FR_PLAYER].valid = 0; Tick(); CHECK(Within(1000, [] { return g.saved; })); g_slots[N3FR_PLAYER].valid = 1;
    g_menuOpen = 1; Press(); CHECK(g.mode == kIdle); g_menuOpen = 0;       // typed in the menu
    const HWND w = g_front; g_front = nullptr; Press(); CHECK(g.mode == kIdle); g_front = w;
    CHECK(Within(7000, Off));                                    // the saved trial goes away by itself
    Press(); CHECK(Ready()); Combo();
    g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(1000, [] { return Off() && !g_running; }) && Row() == 0);
    g_flag = 1; Nioh3Mod_SetEnabled(1); Polled(); CHECK(g_running && Off());
    g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(1000, [] { return !g_running; }));
}

static size_t g_logFrom;
static bool Said(const char* text) {  // in this process' part of the log. A thread of its own writes the file: on a busy PC a line was there only 3.5 s later, so wait for it
    char p[MAX_PATH]; GetModuleFileNameA(nullptr, p, sizeof p); snprintf(strrchr(p, (char)92), 30, "\\Nioh3ComboTrials.log");
    FILE* f = _fsopen(p, "rb", _SH_DENYNO); if (!f) return false;
    std::string s; char b[4096]; for (size_t n; (n = fread(b, 1, sizeof b, f)) != 0;) s.append(b, n); fclose(f);
    return s.find(text, g_logFrom) != s.npos;
}
// ---- playing "Sword 1.txt" (made here, so that the times are known)
static void Order(int what, const char* file = "", const char* title = "") { CtpOrder(what, file, title); }
static int Phase() { AcquireSRWLockShared(&g_lock); const int p = g_play.phase; ReleaseSRWLockShared(&g_lock); return p; }
static bool Frozen() { return Stops() == 1; }
static bool Runs() { for (int i = 0; i < 40; ++i) { Tick(); if (Stops() || g_ctFz.held) return false; if (i % 8 == 7) Sleep(20); } return !CtBkMuted(); }  // "Full": the game never stands still, and soon his buttons count again
static bool Look() { AcquireSRWLockExclusive(&g_lock); g_play.phase = CTP_FAIL; ++g_play.tries; ReleaseSRWLockExclusive(&g_lock); SetEvent(g_wake); return Within(1000, Frozen); }  // the look at a mistake, as "One by one" has it
static bool Again() { return Within(4000, [] { Tick(); Sleep(5); return Phase() == CTP_READY && !Stops() && !g_bk.mute && !g_bk.want; }); }  // the game's frames go on
static void PlayIt() { Order(CTO_PLAY, "Sword 1.txt"); CHECK(Within(2000, [] { return g.mode == kPlay; }) && Ready()); g_pad = 0; Tick(); Tick(); Begin(0x6224); }
static void TooEarly() { Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN); Push(0x8000, 0x624D, 0xFFFFFFFFu, 100); CHECK((Phase() == CTP_FAIL || g_play.told) && g_play.verdict == CTV_EARLY); }  // without the freeze the reset may be done already
static void Stand() { for (int i = 0; i < 30; ++i) Tick(); }
static void BackToStart() {
    float* const p = Pos();
    p[0] = 100; p[1] = 50; p[2] = 200; g_yaw = 90; *(uint8_t*)(g_ctrl + 0x85C) = 1;
    PlayIt(); Stand(); CHECK(g_bk.gate && g_bk.floor.ok && !g_bk.menuUp);
    int n = g_puts;
    // the first move from here; he turns, moves, changes the stance, uses two things, is hit and tired; then the mistake
    Push(0x4000, 0x61CC); CHECK(g_bk.home.have && g_bk.home.floor && g_bk.home.stance == 1);
    p[0] = 600; p[1] = 90; p[2] = 700; g_yaw = -20; *(int32_t*)(g_ctrl + 0x85C) = 2; Ki() = 12; Hp() = 700; g_items[0].n = 7; Sleep(120); Tick(); g_items[0].n = 6; g_items[1].n = 2; Sleep(120); Tick();
    Push(0x8000, 0x624D, 0xFFFFFFFFu, 100); CHECK(!Stops() && g_puts == n + 2 && p[0] == 100 && Phase() == CTP_READY);  // back in the very frame of the mistake, and once more as the move of that button comes
    CHECK(Runs() && g_puts == n + 2 && p[0] == 100);  // and the game goes on
    CHECK(Again() && g_puts == n + 2 && g_cams == g_puts && p[0] == 100 && p[1] == 50 && p[2] == 200 && g_yaw == 90 && *(int32_t*)(g_ctrl + 0x85C) == 1);
    CHECK(Ki() == 100 && Hp() == 1000 && g_play.step == 0 && g_play.told == 2);
    g_bk.again = 2; Tick(50); p[0] = 130; Begin(0x624D); Tick(); CHECK(g_puts == n + 2 && p[0] == 130);  // twice at most
    Push(0x8000, 0x624D, 0xFFFFFFFFu, 100); Tick(); CHECK(g_puts == n + 2); p[0] = 100;
    // sold in a menu: not given back. Right to the end: he stays where he is, and has everything again
    Stand(); g_gsOn = N3GS_MENU; Within(200, [] { return g_bk.menuUp != 0; }); g_items[0].n = 5; Sleep(120); Tick(); g_gsOn = 0; Within(200, [] { return !g_bk.menuUp; }); Sleep(120); Tick();
    Push(0x4000, 0x61CC); g_items[1].n = 1; p[0] = 300; Ki() = 5; Sleep(120); Tick(); Push(0x8000, 0x63AC, 0x4A8E, 870); Tick();
    CHECK(Phase() == CTP_DONE && g_puts == n + 2 && p[0] == 300 && Ki() == 100);
    // where he may not be put back: too far, dead, riding, a scene; the trial starts over all the same
    for (int k = 0; k < 4; ++k) {
        p[0] = 100; p[1] = 50; for (int i = 0; i < 180; ++i) Tick();
        n = g_puts; Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN); g_pad = 0; Tick(100);
        if (k == 0) p[0] = 2500; else if (k == 1) *(int32_t*)(g_status + 0x48) = 1; else if (k == 2) g_rides = 1; else t_scene = 1;
        g_pad = 0x8000; Tick(); g_pad = 0; if (k == 2) { CHECK(Phase() == CTP_FAIL && !Stops()); for (int i = 0; i < 170; ++i) { Tick(); if (i % 40 == 5) Sleep(200); } CHECK(Phase() == CTP_FAIL); }  // riding: it waits 3 s for the end of that
        CHECK(Again()); CHECK(g_puts == n); CHECK(g_play.told == 2); CHECK(Within(2000, [k] { return Said(k == 0 ? "not put back to the start: too far away" : k == 1 ? "not put back to the start: not alive" : k == 2 ? "not put back to the start: riding" : "not put back to the start: a load or a scene"); }));
        *(int32_t*)(g_status + 0x48) = 0; g_rides = 0; t_scene = 0;
    }
    // in the Ninja style now: not forced, the strip says it
    p[0] = 100; for (int i = 0; i < 180; ++i) Tick();
    { AcquireSRWLockExclusive(&g_lock); g_trial.s[0].stance = CT_ST_MID; ReleaseSRWLockExclusive(&g_lock); }
    Push(0x4000, 0x61CC); g_pad = 0; Tick(100); *(int32_t*)(g_ctrl + 0x85C) = CT_STANCE_NINJA; g_pad = 0x8000; Tick(); g_pad = 0; CHECK(Again() && *(int32_t*)(g_ctrl + 0x85C) == CT_STANCE_NINJA && Within(500, [] { return !strcmp(g.view.sub, "You are in Ninja. Start in Mid"); })); *(int32_t*)(g_ctrl + 0x85C) = 1;
    // no frames of the game: it goes on without him being moved
    for (int i = 0; i < 180; ++i) Tick();
    n = g_puts; Push(0x4000, 0x61CC); g_pad = 0; Tick(100); g_tickOff = true; g_pad = 0x8000; Tick(); CHECK(Phase() == CTP_FAIL && Within(4000, [] { return Phase() == CTP_READY && !Stops(); }) && g_puts == n); g_tickOff = false; g_pad = 0; Tick();
    // stopped in the middle: what he used is his again, then the tick is off
    Tick(); Push(0x4000, 0x61CC); g_items[1].n = 2; Sleep(120); Tick(); Order(CTO_STOP); CHECK(Within(300, Off)); Tick(); CHECK(!g_bk.gate);
    // online meanwhile: nothing is written
    PlayIt(); Stand(); Push(0x4000, 0x61CC); g_items[1].n = 2; Sleep(120); Tick(); g_modeObj[13] = 2; CHECK(Within(300, Off)); Tick(); CHECK(g_items[1].n == 2 && !g_bk.gate); g_modeObj[13] = 0; g_items[1].n = 3;
    // each can be turned off
    SetIni("BackToStart", "0"); Sleep(700); PlayIt(); Stand(); n = g_puts; Ki() = 5; TooEarly(); CHECK(Again() && g_puts == n && Ki() == 100);
    SetIni("Refill", "0"); Sleep(700); Tick(); CHECK(!g_bk.gate); TooEarly(); Ki() = 5; CHECK(Within(4000, [] { return !Stops() && Phase() == CTP_READY; }) && g_puts == n && Ki() == 5); Order(CTO_STOP); CHECK(Within(300, Off));
    SetIni("BackToStart", "1"); SetIni("Refill", "1"); Sleep(700); Ki() = 100;
}
// ---- the refill is the Trips tool's: the mod only says when
static void Service() {
    PlayIt(); Stand(); CHECK(g_bk.svc && g_tryBegin == 1 && !g_tryAgain && !g_tryEnd);
    Push(0x4000, 0x61CC); int b = g_tryBegin; CHECK(b == 2 && g_bk.began);  // once more at the press his first try begins with
    Ki() = 12; Hp() = 700; g_items[0].n = 5; Sleep(120); Tick(); Push(0x8000, 0x624D, 0xFFFFFFFFu, 100); CHECK(Again());
    CHECK(g_tryAgain >= 1 && Ki() == 100 && Hp() == 1000 && g_items[0].n == 5 && Said("back to the start") && !Said("refilled: Ki"));  // nothing of our own on top of it
    for (int k = 0; k < 5; ++k) { const int a = g_tryAgain; TooEarly(); CHECK(Again() && g_tryAgain > a && g_tryBegin == b); }     // the later tries do not move the beginning
    Stand(); { const int a = g_tryAgain; Push(0x4000, 0x61CC); Push(0x8000, 0x63AC, 0x4A8E, 870); Tick(); CHECK(Phase() == CTP_DONE && g_tryAgain == a + 1); }  // done right: full too
    // stopped in the middle of a try: what it used comes back, once, and the service is let go
    Stand(); Push(0x4000, 0x61CC); int a = g_tryAgain, e = g_tryEnd; Order(CTO_STOP); CHECK(Within(300, Off)); Tick(); CHECK(g_tryAgain == a + 1 && g_tryEnd == e + 1 && !g_bk.gate && !g_bk.svc); Tick(); CHECK(g_tryEnd == e + 1);
    PlayIt(); Stand(); a = g_tryAgain; Order(CTO_STOP); CHECK(Within(300, Off)); Tick(); CHECK(g_tryAgain == a);  // nothing was tried: nothing given
    // the setting is off
    SetIni("Refill", "0"); Sleep(700); PlayIt(); Stand(); a = g_tryAgain; Ki() = 5; TooEarly(); CHECK(Again() && g_tryAgain == a && Ki() == 5); Order(CTO_STOP); CHECK(Within(300, Off)); Tick(); CHECK(g_tryAgain == a); SetIni("Refill", "1"); Sleep(700);
    // online meanwhile: never asked
    PlayIt(); Stand(); Push(0x4000, 0x61CC); a = g_tryAgain; g_modeObj[13] = 2; CHECK(Within(300, Off)); Tick(); CHECK(g_tryAgain == a && !g_bk.gate); g_modeObj[13] = 0;
    // inside a Boss Rush the service says no: nothing of our own either
    g_tryCan = -1; PlayIt(); Stand(); Ki() = 5; g_items[0].n = 5; TooEarly(); CHECK(Again() && Ki() == 5 && g_items[0].n == 5 && !Said("refilled: Ki")); Order(CTO_STOP); CHECK(Within(300, Off)); Tick();
    // it finds nothing on this game version: nothing comes back, and the log says so
    g_tryCan = 0; g_items[0].n = 8; PlayIt(); Stand(); CHECK(!g_bk.svc); a = g_tryAgain; Push(0x4000, 0x61CC); g_items[0].n = 7; Ki() = 5; Sleep(120); Tick(); Push(0x8000, 0x624D, 0xFFFFFFFFu, 100); CHECK(Again() && Ki() == 5 && g_items[0].n == 7 && g_tryAgain == a && Said("no refill between the tries: not on this game version")); Ki() = 100; g_items[0].n = 8;
    Order(CTO_STOP); CHECK(Within(300, Off)); g_tryCan = 1;
}
// ---- the player's save waits while a trial is played (the Trips tool's service)
static void HisSave() {
    int on = g_saveOn, off = g_saveOff; PlayIt(); Stand(); CHECK(g_saveOn > on && g_saveOff == off);  // before anything else
    on = g_saveOn; Sleep(2300); CHECK(g_saveOn >= on + 2); Order(CTO_STOP); CHECK(Within(300, Off) && g_saveOff == off + 1);  // asked again and again, let go once
    on = g_saveOn; Sleep(1300); CHECK(g_saveOn == on);
    // nothing of him is touched: nothing is held
    SetIni("BackToStart", "0"); SetIni("Refill", "0"); Sleep(700); on = g_saveOn; PlayIt(); Stand(); Sleep(1300); CHECK(g_saveOn == on);
    SetIni("Refill", "1"); Sleep(1900); CHECK(g_saveOn > on); off = g_saveOff; SetIni("Refill", "0"); Sleep(1900); CHECK(g_saveOff == off + 1); Order(CTO_STOP); CHECK(Within(300, Off));
    SetIni("BackToStart", "1"); SetIni("Refill", "1"); Sleep(700);
    // it stops being possible in the middle, or was not from the start: told, and no trial
    PlayIt(); Stand(); g_saveCan = 0; g_toast = ""; CHECK(Within(2500, Off) && strstr(g_toast.c_str(), "does not start: your save backups cannot be protected"));
    g_toast = ""; Order(CTO_PLAY, "Sword 1.txt"); CHECK(Within(2000, [] { return !g_toast.empty(); }) && g.mode != kPlay && strstr(g_toast.c_str(), "cannot be protected")); g_saveCan = 1;
}
// ---- "Show me": the made-up game answers the trial's inputs as it answers a player's
static uint8_t g_model[0x400]; static float& Seen() { return *(float*)(g_model + 0x248); }
static double g_downAt[256]; static int g_downs[256]; static bool g_answers = true;
static bool Clean() {  // nothing of it is left in the game
    for (int i = 0; i < 4; ++i) if (((uint64_t*)(g_in0 + 0x4C8))[i] || g_seen[i]) return false;
    return *(uint64_t*)g_in0 == (uint64_t)&g_vt[1] && !g_csh.obj && Seen() == 1.f;
}
static bool Down(int id) { return CtBit((uint64_t*)(g_in0 + 0x4C8), id) != 0; }
static void Models(float dt);
static void ShowTick(double ms = 16.7) {  // one frame, and what the game makes of the buttons
    static bool was1, was2; static double at; static uint32_t next;
    Tick(ms);
    if (CtShowRuns() && !g_answers) return;
    if (Down(0) && !was1) { g_downAt[0] = g_gms; ++g_downs[0]; next = 0x61CC; at = g_gms + 17; }
    if (Down(1) && !was2) { g_downAt[1] = g_gms; ++g_downs[1]; next = 0x63AC; at = g_gms + 17; }
    was1 = Down(0); was2 = Down(1);
    if (next && g_gms >= at) { const uint32_t a = next; next = 0; Begin(a, a == 0x63AC ? 0x4A8E : 0xFFFFFFFFu); }
}
static bool ShowUntil(int stage, int ms = 4000) { return Within(ms, [&] { for (int i = 0; i < 3; ++i) { if (g_csh.stage == stage) return true; ShowTick(); } return g_csh.stage == stage; }); }
static void ShowIt() {
    for (int i = 0; i < 40; ++i) Tick();
    g_toast = ""; Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return g.mode == kPlay && CtShowOn(); }) && Ready());
    g_pad = 0; Tick(); Tick(); Begin(0x6224);
    CHECK(ShowUntil(CSH_RUN)); if (!CtShowRuns()) printf("  not begun: %s\n", k_ct_show_wait[g_csh.wait]);
}
static void ShowMe() {
    float* const p = Pos(); uint8_t* const root = g_model;
    Seen() = 1; *(uint64_t*)(g_actor + 0x20) = (uint64_t)root; p[0] = 100; p[1] = 50; p[2] = 200; g_yaw = 90; *(int32_t*)(g_ctrl + 0x85C) = 1;
    SetIni("BackToStart", "0"); SetIni("Refill", "0"); Sleep(700);  // it goes back all the same, and leaves the settings as they are
    // right through: the inputs come out with the trial's times, he is see-through, moves, uses something, and is back; then the trial waits for the player
    int n = g_puts; const long tones = g_tones;
    ShowIt(); CHECK(g_puts == n + 1 && *(uint64_t*)g_in0 == (uint64_t)&g_csh.vt[1] && Seen() == .5f && g_bk.on == 3);
    g_downs[0] = g_downs[1] = 0;
    CHECK(Within(2000, [] { ShowTick(); return g_downs[0] == 1; }) && Within(500, [] { return !strncmp(g.view.head, "Show me: Sword", 14) && !strcmp(g.view.sub, "Watch. Any button stops it"); }));
    p[0] = 500; Ki() = 20; g_items[0].n = 7;
    CHECK(Within(4000, [] { ShowTick(); return g_downs[1] == 1; })); CHECK(fabs(g_downAt[1] - g_downAt[0] - 900) < 36); CHECK(Phase() == CTP_RUN || Phase() == CTP_DONE);
    CHECK(ShowUntil(CSH_OFF)); CHECK(Clean() && g_downs[0] == 1 && g_downs[1] == 1 && g_puts == n + 2 && p[0] == 100 && Ki() == 100 && g_play.done == 0 && g_play.tries == 0 && Phase() == CTP_READY && !g_bk.on);
    CHECK(Within(500, [] { return g_toast == "Combo Trials: now you"; }) && g_tones > tones && !Stops() && g.mode == kPlay); g_items[0].n = 8;
    // his own try right after it
    Tick(600); Push(0x4000, 0x61CC); Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Phase() == CTP_DONE && g_play.done == 1); g_pad = 0;
    // one mistake, then shown again (which counts from 0 again), then the next mistake: that one counts, too. (Both settings are off here, so nothing moves him and nothing stands still)
    for (int i = 0; i < 170; ++i) Tick();
    TooEarly(); CHECK(Again() && !Stops() && g_play.tries == 1); p[0] = 100; ShowIt(); CHECK(ShowUntil(CSH_OFF) && !g_play.tries); Sleep(100); Tick(600);
    TooEarly(); CHECK(Again() && !Stops() && g_play.tries == 1); g_pad = 0; Tick();
    // whatever stops it: at once, nothing stays down, back to the start (not from a menu, a load or when he is dead)
    const HWND w = g_front;
    for (int k = 0; k < 12; ++k) {
        p[0] = 100; ShowIt(); g_downs[0] = 0;
        CHECK(Within(2000, [] { ShowTick(); return g_downs[0] == 1; })); CHECK(Down(0)); p[0] = 400;
        n = g_puts; const char* say = nullptr; bool back = true, left = false;
        switch (k) {
        case 0: g_pad = 0x1000; Tick(); CHECK(!g_csh.obj && g_seen[0] == 1u << 4); say = "Combo Trials: stopped, now you"; break;   // the very frame he presses it, his own button is what the game gets
        case 1: g_vk['W'] = 1; Tick(); CHECK(!g_csh.obj); say = "Combo Trials: stopped, now you"; break;                             // walking
        case 2: Hp() = 900; Tick(); CHECK(!g_csh.obj); say = "Combo Trials: not shown to the end: he was hit"; break;
        case 3: *(int32_t*)(g_status + 0x48) = 1; Tick(); CHECK(!g_csh.obj); say = "Combo Trials: not shown to the end: he died"; back = false; break;
        case 4: g_menuOpen = 1; say = "Combo Trials: not shown to the end: a menu is open"; back = false; break;
        case 5: g_gsOn = N3GS_MENU; say = "Combo Trials: not shown to the end: a menu is open"; back = false; break;
        case 6: g_front = nullptr; say = "Combo Trials: not shown to the end: another window is in front"; break;
        case 7: g_gsOn = N3GS_LOADING; left = true; break;
        case 8: g_modeObj[13] = 2; left = true; break;
        case 9: Order(CTO_STOP); left = true; break;
        case 10: t_scene = 1; Tick(); CHECK(!g_csh.obj); say = "Combo Trials: not shown to the end: a load or a scene"; back = false; break;
        case 11: g_flag = 0; Nioh3Mod_SetEnabled(0); left = true; break;
        }
        if (left) {  // the trial is over with it, without another frame of the game
            CHECK(Within(400, [] { return !CtShowOn() && !g_csh.obj && *(uint64_t*)g_in0 == (uint64_t)&g_vt[1]; })); CHECK(Within(500, [k] { return k == 11 ? !g_running : Off(); }));
            g_gsOn = 0; g_modeObj[13] = 0; Tick(); CHECK(Clean() && g_puts == n);
            if (k == 11) { g_flag = 1; Nioh3Mod_SetEnabled(1); Polled(); CHECK(g_running); }
        } else {
            CHECK(Within(400, [] { return g_csh.stop != 0 || !CtShowOn(); })); const uint64_t held = g_real[0]; Tick(); CHECK(*(uint64_t*)(g_in0 + 0x4C8) == held);  // before anything else: only what he holds himself
            g_pad = 0; memset(g_vk, 0, sizeof g_vk); CHECK(ShowUntil(CSH_OFF)); g_front = w; CHECK(Within(500, [&] { return g_toast == say; })); if (g_toast != say) printf("  %d: %s\n", k, g_toast.c_str());
            g_menuOpen = 0; g_gsOn = 0; t_scene = 0; *(int32_t*)(g_status + 0x48) = 0; Hp() = 1000;
            Tick(); CHECK(Clean() && g_puts == n + (back ? 1 : 0) && g.mode == kPlay && Phase() == CTP_READY && !Stops() && !g_play.tries);
            if (k == 0) { Order(CTO_STOP); CHECK(Within(400, Off)); }
        }
    }
    // the frames stop coming: the game's update gets nothing of it any more
    p[0] = 100; ShowIt(); g_downs[0] = 0; CHECK(Within(2000, [] { ShowTick(); return g_downs[0] == 1; })); Sleep(CSH_FEED_MS + 100); GameInput(); CHECK(!Down(0) && !g_seen[0]);
    CHECK(Within(4000, [] { return !CtShowOn(); }) && Clean() && g.mode == kPlay); Tick();
    // the input object goes away with a load: its memory is somebody else's now and stays as it is
    p[0] = 100; ShowIt(); { const uint64_t mine = *(uint64_t*)g_in0; *(uint64_t*)g_in0 = 0x1234; Order(CTO_STOP); CHECK(Within(500, Off) && *(uint64_t*)g_in0 == 0x1234); CHECK(mine == (uint64_t)&g_csh.vt[1]); *(uint64_t*)g_in0 = (uint64_t)&g_vt[1]; } Tick();
    // the key ends only the performance; pressed again later it ends the trial
    p[0] = 100; ShowIt(); g_key = true; Polled(); g_key = false; Polled(); CHECK(g.mode == kPlay && ShowUntil(CSH_OFF) && Clean() && g_puts > n); Sleep(1100); Press(); CHECK(Within(400, Off));
    // the game does not answer: said, and back
    p[0] = 100; g_answers = false; ShowIt(); CHECK(ShowUntil(CSH_OFF, 9000) && Clean() && Within(500, [] { return g_toast == "Combo Trials: not shown to the end: a move did not come out"; })); g_answers = true;
    // a press the game kept while he could not act stays the trial's
    p[0] = 100; ShowIt(); g_keeps = true; g_downs[0] = g_downs[1] = 0; CHECK(Within(5000, [] { ShowTick(); return g_csh.stage == CSH_OFF; }) && g_downs[0] == 1 && g_downs[1] == 1 && Within(500, [] { return g_toast == "Combo Trials: now you"; })); g_keeps = false; Tick(); Tick(); CHECK(Clean());
    // the stick: forward and right, whatever the camera
    { AcquireSRWLockExclusive(&g_lock); ReleaseSRWLockExclusive(&g_lock); static CtTrial t; CtErr e; char f[CT_FILE_NAME], why[200]; const std::string x = File(1); CHECK(CtParse(x.data(), x.size(), &t, &e)); t.s[0].press.dir = CT_DIR_FWD; t.s[1].press.dir = CT_DIR_RIGHT; CHECK(CtSave(g_set.dir, &t, f, why, sizeof why) && !strcmp(f, "Sword 2.txt")); }
    *(float*)(g_body + 0xA4) = .4f;
    for (float cam : {.7f, -2.6f}) {
        g_camera = cam; Order(CTO_SHOW, "Sword 2.txt"); CHECK(Within(2000, [] { return g.mode == kPlay && CtShowOn(); }) && Ready()); Tick(); Begin(0x6224); CHECK(ShowUntil(CSH_RUN)); g_downs[0] = g_downs[1] = 0;
        CHECK(Within(2000, [] { ShowTick(); return g_downs[0] == 1; })); CHECK(CtDirOf(*(float*)(g_in0 + 0x18), .4, 1) == CT_DIR_FWD);
        CHECK(Within(3000, [] { ShowTick(); return g_downs[1] == 1; })); CHECK(CtDirOf(*(float*)(g_in0 + 0x18), .4, g_ctTurn > 0 ? 1 : -1) == CT_DIR_RIGHT);
        CHECK(ShowUntil(CSH_OFF)); Tick(); Tick(); CHECK(Clean() && *(float*)(g_in0 + 0x18) > 6.2f && g_csh.fix == 0);
    }
    // he may not begin: the wrong weapon, a button that stays down, in the air
    g_trial.s[0].weapon = 1; Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return CtShowOn() && !strcmp(g_trial.title, "Sword trial 1"); })); g_pad = 0x1000; CHECK(ShowUntil(CSH_OFF, 9000) && Within(500, [] { return g_toast == "Combo Trials: to be shown the trial, let go of all buttons"; }) && Clean() == false); g_pad = 0; Tick(); CHECK(Clean() && g.mode == kPlay);
    Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return CtShowOn(); })); { float h = 0; CHECK(Within(9000, [&] { for (int i = 0; i < 4; ++i) { p[1] = 50 + (h += 10); if (h > 900) h = 0; Tick(); } return !CtShowOn(); })); } CHECK(Within(500, [] { return g_toast == "Combo Trials: to be shown the trial, stand on firm ground"; }) && Clean()); p[1] = 50;
    // the game's input is not as known: said, and the trial is still played
    { Order(CTO_STOP); CHECK(Within(500, Off)); const uint64_t u = g_vt[4]; g_csh.from = 0; g_vt[4] = (uint64_t)TNothing; Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return CtShowOn(); })); CHECK(ShowUntil(CSH_OFF) && *(uint64_t*)g_in0 == (uint64_t)&g_vt[1] && g.mode == kPlay); g_vt[4] = u; }
    Order(CTO_STOP); CHECK(Within(500, Off)); SetIni("BackToStart", "1"); SetIni("Refill", "1"); Sleep(700); DeleteFileA(P("Sword 2.txt").c_str()); *(float*)(g_body + 0xA4) = 0; g_pad = 0; Ki() = 100; p[0] = 100;
}
// ---- the ghost: his body, a piece of clothing with a skeleton of its own, a sword; what the game does with copies of them
enum { TB = 5 };
struct TSkel { uint8_t b[0xA0]; uint64_t d1; uint16_t def[40]; CgLocal pose[TB]; };
struct TInst { uint64_t* vt; uint8_t b[0x200]; TSkel sk; CgXf at; };
struct TModel { uint8_t b[0x400]; uint64_t handle[8]; TInst live; struct { uint8_t e[0x50]; } copy[4]; uint64_t ch[4][8]; TInst ci[4]; int n; };
// 3: a piece nobody places, it stays at 0; 4: one that is not in use
static TModel g_body3[6]; static uint8_t g_thing[0x700]; static bool g_apart; static int g_settled; static bool g_ghosts; static int g_made, g_gone; extern "C" { __attribute__((used)) uint64_t t_table; }
static uint64_t g_tab3[0x100]; static float g_rows[3][15];
extern "C" __attribute__((used)) uint8_t* t_row(uint64_t t, int k) { return t == 0x77 && k > 3 && k < 7 ? (uint8_t*)g_rows[k - 4] : nullptr; }
static TInst* I(uint64_t o) { return (TInst*)o; }
static void TPos(uint64_t o, float* v) { memcpy(v, I(o)->at.p, 12); } static void TRot(uint64_t o, float* v) { memcpy(v, I(o)->at.q, 16); } static void TSize(uint64_t o, float* v) { memcpy(v, I(o)->at.s, 12); }
static void TSPos(uint64_t o, const float* v) { memcpy(I(o)->at.p, v, 12); } static void TSRot(uint64_t o, const float* v) { memcpy(I(o)->at.q, v, 16); } static void TSSize(uint64_t o, const float* v) { memcpy(I(o)->at.s, v, 12); }
static const int kBone[6][TB] = {{-1, 0, 1, 2, 1}, {-1, 0, 1, 1, 1}, {-1, 0, 0, 0, 0}, {-1, 0, 1, 1, 1}, {-1, 0, 1, 1, 1}, {-1, 0, 0, 0, 0}}; static const int kN[6] = {5, 3, 2, 3, 3, 2};
static const int16_t kJoint[6][6] = {{0, 1, 2, 3, -1, 4}, {-1, -1, 0, 1, -1, -1}, {0, 1, -1, -1, -1, -1}, {-1, -1, 0, 1, -1, -1}, {-1, -1, 0, 1, -1, -1}, {0, 1, -1, -1, -1, -1}};  // 5 = a sheath, with joint numbers that are the body's root ones by chance; the clothing: joints 2 and 3 are its bones 0 and 1, bone 2 is its own (cloth)
static void InitInst(TInst* i, int k) {
    static uint64_t vt[0x20]; vt[0x70 / 8] = (uint64_t)TSPos; vt[0x78 / 8] = (uint64_t)TSRot; vt[0x80 / 8] = (uint64_t)TSSize; vt[0x88 / 8] = (uint64_t)TPos; vt[0x90 / 8] = (uint64_t)TRot; vt[0x98 / 8] = (uint64_t)TSize;
    memset(i, 0, sizeof *i); i->vt = vt; *(uint64_t*)((uint8_t*)i + 0x160) = (uint64_t)&i->sk;
    i->sk.def[2] = (uint16_t)kN[k]; i->sk.def[3] = 6; memcpy(&i->sk.def[6], kJoint[k], 12); i->sk.d1 = (uint64_t)i->sk.def;
    *(uint64_t*)(i->sk.b + 8) = (uint64_t)&i->sk.d1; *(uint64_t*)(i->sk.b + 0x20) = (uint64_t)i->sk.pose; *(uint32_t*)(i->sk.b + 0x94) = 2;
    for (int b = 0; b < TB; ++b) { i->sk.pose[b].parent = kBone[k][b]; i->sk.pose[b].q[3] = 1; for (float& s : i->sk.pose[b].scale) s = 1; }
    i->at = CgXf{{0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}};
}
static float g_swing;  // how he is held now: everything follows from it
static void Animate(float t) {
    TInst& a = g_body3[0].live; const float* p = Pos(); const float yaw = g_yaw * 0.0174532925f;
    memcpy(a.at.p, p, 12); a.at.q[0] = a.at.q[2] = 0; a.at.q[1] = sinf(yaw / 2); a.at.q[3] = cosf(yaw / 2);
    for (int b = 0; b < 5; ++b) { CgLocal& l = a.sk.pose[b]; l.q[0] = sinf(t * (.2f + .1f * b)); l.q[1] = l.q[2] = 0; l.q[3] = cosf(t * (.2f + .1f * b)); l.p[0] = 0; l.p[1] = b ? 25.f : 90.f; l.p[2] = 3.f * b; }
    TInst& c = g_body3[1].live;  // as the game: his joints' bones, and it stands where the bone is that carries it
    CgClip k = {}; static CgTrack tr; CgPose o; (void)k; CHECK(CgTrackOf(&tr, kJoint[0], 6, a.sk.pose, 5)); o.at = a.at; for (int b = 0; b < 5; ++b) { memcpy(o.q[b], a.sk.pose[b].q, 16); memcpy(o.p[b], a.sk.pose[b].p, 12); }
    const int up = CgSpread(&tr, &o, kJoint[1], 6, c.sk.pose, 3, 1); CHECK(up == 1); CgWorld(&tr, &o, up, &c.at); if (g_apart) c.at.p[0] = 0; c.sk.pose[2].p[0] = 42;
    TInst& w = g_body3[2].live; w.at = a.at; w.at.p[1] += 120; w.sk.pose[1].p[1] = 80 + 5 * t;
    TInst& h = g_body3[5].live; h.at = a.at; h.at.p[0] += 15; h.at.p[1] += 123; h.at.p[2] += 26; h.sk.pose[1].p[1] = 40 + 5 * t;  // where the game hangs it: the log of 23 December
}
extern "C" __attribute__((used)) float TFrame() { return 1 / 60.f; }
extern "C" __attribute__((used)) void TSettle(uint64_t sk, float s, char again, char hard) {  // as 722E28: the copies already stand in the ghost's place then
    CHECK(fabsf(s - 10 / 60.f) < 1e-4f && again == 1 && hard == 1); ++g_settled; bool ours = false;
    for (TModel& t : g_body3) for (TInst& i : t.ci) if ((uint64_t)&i.sk == sk) { ours = true; CHECK(fabsf(i.at.p[0] - t.live.at.p[0]) + fabsf(i.at.p[2] - t.live.at.p[2]) > 50); } CHECK(ours);
}
// Another mod at the same place, before ours and after ours: all of them are asked, each frame
static void (*g_other[2])(uint64_t, float); static int g_otherN[2];
static void Other0(uint64_t m, float dt) { ++g_otherN[0]; g_other[0](m, dt); }
static void Other1(uint64_t m, float dt) { ++g_otherN[1]; g_other[1](m, dt); }
static void OtherHook(int k) { int c = 0, rc = 0; CHECK(HookChainIf((void**)&g_other[k], 0x5E8FBC, k_cgHead, sizeof k_cgHead, 7, k ? (void*)Other1 : (void*)Other0, &c, &rc) && c == k); }
extern "C" __attribute__((used)) void TPose(uint64_t m, float dt) {  // as 7219CC, for copies that follow nobody
    TModel& t = *(TModel*)m;
    for (uint64_t e = *(uint64_t*)(m + 0x60); e < *(uint64_t*)(m + 0x68); e += 0x50) {
        TInst* i = I(*(uint64_t*)(*(uint64_t*)e + 0x28));
        if (*(uint8_t*)(e + 0x1C)) { i->at = t.live.at; memcpy(i->sk.pose, t.live.sk.pose, sizeof i->sk.pose); *(uint8_t*)(e + 0x1C) = 0; }
        *(float*)(e + 0x14) += dt;
    }
}
static void Models(float dt) {
    if (!g_ghosts) return;
    if (dt > 0) Animate(g_swing += dt * .0011f);
    for (TModel& t : g_body3) {
        const uint64_t m = (uint64_t)&t; uint64_t &a = *(uint64_t*)(m + 0x60), &b = *(uint64_t*)(m + 0x68);
        a = (uint64_t)t.copy;
        for (uint64_t e = a; e < b;) if (*(float*)(e + 0x14) >= *(float*)(e + 8) + *(float*)(e + 0xC)) { memmove((void*)e, (void*)(e + 0x50), b - e - 0x50); b -= 0x50; ++g_gone; } else e += 0x50;  // as 16171C
        if (!b) b = a;
        if (t.b[0x24]) {
            t.b[0x24] = 0; const int n = t.n++ & 3; CHECK(b - a < 4 * 0x50); uint8_t* e = (uint8_t*)b; memset(e, 0, 0x50); b += 0x50; ++g_made;
            InitInst(&t.ci[n], (int)(&t - g_body3)); t.ch[n][5] = (uint64_t)&t.ci[n]; *(uint64_t*)e = (uint64_t)t.ch[n]; memcpy(e + 8, t.b + 0x18, 8); memcpy(e + 0x10, t.b + 0x20, 4); e[0x1C] = 1; e[0x1D] = t.b[0x25];
        }
        t_pose(m, dt / 1000);
    }
}
static uint8_t* Copy(int k) { TModel& t = g_body3[k]; return *(uint64_t*)(t.b + 0x68) > (uint64_t)t.copy ? t.copy[0].e : nullptr; }
static TInst* CopyOf(int k) { return I(*(uint64_t*)(*(uint64_t*)Copy(k) + 0x28)); }
static void MakeModels() {
    static uint64_t slot[5][16], node[2][4]; uint8_t* const thing = g_thing; uint8_t* const pl = g_actor;
    for (int k = 0; k < 6; ++k) { TModel& t = g_body3[k]; memset(&t, 0, sizeof t); InitInst(&t.live, k); t.handle[5] = (uint64_t)&t.live; *(uint64_t*)(t.b + 0x1B0) = (uint64_t)t.handle; *(uint64_t*)(t.b + 0x60) = *(uint64_t*)(t.b + 0x68) = (uint64_t)t.copy; *(float*)(t.b + 0x248) = 1; }
    *(uint64_t*)(pl + 0x20) = (uint64_t)&g_body3[0];
    slot[0][4] = (uint64_t)&g_body3[1]; *(uint64_t*)(pl + 0xA20 + 3 * 0x340 + 0x10) = (uint64_t)slot[0];
    slot[4][4] = (uint64_t)&g_body3[5]; *(uint64_t*)(pl + 0xA20 + 5 * 0x340 + 0x10) = (uint64_t)slot[4];
    for (int k : {3, 4}) { slot[k - 1][4] = (uint64_t)&g_body3[k]; *(uint64_t*)(pl + 0xA20 + (k + 6) * 0x340 + 0x10) = (uint64_t)slot[k - 1]; } pl[0xA20 + 10 * 0x340 + 0x308] = 1;
    thing[0] = 4; *(uint64_t*)(thing + 0x20) = (uint64_t)&g_body3[2]; slot[1][4] = (uint64_t)thing;
    node[0][0] = (uint64_t)node[1]; node[1][0] = (uint64_t)node[0]; node[1][2] = (uint64_t)slot[1]; *(uint64_t*)(g_ctrl + 0xEE0) = (uint64_t)node[0];
    g_thing[0x60C] = 0;
    for (int i = 0; i < 3; ++i) { g_rows[i][10] = .5f; g_rows[i][12] = i == 1 ? .1f : 1; g_rows[i][13] = .4f; g_rows[i][14] = i == 1 ? 1 : .2f; } { const int one = 1; memcpy(&g_rows[2][2], &one, 4); g_rows[2][14] = 9; }
    g_tab3[0x410 / 8] = 0x77; t_table = (uint64_t)g_tab3; g_ghosts = true;
}
// ---- a body of its own: the game makes it some frames after it was asked, from the request; it has models like his
static TModel g_dbl[6]; static uint64_t g_dblAi[0x400], g_dblPart[2][16]; static int g_stills; static bool g_bare, g_dblApart; static uint8_t g_dblChar[0xC000], g_dblCtrl[0x1000], g_dblPush[0x200], g_dblThing[0x700]; static uint64_t g_dblComp[0x20], g_dblSlot[3][16], g_dblNode[2][4];
static int g_comes = 3, g_comesIn = -1, g_asked; static float g_askedAt[4];
extern "C" __attribute__((used)) void TInitReq(uint8_t* r) {
    GAME_ALIGNED(r, 16); memset(r, 0xEE, 0x150); memset(r, 0, 8); memset(r + 0x10, 0, 16); *(int32_t*)(r + 0x60) = *(int32_t*)(r + 0x64) = -1; *(int32_t*)(r + 0x6C) = 0xFFFF; *(int32_t*)(r + 0x74) = 1; *(uint64_t*)(r + 0x80) = 0xF; *(uint64_t*)(r + 0x114) = 2; r[0x149] = 0xFF;
}
extern "C" __attribute__((used)) uint32_t TAskReq(const uint8_t* r) {
    GAME_ALIGNED(r, 16); ++g_asked; CHECK(*(uint32_t*)r == g_wantChar && !*(uint32_t*)(r + 4) && *(uint64_t*)(r + 0x80) == *(uint64_t*)g_actor && *(int32_t*)(r + 0x64) == -1 && *(int32_t*)(r + 0x60) == 2 && r[0x149] == 0xFF && g_refs3 == 1);
    memcpy(g_askedAt, r + 0x10, 16); g_comesIn = g_comes; return 7;
}
static void TestStill(uint64_t a) { CHECK(a == (uint64_t)g_dblChar); ++g_stills; *(uint32_t*)((uint8_t*)g_dblAi + 0x15A4) = 0; }
// what it does: actions are started by the mod, one of them may go over into another by itself; the game can refuse one
static uint8_t g_dblAct[0x40]; static uint32_t g_starts[64], g_refuse, g_follow; static double g_startT[64], g_followIn; static int g_nstarts, g_dblPuts; static float g_dblYaw, g_dblPutAt[4];
static uint32_t DblAct() { return *(uint32_t*)g_dblAct; }
static void TestStart(uint64_t ctrl, uint32_t act) { CHECK(ctrl == (uint64_t)g_dblCtrl && g_nchars > 1); if (g_nstarts < 64) { g_starts[g_nstarts] = act; g_startT[g_nstarts++] = *g_ctGms - g_csh.t0; } if (act != g_refuse) *(uint32_t*)g_dblAct = act; }
static bool DoublePut(uint64_t a, float x, float y, float z, float yaw) {
    if (a != (uint64_t)g_dblChar) return false;
    float* const p = (float*)(g_dblChar + 0x110); p[0] = g_dblPutAt[0] = x; p[1] = g_dblPutAt[1] = y; p[2] = g_dblPutAt[2] = z; g_dblYaw = g_dblPutAt[3] = yaw; ++g_dblPuts; *(uint32_t*)g_dblAct = 0x7D1; return true;
}
static void MakeDouble() {
    static uint32_t num = 5000; uint8_t* const c = g_dblChar; memset(c, 0, sizeof g_dblChar); memset(g_dblCtrl, 0, sizeof g_dblCtrl); memset(g_dblPush, 0, sizeof g_dblPush); memset(g_dblThing, 0, sizeof g_dblThing);
    *(uint32_t*)c = g_wantChar << 4; g_dblComp[10] = (uint64_t)g_dblAi; *(uint32_t*)((uint8_t*)g_dblAi + 0x15A4) = 1; *(uint32_t*)(c + 4) = ++num; memcpy(c + 0x110, g_askedAt, 16); *(int32_t*)(c + 0x400) = 2; *(int32_t*)(c + 0xAB94) = -1;
    *(uint64_t*)(c + 0x3B0) = (uint64_t)g_dblComp; g_dblComp[1] = (uint64_t)g_dblCtrl; *(uint32_t*)g_dblAct = 0x7D0; *(uint64_t*)(g_dblCtrl + 0xE8) = (uint64_t)g_dblAct; g_dblYaw = g_yaw; *(uint64_t*)(c + 0x3C0) = (uint64_t)g_dblPush;
    for (int k = 0; k < 6; ++k) {  // 3 = the piece nobody places, 4 = the sheath, 5 = one without a skeleton
        TModel& t = g_dbl[k]; memset(&t, 0, sizeof t); InitInst(&t.live, k == 4 ? 5 : k == 5 ? 1 : k); t.handle[5] = (uint64_t)&t.live; *(uint64_t*)(t.b + 0x1B0) = (uint64_t)t.handle; *(uint64_t*)(t.b + 0x60) = *(uint64_t*)(t.b + 0x68) = (uint64_t)t.copy; *(float*)(t.b + 0x248) = 1;
    }
    *(uint64_t*)(c + 0x20) = (uint64_t)&g_dbl[0]; g_dblSlot[0][4] = (uint64_t)&g_dbl[1]; *(uint64_t*)(c + 0xA20 + 3 * 0x340 + 0x10) = (uint64_t)g_dblSlot[0]; g_dblSlot[2][4] = (uint64_t)&g_dbl[3]; *(uint64_t*)(c + 0xA20 + 9 * 0x340 + 0x10) = (uint64_t)g_dblSlot[2];
    g_dblPart[0][4] = (uint64_t)&g_dbl[4]; *(uint64_t*)(c + 0xA20 + 5 * 0x340 + 0x10) = g_bare ? 0 : (uint64_t)g_dblPart[0]; g_dbl[5].handle[5] = 0; g_dblPart[1][4] = (uint64_t)&g_dbl[5]; *(uint64_t*)(c + 0xA20 + 12 * 0x340 + 0x10) = g_bare ? 0 : (uint64_t)g_dblPart[1];
    g_dblThing[0] = 4; *(uint64_t*)(g_dblThing + 0x20) = (uint64_t)&g_dbl[2]; g_dblSlot[1][4] = (uint64_t)g_dblThing;
    g_dblNode[0][0] = (uint64_t)g_dblNode[1]; g_dblNode[1][0] = (uint64_t)g_dblNode[0]; g_dblNode[1][2] = (uint64_t)g_dblSlot[1]; *(uint64_t*)(g_dblCtrl + 0xEE0) = (uint64_t)g_dblNode[0];
    g_chars[g_nchars++] = (uint64_t)c;
}
static bool Here() { return g_nchars > 1; }
static void DoubleModels(float dt) {  // its own animation: it stands; then the place where the mod writes
    if (!Here()) return;
    const float* const p = (const float*)(g_dblChar + 0x110); TInst& a = g_dbl[0].live; const float yaw = g_dblYaw * 0.0174532925f;
    memcpy(a.at.p, p, 12); a.at.q[0] = a.at.q[2] = 0; a.at.q[1] = sinf(yaw / 2); a.at.q[3] = cosf(yaw / 2);
    for (int b = 0; b < 5; ++b) { CgLocal& l = a.sk.pose[b]; l.q[0] = l.q[1] = l.q[2] = 0; l.q[3] = 1; l.p[0] = 0; l.p[1] = b ? 25.f : 90.f; l.p[2] = 3.f * b; } *(uint32_t*)(a.sk.b + 0x94) = 2;
    static CgTrack tr; CgPose o; CHECK(CgTrackOf(&tr, kJoint[0], 6, a.sk.pose, 5)); o.at = a.at; for (int b = 0; b < 5; ++b) { memcpy(o.q[b], a.sk.pose[b].q, 16); memcpy(o.p[b], a.sk.pose[b].p, 12); }
    TInst& c = g_dbl[1].live; CgWorld(&tr, &o, CgSpread(&tr, &o, kJoint[1], 6, c.sk.pose, 3, 1), &c.at); g_dbl[2].live.at = a.at; { TInst& h = g_dbl[4].live; h.at = a.at; h.at.p[0] += 15; h.at.p[1] += 123; h.at.p[2] += 26; h.sk.pose[1].p[1] = 40; } if (g_dblApart) c.at.p[0] = 0;
    for (TModel& t : g_dbl) t_pose((uint64_t)&t, dt / 1000);
    if (g_follow && (g_followIn -= dt) <= 0) { *(uint32_t*)g_dblAct = g_follow; g_follow = 0; }
}
static void GameSummons() {
    if (g_deleted) { for (int i = 1; i < g_nchars; ++i) if (g_chars[i] == g_deleted) --g_nchars; g_deleted = 0; }
    if (g_comesIn >= 0 && g_comesIn-- == 0) MakeDouble();
}
static bool GhostUntil(bool (*f)(), int ms = 5000) { return Within(ms, [&] { for (int i = 0; i < 3 && !f(); ++i) Tick(); return f(); }); }
static bool NoCopies() { return !Copy(0) && !Copy(1) && !Copy(2); }
static bool Nobody() { return !Here() && g_cd.state == CDS_OFF && !g_cd.gate && !g_refs3; }
static bool Nobody2() { return !Here() && !g_refs3; }
static bool DoubleShows() { return g_csh.stage == CSH_GHOST && g_cg.mode == CGM_BODY && *g_ctGms - g_csh.t0 >= 100; }
static bool Drawn() { return g_csh.stage == CSH_GHOST && g_cg.mode == CGM_SHOW && Copy(0) != nullptr; }
static void ShowDouble() { for (int i = 0; i < 40; ++i) Tick(); g_filesAt = 2; g_comes = 3; Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return g.mode == kPlay && CtShowOn(); }) && Ready()); Begin(0x6224); }
static void Doubles() {
    float* const p = Pos(); p[0] = 1000; p[1] = 60; p[2] = -300; g_yaw = 0; *(uint32_t*)g_actor = 0x640; *(uint32_t*)(g_actor + 4) = 1; *(int32_t*)(g_actor + 0x400) = 2; g_chars[0] = (uint64_t)g_actor; g_nchars = 1;
    // the switch is off: nothing of it runs
    CHECK(!g_cd.sw && !g_cd.found && !g_tick2 && !g_refs3 && !g_asked);
    WritePrivateProfileStringA("Test", "SummonedGhost", "1", g_set.ini); Sleep(700);
    // it is asked for once, comes, is harmless; then it does the recorded actions, each at its time, and he stands; none of its models is touched, no copies are made; at the end it is gone
    const int made = g_made, settled = g_settled; ShowDouble();
    CHECK(GhostUntil(Here) && g_asked == 1 && g_cd.found == 1 && fabsf(g_askedAt[0] - (1000 + CG_ASIDE)) < .1f && fabsf(g_askedAt[2] - (-300 + CG_AHEAD)) < .1f && g_askedAt[1] == 60);
    Tick(); CHECK(g_dblCtrl[0xEB4] == 1 && g_dblCtrl[0xEB5] == 1 && !g_dblCtrl[0xEB3] && g_dblPush[0x124] == 1 && g_dblChar[0xB3BC] == 1 && *(float*)(g_dbl[0].b + 0x248) == 1 && g_stills == 1 && !*(uint32_t*)((uint8_t*)g_dblAi + 0x15A4) && !g_nstarts);
    CHECK(g_cg.play.acts == 3 && g_cg.play.a[0].ms <= -280 && g_cg.play.a[0].act == 0x6224 && g_cg.play.a[1].act == 0x61CC && g_cg.play.a[2].act == 0x63AC);
    CHECK(GhostUntil(DoubleShows)); CHECK(GhostUntil([] { return *g_ctGms - g_csh.t0 >= 300; })); CHECK(g_nstarts == 2 && g_starts[0] == 0x6224 && g_starts[1] == 0x61CC && DblAct() == 0x61CC);
    { const TInst& b = g_dbl[0].live; CHECK(b.sk.pose[3].q[0] == 0 && *(uint32_t*)(b.sk.b + 0x94) & 2 && b.at.p[0] == 1000 + CG_ASIDE);
      for (const TModel& t : g_dbl) CHECK(*(const float*)(t.b + 0x248) == 1);
      CHECK(p[0] == 1000 && g_body3[0].live.at.p[0] == 1000 && *(float*)(g_body3[0].b + 0x248) == 1 && g_made == made && g_settled == settled); }
    CHECK(Within(500, [] { return !strcmp(g.view.sub, "Watch the ghost. Any button stops it"); }));
    CHECK(GhostUntil([] { return !CtShowOn(); }, 9000)); CHECK(g_nstarts == 3 && g_starts[2] == 0x63AC); for (int i = 0; i < 3 && i < g_nstarts; ++i) { const double late = g_startT[i] - g_cg.play.a[i].ms; CHECK(late >= 0 && late < 40); }
    CHECK(GhostUntil(Nobody) && g_deletes == 1 && Within(500, [] { return g_toast == "Combo Trials: now you"; })); CHECK(Within(2000, [] { return Said("double: here after") && Said("charId 0x2F4D5") && Said("acts on its own 0") && Said("targetable 0, can be hit 0, takes damage 0, pushes 0") && Said("it does 3 recorded actions") && Said("double: it is gone"); }));
    CHECK(Within(2000, [] { return Said("3 of 3 actions had their time: 3 started, 3 of them taken, 0 he was in already, 0 passed over") && Said("his items as before") && Said("double: his model -1") && Said("double: its model 5: 2 bones") && Said("double: its model 101") && Said("double: its model 12: 0 bones"); }));
    // the recorded way: he ran 124 to the side he looked to. This one stands still, so it is put right before the next action, at its own height, and nobody else is
    CHECK(g_dblPuts == 1 && fabsf(g_dblPutAt[0] - (1000 + CG_ASIDE)) < 3 && g_dblPutAt[1] == 60 && g_dblPutAt[2] > -300 + CG_AHEAD + 90 && g_dblPutAt[2] < -300 + CG_AHEAD + 140 && fabsf(g_dblPutAt[3]) < 1 && p[2] == -300);
    // it goes over into the next one by itself: that one is not begun again. One the game does not take: the log says so, and it is not asked for again and again
    g_nstarts = 0; ShowDouble(); CHECK(GhostUntil([] { return g_nstarts == 2; }, 6000)); g_follow = 0x63AC; g_followIn = 200; CHECK(GhostUntil([] { return !CtShowOn(); }, 9000) && g_nstarts == 2 && GhostUntil(Nobody) && Within(2000, [] { return Said("he is in it already") && Said("1 he was in already"); }));
    g_nstarts = 0; g_refuse = 0x61CC; ShowDouble(); CHECK(GhostUntil([] { return !CtShowOn(); }, 9000) && g_nstarts == 3 && GhostUntil(Nobody) && Within(2000, [] { return Said("action 0x61CC was not taken, he is in 0x6224") && Said("3 started, 2 of them taken"); })); g_refuse = 0;
    // the same action twice in a row is begun twice; several in one frame: the last one
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); { AcquireSRWLockExclusive(&g_cg.lock); const int at = (int)(*g_ctGms - g_cg.t0); CgClip& c = g_cg.play; c.acts = 5; c.a[2] = {at + 60, 0x61CC}; c.a[3] = {at + 106, 0x7777}; c.a[4] = {at + 107, 0x63AC}; ReleaseSRWLockExclusive(&g_cg.lock); const int n = g_nstarts; for (int i = 0; i < 12; ++i) Tick(); CHECK(g_nstarts == n + 2 && g_starts[n] == 0x61CC && g_starts[n + 1] == 0x63AC && g_cd.passed == 1 && !g_cd.own); } Order(CTO_STOP); CHECK(Within(500, Off) && GhostUntil(Nobody));
    // an enemy: with one near, the drawn ghost shows it and nobody is summoned; one that comes ends it. Dead, far away or on his side: no matter
    { static uint8_t foe[0xC000]; *(uint32_t*)foe = 0x999 << 4; *(int32_t*)(foe + 0x400) = 1; float* const e = (float*)(foe + 0x110); e[0] = 1500; e[1] = 60; e[2] = -300; const int asked = g_asked;
      g_chars[g_nchars++] = (uint64_t)foe; ShowDouble(); CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(0) != nullptr; }) && g_asked == asked && g_cg.mode == CGM_SHOW && Within(2000, [] { return Said("double: an enemy is near (0x999"); })); Order(CTO_STOP); CHECK(Within(500, Off)); g_nchars = 1; for (int i = 0; i < 4; ++i) Tick();
      e[0] = 9000; g_foe = (uint64_t)foe; Sleep(300); ShowDouble(); CHECK(GhostUntil(DoubleShows)); e[0] = 1500; g_foeHp = 0; Sleep(300); Tick(); Tick(); CHECK(CtShowOn()); g_foeHp = 5; *(int32_t*)(foe + 0x400) = 2; Sleep(300); Tick(); Tick(); CHECK(CtShowOn()); *(int32_t*)(foe + 0x400) = 1; Sleep(300); CHECK(GhostUntil([] { return !CtShowOn(); }) && g_csh.stop == CSE_GHOST); CHECK(GhostUntil(Nobody)); g_foe = 0; Order(CTO_STOP); CHECK(Within(500, Off)); Sleep(300); }
    // whatever ends it while it is there: gone, and only once
    for (int k = 0; k < 6; ++k) {
        ShowDouble(); CHECK(GhostUntil(DoubleShows)); const int del = g_deletes;
        switch (k) {
        case 0: g_pad = 0x4000; Tick(); CHECK(!CtShowOn()); break;             // a button
        case 1: g_menuOpen = 1; break;                                          // the mod menu
        case 2: Hp() = 900; Tick(); break;                                      // a hit
        case 3: *(int32_t*)(g_status + 0x48) = 1; Tick(); break;                // he dies
        case 4: Order(CTO_STOP); break;
        case 5: g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(1000, [] { return !g_running; })); break;  // the mod is turned off: the tick alone does it
        }
        CHECK(GhostUntil(Nobody) && g_deletes == del + 1); if (!Nobody()) printf("  case %d: state %d, refs %d, here %d\n", k, (int)g_cd.state, g_refs3, Here());
        g_pad = 0; g_menuOpen = 0; Hp() = 1000; *(int32_t*)(g_status + 0x48) = 0; if (k == 5) { g_flag = 1; Nioh3Mod_SetEnabled(1); Polled(); } CHECK(GhostUntil([] { return !CtShowOn(); })); Order(CTO_STOP); CHECK(Within(500, Off));
    }
    // the frames of the feed stop, the tick goes on: it does not stay
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); { const int del = g_deletes; CHECK(Within(4000, [] { GameSummons(); if (g_tick2 && *g_tick2Gate) g_tick2(nullptr); return Nobody(); }) && g_deletes == del + 1); } Order(CTO_STOP); CHECK(Within(500, Off));
    // he goes to the title: the game has taken it away itself, nothing of it is touched any more
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); { const int del = g_deletes; g_nchars = 0; g_gsOn = N3GS_LOADING; CHECK(GhostUntil(Nobody) && g_deletes == del && Within(1000, Off)); g_gsOn = 0; g_nchars = 1; }
    // another character has its place in memory: that one is left alone
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); { const int del = g_deletes; *(uint32_t*)(g_dblChar + 4) += 1; CHECK(GhostUntil([] { return g_cd.state == CDS_OFF && !g_cd.gate; }) && g_deletes == del); g_nchars = 1; } Order(CTO_STOP); CHECK(Within(500, Off));
    // its files never come, or it never comes: the drawn ghost shows the trial; one that comes later is removed at once
    ShowDouble(); g_filesAt = -1; { const int asked = g_asked; CHECK(GhostUntil(Drawn, 9000) && g_asked == asked); } CHECK(GhostUntil(Nobody)); Order(CTO_STOP); CHECK(Within(500, Off));
    ShowDouble(); g_comes = 1 << 30; CHECK(GhostUntil(Drawn, 9000) && g_cd.state == CDS_LEAVING && g_cd.gate); Order(CTO_STOP); CHECK(Within(500, Off)); { const int del = g_deletes; for (int i = 0; i < 50; ++i) Tick(); CHECK(g_cd.gate); g_comesIn = 0; CHECK(GhostUntil(Nobody) && g_deletes == del + 1); }
    // the game has a double of its own: not used, not touched
    { const int del = g_deletes, asked = g_asked; MakeDouble(); ShowDouble(); CHECK(GhostUntil(Drawn, 9000) && g_deletes == del && g_asked == asked && Here()); g_nchars = 1; Order(CTO_STOP); CHECK(Within(500, Off)); CHECK(GhostUntil(Nobody)); }
    // the game turns its acting on again: off again. Most of what it wears is elsewhere: it is shown all the same, the game draws it
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); { const int n = g_stills; *(uint32_t*)((uint8_t*)g_dblAi + 0x15A4) = 1; CHECK(GhostUntil([] { return !*(uint32_t*)((uint8_t*)g_dblAi + 0x15A4); }) && g_stills == n + 1); } Order(CTO_STOP); CHECK(Within(500, Off) && GhostUntil(Nobody));
    g_dblApart = true; ShowDouble(); CHECK(GhostUntil(DoubleShows) && g_csh.ghost); g_dblApart = false; Order(CTO_STOP); CHECK(Within(500, Off) && GhostUntil(Nobody));
    // it goes in the middle of the show: over, and he does not begin to do it himself
    ShowDouble(); CHECK(GhostUntil(DoubleShows)); g_nchars = 1; CHECK(GhostUntil([] { return !CtShowOn(); }) && g_csh.stop == CSE_GHOST && !g_csh.faded); Order(CTO_STOP); CHECK(Within(500, Off) && GhostUntil(Nobody));
    // another character with his number that is no copy (the game makes him anew after a load): never taken for one, never removed
    { static uint8_t other[0xC000]; *(uint32_t*)other = 0x2F4D50; *(uint32_t*)(other + 4) = 1; *(int32_t*)(other + 0xAB94) = 0; g_chars[g_nchars++] = (uint64_t)other; const int del = g_deletes; g_cd.id = CD_CHAR; CHECK(!CdInList(0)); *(uint32_t*)(other + 4) = 5001; CHECK(!CdInList(0)); *(int32_t*)(other + 0xAB94) = -1; CHECK(CdInList(0) == (uint64_t)other); g_nchars = 1; g_cd.id = 0; CHECK(g_deletes == del); }
    // it comes with less than he wears: shown all the same, a little later
    g_bare = true; ShowDouble(); CHECK(GhostUntil(DoubleShows, 6000)); g_bare = false; Order(CTO_STOP); CHECK(Within(500, Off) && GhostUntil(Nobody));
    // a trial recorded before there were actions: the drawn ghost, nobody is summoned
    { const std::string was = File("Sword 1.ghost"); CgClip& c = g_cg.play; AcquireSRWLockExclusive(&g_cg.lock); const uint32_t cut = 4 + (uint32_t)c.acts * 8; size_t at = sizeof(CgHead); for (int i = 0; i < c.tracks; ++i) at += 12 + (size_t)c.t[i].joints * 2 + (size_t)c.t[i].n * 14; ReleaseSRWLockExclusive(&g_cg.lock);
      std::string b = was.substr(0, at) + was.substr(at + cut); b[7] = '2'; const uint32_t h = CgSum((const uint8_t*)b.data(), b.size() - 4); memcpy(&b[b.size() - 4], &h, 4); FILE* f = fopen(P("Sword 1.ghost").c_str(), "wb"); if (f) { fwrite(b.data(), 1, b.size(), f); fclose(f); }
      const int asked = g_asked; ShowDouble(); CHECK(GhostUntil(Drawn) && g_asked == asked && !g_cg.play.acts && Within(2000, [] { return Said("recorded without its actions"); })); Order(CTO_STOP); CHECK(Within(500, Off)); f = fopen(P("Sword 1.ghost").c_str(), "wb"); if (f) { fwrite(was.data(), 1, was.size(), f); fclose(f); } for (int i = 0; i < 4; ++i) Tick(); }
    // the switch is off again: the copies are back
    WritePrivateProfileStringA("Test", "SummonedGhost", nullptr, g_set.ini); Sleep(700); ShowDouble(); { const int asked = g_asked; CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(0) != nullptr; }) && g_asked == asked && Nobody()); } Order(CTO_STOP); CHECK(Within(500, Off)); for (int i = 0; i < 4; ++i) Tick(); g_filesAt = -1;
}
static void Ghosts() {
    float* const p = Pos(); p[0] = 100; p[1] = 50; p[2] = 200; g_yaw = 90; *(int32_t*)(g_ctrl + 0x85C) = 1; *(float*)(g_body + 0xA4) = 1.5707963f;
    MakeModels(); OtherHook(0);
    // record a combo: next to its file there is a ghost now
    Press(); CHECK(Ready() && Within(3000, [] { return g_cg.found != 0; })); g_pad = 0; for (int i = 0; i < 40; ++i) Tick(); CHECK(g_cg.found == 1 && g_cg.mode == CGM_KEEP && g_cg.n == 4 && g_cg.rec.tracks == 2 && g_cg.rec.t[1].slot == CG_GEAR + 2); OtherHook(1);
    // the first recording after a game start: the places in the code are still being looked for, and it begins as soon as they are known
    CgOff(); g_cg.found = 0; g_keptFrom = false; g_cg.rec.frames = 0; Tick(); Tick(); CHECK(!g_keptFrom && g_cg.mode == CGM_OFF && !g_cg.rec.frames); g_cg.found = 1; Tick(); Tick(); CHECK(g_keptFrom && g_cg.mode == CGM_KEEP && g_cg.rec.frames);
    Begin(0x6224); Tick(300); g_thing[0x60C] = 0x10; g_pad = 0x4000;  // he draws his sword only now
 Tick(); const double first = g_gms; const float swing0 = g_swing; Begin(0x61CC); g_pad = 0;
    for (int i = 0; i < 30; ++i) { p[0] += 4; Tick(); } g_pad = 0x8000; Tick(); Begin(0x63AC, 0x4A8E); g_pad = 0; const double rate = (g_swing - swing0) / (g_gms - first);
    for (int i = 0; i < 60; ++i) Tick(); Press(); CHECK(Within(1000, [] { return g.saved; }) && g_cg.mode == CGM_OFF && !File("Sword 1.txt").empty() && File("Sword 1.ghost").substr(0, 8) == "CTGHOST3"); CHECK(g_cg.worst < .2f && g_cg.checks > 5 && g_cg.apart > 2 && g_cg.rec.tracks == 3 && g_cg.rec.t[2].slot == 1); g_thing[0x60C] = 0;
    CHECK(!g_made && Within(7000, Off));
    // shown: he stands somewhere else and faces another way; the copies move, he does not
    p[0] = 1000; p[1] = 60; p[2] = -300; g_yaw = 0; *(float*)(g_body + 0xA4) = 0; g_swing = 0; for (int i = 0; i < 30; ++i) Tick();
    const int puts = g_puts; Order(CTO_SHOW, "Sword 1.txt"); CHECK(Within(2000, [] { return g.mode == kPlay && CtShowOn(); }) && Ready()); Begin(0x6224);
    CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST; })); if (g_csh.stage != CSH_GHOST) printf("  %s\n", k_ct_show_wait[g_csh.wait]);
    CHECK(GhostUntil([] { return Copy(0) && Copy(1) && Copy(2) && !Copy(2)[0x1C] && Copy(5); }) && g_made == 4 && Copy(0)[0x1D] == 5);  // the bluest plain colour; nothing of the two pieces that do not stand where he does
    CHECK(GhostUntil([] { return g_settled == 4; }) && !Copy(3) && !Copy(4) && g_cg.nout == 1 && g_cg.ngear == 1);
    CHECK(GhostUntil([] { return *g_ctGms - g_csh.t0 >= 300; })); CHECK(Within(500, [] { return !strncmp(g.view.head, "Show me: Sword", 14) && !strcmp(g.view.sub, "Watch the ghost. Any button stops it"); }) && g_play.step == 1);
    { const double t = *g_ctGms - g_csh.t0; const float s = swing0 + (float)(rate * t); TInst* b = CopyOf(0);
      for (int k = 0; k < 5; ++k) CHECK(fabsf(b->sk.pose[k].q[0] - sinf(s * (.2f + .1f * k))) < .02f);
      const float ahead = (float)(t / 16.7 * 4);  // he ran to the right (+x) facing it, the ghost runs where he faces now (+z)
      CHECK(fabsf(b->at.p[0] - (1000 + CG_ASIDE)) < 3 && fabsf(b->at.p[2] - (-300 + CG_AHEAD + ahead)) < 12 && fabsf(b->at.p[1] - 60) < .1f && fabsf(CgYaw(b->at.q)) < .01f); if (fabsf(b->at.p[2] - (-300 + CG_AHEAD + ahead)) >= 12) printf("  z %.1f, wanted %.1f\n", b->at.p[2], -300 + CG_AHEAD + ahead);
      TInst* c = CopyOf(1); CHECK(fabsf(c->sk.pose[0].q[0] - b->sk.pose[2].q[0]) < 1e-4f && fabsf(c->sk.pose[1].q[0] - b->sk.pose[3].q[0]) < 1e-4f && c->sk.pose[2].p[0] == 42 && !(*(uint32_t*)(c->sk.b + 0x94) & 2));
      CgXf w = b->at, l = {{b->sk.pose[0].p[0], b->sk.pose[0].p[1], b->sk.pose[0].p[2]}, {}, {1, 1, 1}}; memcpy(l.q, b->sk.pose[0].q, 16); CgUnder(&w, &l, &w); memcpy(l.p, b->sk.pose[1].p, 12); memcpy(l.q, b->sk.pose[1].q, 16); CgUnder(&w, &l, &w); CHECK(fabsf(w.p[1] - c->at.p[1]) < .3f && fabsf(w.p[2] - c->at.p[2]) < .3f);
      CHECK(fabsf(CopyOf(5)->at.p[1] - 183) < .2f && fabsf(CopyOf(5)->at.p[0] - (b->at.p[0] - 26)) < 1 && fabsf(CopyOf(5)->at.p[2] - (b->at.p[2] + 15)) < 1 && CopyOf(5)->sk.pose[1].p[1] > 40.1f);  // it was in front of him when he faced +x
      CHECK(fabsf(CopyOf(2)->at.p[1] - 180) < .2f && fabsf(*(float*)(Copy(0) + 0x10) - CG_ALPHA) < .01f && *(float*)(Copy(0) + 0x14) == 0);
      CHECK(p[0] == 1000 && g_puts == puts && *(uint64_t*)g_in0 == (uint64_t)&g_vt[1] && g_body3[0].live.at.p[0] == 1000); }
    CHECK(GhostUntil([] { return !CtShowOn(); }, 9000)); CHECK(GhostUntil(NoCopies) && g_gone == 4 && Within(500, [] { return g_toast == "Combo Trials: now you"; }) && Phase() == CTP_READY && g_play.step == 0 && g.mode == kPlay && g_puts == puts);
    CHECK(g_cg.told == 1 && !g_cg.tell); CHECK(g_settled == 4 && g_otherN[0] > 100 && g_otherN[1] > 100); { const int a = g_otherN[0], b = g_otherN[1]; Tick(); CHECK(g_otherN[0] == a + 6 && g_otherN[1] == b + 6); }
    // most of what he wears is not where it is worked out to be: no ghost, his own character shows it; and the same when the copies do not come
    for (int k = 0; k < 2; ++k) {
        const int made = g_made; if (k) g_ghosts = false; else { g_apart = true; Tick(); }
        Order(CTO_SHOW, "Sword 1.txt"); CHECK(ShowUntil(CSH_RUN) && !g_csh.ghost && g_made == made); g_apart = false; g_ghosts = true; Order(CTO_STOP); CHECK(Within(500, Off)); Tick(); Tick();
    }
    // any button: gone at once, and it is his
    Order(CTO_SHOW, "Sword 1.txt"); CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(0) != nullptr; })); g_pad = 0x4000; Tick(); CHECK(!CtShowOn() && g_seen[0] & 1); Tick(); CHECK(NoCopies() || !*(float*)(Copy(0) + 0x10)); Tick(); Tick(); CHECK(NoCopies()); g_pad = 0; Tick();
    // the trial is left, a copy of the game's own is not touched
    Order(CTO_SHOW, "Sword 1.txt"); CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(0) != nullptr; })); { const float own[3] = {.4f, .2f, .7f}; memcpy(g_body3[0].b + 0x18, own, 12); g_body3[0].b[0x24] = 1; g_body3[0].b[0x25] = 3; }
    Tick(); Tick(); Order(CTO_STOP); CHECK(Within(500, Off)); Tick(); Tick(); CHECK(Copy(0) && Copy(0)[0x1D] == 3 && *(float*)(Copy(0) + 0x10) == .7f); for (int i = 0; i < 60; ++i) Tick(); CHECK(NoCopies());
    // his own character on request; the ghost of the recording stays
    const std::string was = File("Sword 1.ghost"); { static CtTrial t; CtErr e; const std::string x = File(1); CHECK(CtParse(x.data(), x.size(), &t, &e)); CHECK(t.n == 2 && t.s[0].press.in[0] == 0); }
    *(uint64_t*)(g_actor + 0x20) = (uint64_t)&g_body3[0]; for (int i = 0; i < 40; ++i) Tick();
    g_toast = "";  // "now you" of the ghost before is still there; without it the file below is deleted before the mod has looked for it
    Order(CTO_SHOWME, "Sword 1.txt"); CHECK(ShowUntil(CSH_RUN)); CHECK(*(float*)(g_body3[0].b + 0x248) == .5f && g_cg.mode == CGM_KEEP); CHECK(ShowUntil(CSH_OFF, 9000) && Within(500, [] { return g_toast == "Combo Trials: now you"; }) && *(float*)(g_body3[0].b + 0x248) == 1); CHECK(File("Sword 1.ghost") == was);
    // a trial without a ghost: his own character shows it, and from then on there is one
    CHECK(DeleteFileA(P("Sword 1.ghost").c_str())); Order(CTO_SHOW, "Sword 1.txt"); CHECK(ShowUntil(CSH_RUN) && ShowUntil(CSH_OFF, 9000)); CHECK(Within(1000, [] { return !File("Sword 1.ghost").empty(); }));
    Order(CTO_SHOW, "Sword 1.txt"); CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(0) != nullptr; })); Order(CTO_STOP); CHECK(Within(500, Off)); for (int i = 0; i < 4; ++i) Tick(); CHECK(NoCopies());
    // broken, or of another trial: as if there were none
    { std::string b = File("Sword 1.ghost"); b[b.size() / 2] ^= 1; FILE* f = fopen(P("Sword 1.ghost").c_str(), "wb"); if (f) { fwrite(b.data(), 1, b.size(), f); fclose(f); } } for (int i = 0; i < 40; ++i) Tick(); Order(CTO_SHOW, "Sword 1.txt"); CHECK(ShowUntil(CSH_RUN)); Order(CTO_STOP); CHECK(Within(500, Off));
    { FILE* f = fopen(P("Sword 1.ghost").c_str(), "wb"); if (f) { fwrite(was.data(), 1, was.size(), f); fclose(f); } }
    // a model whose memory is gone: nothing happens, the trial goes on
    Order(CTO_SHOW, "Sword 1.txt"); CHECK(GhostUntil([] { return g_csh.stage == CSH_GHOST && Copy(1) != nullptr; })); { uint64_t& h = g_body3[1].live.vt ? *(uint64_t*)(g_body3[1].copy[0].e) : g_tab3[0]; const uint64_t good = h; g_ghosts = false; h = 0x1234; CgHook((uint64_t)&g_body3[1], 0); CHECK(true); h = good; g_ghosts = true; }
    CHECK(g_cg.dead); for (int i = 0; i < 4; ++i) Tick(); CHECK(NoCopies()); Order(CTO_STOP); CHECK(Within(500, Off));
    Doubles();
    // renamed and deleted with its trial
    CHECK(File("Sword 1.ghost") == was);  // what is renamed is the ghost of the recording
    { const ULONGLONG from = GetTickCount64(); Order(CTO_RENAME, "Sword 1.txt", "Mine"); const bool ok = Within(10000, [&] { return File("Mine.ghost") == was && File("Sword 1.ghost").empty(); }, 1);
      printf("  ghost renamed: %s after %llu ms\n", ok ? "yes" : "NO", GetTickCount64() - from); CHECK(ok);
      if (!ok) printf("  wanted %zu bytes; Mine.ghost %zu, Sword 1.ghost %zu, Mine.txt %zu, Sword 1.txt %zu; in the log: file not moved %d, trial not renamed %d\n", was.size(), File("Mine.ghost").size(), File("Sword 1.ghost").size(), File("Mine.txt").size(), File(1).size(), (int)Said("ghost: its file could not be"), (int)Said("not renamed:")); }
     Order(CTO_DELETE, "Mine.txt"); CHECK(Within(1000, [] { return File("Mine.ghost").empty() && File("Mine.txt").empty(); }));
    g_ghosts = false;
}
static void MakeSword1() {
    CreateDirectoryA(g_set.dir, nullptr);
    { static CtTrial t; memset(&t, 0, sizeof t); t.weapon = 1; t.n = 2; char f[CT_FILE_NAME], why[200];
      for (int i = 0; i < 2; ++i) { CtStep& s = t.s[i]; s.press.nin = 1; s.press.in[0] = (uint8_t)i; s.press.word = i + 1; s.weapon = 1; s.stance = -1; s.act = i ? 0x63AC : 0x61CC; s.delay = 17; s.wait = i ? 900 : 0; snprintf(s.name, sizeof s.name, "%s", i ? "Mid Strong 9" : "Mid Quick 1"); }
      CHECK(CtSave(g_set.dir, &t, f, why, sizeof why) && !strcmp(f, "Sword 1.txt")); }
}
static void Pressing() {  // which press a step gets, in a recording of the whole mod
    alignas(8) static uint16_t row[0x40]; row[8] = 1; row[9] = 0xFF; row[10] = 0xFFFF;
    auto stand = [] { g_pad = 0; Tick(); Tick(); Begin(0x6224); Tick(300); };
    static CtTrial t; CtErr e = {};
    // a move whose press was not seen: said once, and it is no step
    Press(); CHECK(Ready()); g_pad = 0; Tick(); Tick(); Begin(0x61CC); Tick();
    CHECK(Within(1000, [] { return g_toast == "Combo Trials: the start was missed. Stand still, then begin again"; }) && !Now().n);
    Push(0x4000, 0x630E, 0x0EC1); Tick(); CHECK(!Now().n); stand();
    // light, and heavy before the light attack has begun
    g_pad = 0x4000; Tick(); g_pad = 0; Tick(); g_pad = 0x8000; Tick(); Begin(0x61CC); Tick(); g_pad = 0; Tick(200); CHECK(Now().n == 1);
    *(uint64_t*)(g_ctrl + 0x290) = (uint64_t)row; Begin(0x63AC, 0x4A8E); Tick(); *(uint64_t*)(g_ctrl + 0x290) = 0; Tick();
    Press(); CHECK(Within(1000, [] { return g.saved; })); const std::string s = File(1); CHECK(CtParse(s.data(), s.size(), &t, &e));
    CHECK(t.n == 2 && t.s[0].press.in[0] == 0 && t.s[0].press.word == CTW_LIGHT && t.s[1].press.nin == 1 && t.s[1].press.in[0] == 1 && !t.s[1].press.nheld && t.s[1].wait > 25 && t.s[1].wait < 40);
    CHECK(Within(2000, [] { return Said("which input made a move is at +0x290, its inputs +0x10, +0x12, +0x14") && Said("the game took input 1 -1 -1 for it (-1 = none), the step has 1: the same"); }));
    CHECK(Within(7000, Off));
    // a step that does not fit its button is not saved
    Press(); CHECK(Ready()); stand(); Push(0x8000, 0x61CC); Tick(); Press();
    CHECK(Within(1000, Off) && g_toast == "Combo Trials: not saved, step 1 has the wrong button. Record it again" && File(2).empty());
    // and one an older version saved is not played
    const char* const head = "format = 1\ntitle = Old\nweapon = Sword\n\n[step]\nname = Mid Quick 1\nbutton = light\ninput = %s\nwait = 0\ndelay = 30\nmove = 0x61CC\n\n[step]\nname = Mid Quick 2\nbutton = light\ninput = 1\nwait = 300\ndelay = 30\nmove = 0x61CD\n";
    for (int i = 0; i < 2; ++i) {
        FILE* f = fopen(P("Old.txt").c_str(), "wb"); CHECK(f); if (!f) return; fprintf(f, head, i ? "none" : "0"); fclose(f);
        Order(CTO_PLAY, "Old.txt"); static std::string want; want = std::string("Combo Trials: Old.txt does not work: ") + (i ? "step 1 has no button. Record it again" : "step 2 has the wrong button. Record it again");
        CHECK(Within(1000, [] { return g_toast == want; }) && g.mode != kPlay);
    }
}
// The first frame after a start: the mod's thread looks while the feed is only half through. The player's page is guarded, so the feed's first look at him takes 80 ms.
static volatile long g_slowed; static DWORD g_slowId;
static LONG CALLBACK SlowLook(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != STATUS_GUARD_PAGE_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    if (GetCurrentThreadId() == g_slowId) { ++g_slowed; Sleep(80); }
    return EXCEPTION_CONTINUE_EXECUTION;  // Windows has taken the guard away
}
static void FirstFrame() {
    void* const veh = AddVectoredExceptionHandler(1, SlowLook); g_slowId = GetCurrentThreadId();
    for (int k = 0; k < 4; ++k) {
        const int mode = k & 1 ? kRec : kPlay;
        if (mode == kPlay) Order(CTO_PLAY, "Sword 1.txt"); else Press();
        CHECK(Within(2000, [&] { return g.mode == mode; }) && Ready());
        const long was = g_slowed; DWORD old;
        CHECK(VirtualProtect(&g_slots[N3FR_PLAYER].valid, 1, PAGE_READWRITE | PAGE_GUARD, &old));
        Tick(); CHECK(g_slowed == was + 1);
        CHECK(!Within(150, [&] { return g.mode != mode; }, 1));  // it goes on
        if (mode == kPlay) Order(CTO_STOP); else Press();
        CHECK(Within(1000, [] { return g.mode == kIdle || g.saved; })); Sleep(50);
    }
    RemoveVectoredExceptionHandler(veh);
    CHECK(Within(6000, [] { return Off(); }));
}
static uint64_t g_foePutOf; static int g_foePuts;
static void TestFoePut(uint64_t a, uint64_t ctrl, const float* p, const float* m) { CHECK(ctrl == 77); g_foePutOf = a; ++g_foePuts; memcpy((void*)(a + 0x110), p, 12); memcpy((void*)(a + 0x120), m, 64); }
static void Fails() { Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN); g_pad = 0; Tick(100); g_pad = 0x1000; Tick(); }  // step 1, then a button that is none of step 2, held on: a mistake once the time is over
static void AtOnce() {  // "Full": nothing stands still at the mistake, and nothing of the failed try counts after it
    float* const p = Pos(); auto rest = [] { g_pad = 0; for (int i = 0; i < 40; ++i) Tick(); };
    // a wrong move with the button held on: one mistake, back in the same frame; the held button is no new one, and time in the trial starts with the first move only
    rest(); p[0] = 100; int n = g_puts, t = g_play.tries; Push(0x4000, 0x61CC); p[0] = 300; Push(0x8000, 0x624D, 0xFFFFFFFFu, 870);
    CHECK(Phase() != CTP_RUN); Tick(); CHECK(Phase() == CTP_READY && g_play.tries == t + 1 && g_play.verdict == CTV_WRONG && g_puts == n + 1 && p[0] == 100 && !Stops());
    CHECK(Runs() && Again()); for (int i = 0; i < 300; ++i) Tick(); CHECK(Phase() == CTP_READY && g_play.tries == t + 1 && g_puts == n + 1 && !Stops() && !g_play.told);
    // too late: the same, without any button
    rest(); n = g_puts; t = g_play.tries; Push(0x4000, 0x61CC); g_pad = 0; p[0] = 300; for (int i = 0; i < 110 && g_play.tries == t; ++i) Tick();
    CHECK(g_play.tries == t + 1 && g_play.verdict == CTV_LATE && Phase() == CTP_READY && g_puts == n + 1 && p[0] == 100 && !Stops()); CHECK(Runs() && Again());
    // he goes on pressing his combo: what he presses in the first frames after it does not start the trial, not even step 1's button
    rest(); t = g_play.tries; Push(0x4000, 0x61CC); g_pad = 0; Tick(100); g_pad = 0x8000; Tick(); CHECK(g_play.tries == t + 1); g_pad = 0x4000; Tick(); CHECK(CtBkMuted()); Begin(0x61CC); CHECK(Runs() && Phase() == CTP_READY && !g_play.hasP);
    CHECK(Again() && Phase() == CTP_READY && g_play.tries == t + 1); g_pad = 0; for (int i = 0; i < 40; ++i) Tick(); CHECK(Phase() == CTP_READY);
    Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN); Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Phase() == CTP_DONE); for (int i = 0; i < 170; ++i) Tick();  // and then his own new press does
    // the first move is wrong: no mistake, nothing moves him
    rest(); n = g_puts; t = g_play.tries; Push(0x8000, 0x624D); g_pad = 0; for (int i = 0; i < 60; ++i) Tick(); CHECK(Phase() == CTP_READY && g_puts == n && g_play.tries == t && !Stops());
    // while he is being hit it waits for the end of that, and goes on in that frame
    rest(); n = g_puts; t = g_play.tries; p[0] = 100; Push(0x4000, 0x61CC); g_pad = 0; Tick(100); Begin(0x2721); Tick(); g_pad = 0x8000; Tick(); g_pad = 0; CHECK(Phase() == CTP_FAIL && g_play.tries == t + 1);
    for (int i = 0; i < 40; ++i) { Tick(); if (i % 10 == 5) Sleep(200); } CHECK(Phase() == CTP_FAIL && g_puts == n && !Stops()); Begin(0x6224); Tick(); CHECK(Phase() == CTP_READY && g_puts == n + 1); CHECK(Runs() && Again());
    // hit without end: after three seconds all the same
    rest(); n = g_puts; Push(0x4000, 0x61CC); g_pad = 0; Tick(100); Begin(0x2721); Tick(); g_pad = 0x8000; Tick(); g_pad = 0; { const double at = g_gms; while (g_puts == n && g_gms - at < 5000) Tick(); CHECK(g_gms - at > CT_WAIT_MS - 40 && g_gms - at < CT_WAIT_MS + 60); } CHECK(Again());
    // the menu while it waits: the trial starts over where he is
    rest(); n = g_puts; Push(0x4000, 0x61CC); g_pad = 0; Tick(100); Begin(0x2721); Tick(); g_pad = 0x8000; Tick(); g_pad = 0; g_menuOpen = 1; CHECK(Within(500, [] { return Phase() == CTP_READY && !g_bk.want && !g_bk.full; }) && g_puts == n); g_menuOpen = 0; Sleep(60); Tick(); CHECK(Again());
    // the enemies: who is alive and near goes back to his place, with his direction; a dead one, one far away and one of his own side do not
    alignas(16) static uint8_t foe[0x500]; static uint64_t comp[2] = {0, 77}; float* const e = (float*)(foe + 0x110); g_foe = (uint64_t)foe; *(uint32_t*)foe = 0x12340; *(uint64_t*)(foe + 0x3B0) = (uint64_t)comp; const int side = *(int32_t*)(g_actor + 0x400);
    for (int k = 0; k < 6; ++k) {
        rest(); p[0] = 100; e[0] = k == 2 ? 9000.f : 400.f; e[1] = 50; e[2] = 200; ((float*)(foe + 0x120))[0] = .5f; *(int32_t*)(foe + 0x400) = k == 3 ? side : side + 1; g_foeHp = 5; const int was = g_foePuts;
        Push(0x4000, 0x61CC); g_pad = 0; e[0] += k == 4 ? 10 : 500; ((float*)(foe + 0x120))[0] = .1f; if (k == 1) g_foeHp = 0; Tick(100); if (k == 5) *(uint32_t*)(foe + 4) += 1; g_pad = 0x8000; Tick(); g_pad = 0; Tick();
        CHECK(g_foePuts == was + (k == 0)); if (!k) CHECK(g_foePutOf == g_foe && e[0] == 400 && ((float*)(foe + 0x120))[0] == .5f); CHECK(Again());
    }
    g_foe = 0; p[0] = 100; rest(); for (int i = 0; i < 260; ++i) Tick();
}
static bool Toast(const char* t) { AcquireSRWLockShared(&g_ctpKit.lock); const bool is = strstr(g_ctpKit.toast, t) != nullptr; ReleaseSRWLockShared(&g_ctpKit.lock); return is; }
static void Codes() {  // Copy code and Paste code from the page to the clipboard and the folder; the page is open
    static N3PkLine lines[300]; static N3PkSink sink = {lines, 0, 300}; auto look = [] { sink.n = 0; CtpRows(&g_ctpKit, CTPG_ROOT, &sink); };
    const std::string was = File(1);
    SetIni("Author", "  Kai "); g_clip[0] = 0; g_clipBusy = 3; Order(CTO_COPY, "Sword 1.txt");                  // another program has the clipboard for a moment
    CHECK(Within(3000, [&] { look(); return Toast("Copied. Paste it to a friend."); }) && wcsstr(g_clip, L"\r\n\r\nN3CT1-") && !wcsstr(g_clip, L"Kai") && wcslen(g_clip) < 350 && !Toast("ghost"));
    CHECK(File(1) == was);                                                                         // copying changes no file
    static CtTrial t; CHECK(CodeRead(g_clip, &t) && !strcmp(t.by, "Kai") && t.n == 2 && t.s[1].act == 0x63AC && t.s[1].wait == 900);
    // pasted while the same one is there: a number, and the old file stays
    AcquireSRWLockExclusive(&g_ctp.lock); g_ctp.give = t; ReleaseSRWLockExclusive(&g_ctp.lock); Order(CTO_PASTE);
    CHECK(Within(3000, [&] { look(); return g_ctp.list.n == 2 && Toast("Saved: "); }) && File(1) == was);
    const std::string got = File("Sword trial 1 (2).txt"); CHECK(got.find("; by = Kai") != std::string::npos && got.find("0x63AC") != std::string::npos);
    // passed on: it keeps the name of who made it
    SetIni("Author", "Somebody"); g_clip[0] = 0; Order(CTO_COPY, "Sword trial 1 (2).txt"); CHECK(Within(3000, [&] { look(); return g_clip[0] != 0; }) && CodeRead(g_clip, &t) && !strcmp(t.by, "Kai"));
    // the ghost is not in it, and he is told
    { FILE* f = nullptr; char p[MAX_PATH + 110]; CgPath(p, g_set.dir, "Sword 1.txt"); f = fopen(p, "wb"); CHECK(f); if (f) { fputs("x", f); fclose(f); }
      Order(CTO_COPY, "Sword 1.txt"); CHECK(Within(3000, [&] { look(); return Toast("The ghost is not in it."); })); DeleteFileA(p); }
    // the clipboard stays taken; the file is gone
    g_clipBusy = 1000; Order(CTO_COPY, "Sword 1.txt"); CHECK(Within(3000, [&] { look(); return Toast("in use by another program"); })); g_clipBusy = 0;
    Order(CTO_COPY, "none.txt"); CHECK(Within(3000, [&] { look(); return Toast("Not copied: "); }));
    Order(CTO_DELETE, "Sword trial 1 (2).txt"); CHECK(Within(3000, [&] { look(); return g_ctp.list.n == 1; })); SetIni("Author", "");
}
static void Playing() {
    MakeSword1();
    // the page is open: it gets the list and the weapon in hand, and nothing of the strip is shown
    static N3PkLine lines[300]; static N3PkSink sink = {lines, 0, 300};
    auto look = [&] { sink.n = 0; CtpRows(&g_ctpKit, CTPG_ROOT, &sink); };
    CHECK(Within(3000, [&] { look(); return g.mode == kLook && g_ctp.list.n == 1 && g_offsOk && g_fn; }));
    CHECK(Within(1000, [] { return g_ctp.weapon == 1 && g_hand == 1; }) && !g_mv.told); look(); CHECK(!strncmp(lines[1].text, "Weapon in your hand", 19));  // he only stands there
    Begin(0x6224); CHECK(g_ctp.weapon == 1 && !g_layer);
    CHECK(CopyFileA(P("Sword 1.txt").c_str(), P("dropped.txt").c_str(), TRUE)); CHECK(Within(3000, [&] { look(); return g_ctp.list.n == 2; }));  // dropped in, no restart
    Order(CTO_RENAME, "dropped.txt", "From a friend"); CHECK(Within(3000, [&] { look(); return !File("From a friend.txt").empty() && File("dropped.txt").empty(); }));
    Order(CTO_DELETE, "From a friend.txt"); CHECK(Within(3000, [&] { look(); return File("From a friend.txt").empty() && g_ctp.list.n == 1; }));
    Codes();
    CHECK(Within(4000, Off));                                                                      // the page is closed: everything let go
    // right
    PlayIt(); CHECK(Phase() == CTP_READY && Within(2000, [] { Tick(0); return g_layer && g.view.play && !strncmp(g.view.sub, "0 / 2", 5); }));
    Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN); Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Phase() == CTP_DONE && g_play.done == 1); Sleep(60); CHECK(Stops() == 0);
    for (int i = 0; i < 170; ++i) Tick();
    CHECK(Phase() == CTP_READY);
    // the Input Display is where the list goes: beside it; where the player has put the list it stays
    CHECK(Within(500, [] { return g_lx == 1920 * 20 / 1000; }));
    { const int p[6] = {0, 172, 306, 325, 1920, 1080}; memcpy(g_panel, p, sizeof p); } CHECK(Within(1000, [] { return g_lx > 306 && g_lx < 350; }));
    g_panel[2] = 0; Sleep(400); CHECK(g_lx > 306);  // gone for a moment: the list does not jump back
    CHECK(g_see == 1.f); SetIni("Opacity", "50"); CHECK(Within(1500, [] { return g_see == .5f; })); SetIni("Opacity", "100"); CHECK(Within(1500, [] { return g_see == 1.f; }));
    g_panel[2] = 306; SetIni("X", "30"); CHECK(Within(1500, [] { return g_lx == 1920 * 30 / 1000; })); SetIni("X", "20"); CHECK(Within(1500, [] { return g_lx > 306; })); g_panel[2] = 0;
    // too early: back at once, the game goes on, and he can read what it was; always from step 1
    TooEarly(); CHECK(Phase() == CTP_READY && !Stops() && CtBkMuted());
    CHECK(Runs());
    CHECK(Again() && g_play.step == 0 && g_play.told == 2 && Within(500, [] { return g.view.bad && !strcmp(g.view.big, "Too early"); }));
    Begin(0x624D); CHECK(Phase() == CTP_READY && !g_play.other);  // the failed move, still going on
    Push(0x8000, 0x63AC, 0x4A8E, 400); CHECK(Phase() == CTP_READY && g_play.tries == 1);
    Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN && g_cheer.now && g_cheer.kind == CTC_GOOD && Within(500, [] { return g.view.r[0].mark == CTM_DONE && g.view.big[0] && !g.view.bad; }));
    Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Phase() == CTP_DONE && g_cheer.kind == CTC_FINISH && Within(500, [] { return g.view.gold != 0; }) && !Stops());
    Push(0x4000, 0x61CC, 0xFFFFFFFFu, 60); CHECK(Phase() == CTP_RUN && g_play.step == 1);  // again, right away
    Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Phase() == CTP_DONE && g_play.row == 2);
    TooEarly(); CHECK(Runs() && Again());
    AtOnce();
    // whatever ends it: the menu, the key, a load, online, the player gone, the mod off
    CHECK(Within(500, [] { return Phase() == CTP_READY; }));
    CHECK(Look()); g_menuOpen = 1; CHECK(Within(300, [] { return !Stops(); }) && g.mode == kPlay); g_menuOpen = 0; Sleep(60);
    CHECK(Look()); Press(); CHECK(Within(300, Off));
    // a standstill the game's thread began for "One by one" is not ended by the one that has nothing to show
    CHECK(!CtFreeze(CT_ONE_MS)); CtThawNow("test", false); CHECK(g_ctFz.held && g_ctFz.hold); CtThawNow("test"); CHECK(!g_ctFz.held && !g_ctFz.hold && !Stops());
    PlayIt(); CHECK(Look()); g_gsOn = N3GS_LOADING; CHECK(Within(300, Off)); g_gsOn = 0;
    PlayIt(); CHECK(Look()); g_modeObj[13] = 2; CHECK(Within(300, Off) && g_toast == "Combo Trials: not online and not in co-op");
    g_toast = ""; Order(CTO_PLAY, "Sword 1.txt"); CHECK(Within(1000, [] { return g_toast == "Combo Trials: not online and not in co-op"; }) && Off());
    Press(); CHECK(Off()); g_modeObj[13] = 0;                                                      // no recording there either
    PlayIt(); CHECK(Look()); g_slots[N3FR_PLAYER].valid = 0; Tick(); CHECK(Within(300, Off)); g_slots[N3FR_PLAYER].valid = 1;
    PlayIt(); CHECK(Look()); Order(CTO_STOP); CHECK(Within(300, Off));
    BackToStart();
    FirstFrame();
    // the setting: no freeze, the strip says it all the same
    SetIni("Freeze", "0"); Sleep(700); PlayIt(); TooEarly(); for (int i = 0; i < 20; ++i) { Tick(); CHECK(!Stops()); } CHECK(Again()); CHECK(!Stops() && Phase() == CTP_READY && g_play.step == 0 && g_play.told == 2); Order(CTO_STOP); CHECK(Within(300, Off)); SetIni("Freeze", "1"); Sleep(700);
    // the sounds: a tick, the low one, the tune; none when they are off or the game is not in front
    PlayIt(); { const long n = g_tones; Push(0x4000, 0x61CC); CHECK(Within(300, [&] { return g_tones == n + 1; }) && g_toneLen == CT_SND_HZ * 110 / 1000);
      Push(0x8000, 0x63AC, 0x4A8E, 870); CHECK(Within(300, [&] { return g_tones == n + 2; }) && g_toneLen == CT_SND_HZ * 900 / 1000);
      TooEarly(); CHECK(Within(300, [&] { return g_toneLen == CT_SND_HZ * 330 / 1000; }) && Within(4000, [] { return !Stops() && Phase() == CTP_READY; })); }
    { const long n = g_tones; const HWND w = g_front; g_front = nullptr; Push(0x4000, 0x61CC); Sleep(150); g_front = w; CHECK(g_tones == n); }
    SetIni("Sounds", "0"); Sleep(700); { const long n = g_tones; Push(0x4000, 0x61CC); Sleep(150); CHECK(g_tones == n); } Order(CTO_STOP); CHECK(Within(300, Off)); SetIni("Sounds", "1"); Sleep(700);
    // the last step needs no button and does not come: the trial is done, with the tune and the word
    { static CtTrial t; CtErr e = {}; char f[CT_FILE_NAME], why[200]; CHECK(CtLoad(g_set.dir, "Sword 1.txt", &t, &e)); memset(&t.s[1].press, 0, sizeof t.s[1].press); CHECK(CtSave(g_set.dir, &t, f, why, sizeof why));
      Order(CTO_PLAY, f); CHECK(Within(2000, [] { return g.mode == kPlay; }) && Ready()); Tick(); Tick(); Begin(0x6224); Push(0x4000, 0x61CC); g_pad = 0; const long n = g_tones; for (int i = 0; i < 100; ++i) Tick();
      CHECK(Phase() == CTP_DONE && g_cheer.now && g_cheer.kind == CTC_FINISH && Within(300, [&] { return g_tones > n && g_toneLen == CT_SND_HZ * 900 / 1000; })); Order(CTO_STOP); CHECK(Within(300, Off)); DeleteFileA(P(f).c_str()); }
    // no praise when it is turned off
    SetIni("Cheer", "0"); Sleep(700); PlayIt(); Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN && !g_cheer.now); Order(CTO_STOP); CHECK(Within(300, Off)); SetIni("Cheer", "1"); Sleep(700);
    // somebody else's request is not ours to take
    PlayIt(); CHECK(Look()); ++Stops(); Order(CTO_STOP); CHECK(Within(300, [] { return Stops() == 1; })); Stops() = 0; CHECK(Within(300, Off));
    // the mod's own thread is stuck: Windows' timer ends it
    CHECK(!CtFreeze() && Frozen()); CHECK(!Within(CT_GUARD_MS - 500, [] { return !Stops(); }, 1) && Within(1000, [] { return !Stops(); })); CtThawNow(""); CHECK(!Stops());
    // a file that is no trial
    { FILE* f = fopen(P("bad.txt").c_str(), "wb"); if (f) { fputs("hello", f); fclose(f); } } Order(CTO_PLAY, "bad.txt"); CHECK(Within(1000, [] { return g_toast == "Combo Trials: bad.txt does not work: not a line of a trial"; }) && Off()); DeleteFileA(P("bad.txt").c_str());
    // which button makes which input was kept, and the ini has nothing else
    char l[200]; GetPrivateProfileStringA("Learned", "Pad", "", l, sizeof l, g_set.ini); CHECK(strstr(l, "0:14") && strstr(l, "1:15"));
    PlayIt(); CHECK(Look()); g_flag = 0; Nioh3Mod_SetEnabled(0); CHECK(Within(500, [] { return Off() && !g_running; }));
}

// ---- "One by one": step 1 = X, step 2 = Y 900 ms later, kept 17 ms in the recording; so without a press it stands still 900 + 33 ms after step 1's at the latest.
// As measured in the game: a press more than 69 ms later than recorded makes no move any more
static double g_window = 69; static bool g_anim;  // g_anim = the move's frame goes on
static int g_dn[8]; static uint32_t g_yMove = 0x63AC; static double g_xAt;
static void Live(double ms = 16.7) {  // one frame, and what the game makes of the buttons it gets
    static bool was[8]; static double at; static uint32_t next;
    if (g_anim) *(float*)(g_ctrl + 0x60) = (float)((g_gms + (Stops() > 0 ? 0 : ms) - g_mv.t0) * .06);
    Tick(ms);
    for (int id : {0, 1, 4}) { const bool d = Down(id); if (d && !was[id]) { ++g_dn[id]; if (id != 1 || g_gms - g_xAt <= 900 + g_window || g_gms - g_xAt > 2000) next = id == 0 ? 0x61CC : id == 1 ? g_yMove : 0x624D; at = g_gms + 17; if (id == 0) g_xAt = g_gms; } was[id] = d; }
    if (next && g_gms >= at && Stops() <= 0) { const uint32_t a = next; next = 0; Begin(a, a == 0x63AC ? 0x4A8E : 0xFFFFFFFFu); }
}
static bool LiveUntil(bool (*f)(), int ms = 3000) { return Within(ms, [&] { if (!f()) Live(); return f(); }); }
static void Lives(double ms) { for (double e = g_gms + ms; g_gms < e && Stops() <= 0;) Live(); }
static bool Mine() { return *(uint64_t*)g_in0 == (uint64_t)&g_csh.vt[1]; }
static bool Holds() { return g_one.o.state == CTO1_HELD && Stops() == 1; }
static void One1() {  // idle, then step 1
    g_pad = 0; for (int i = 0; i < 40; ++i) Live();
    memset(g_dn, 0, sizeof g_dn); g_pad = 0x4000; Lives(100); g_pad = 0; Lives(50);
    CHECK(Phase() == CTP_RUN && g_dn[0] == 1 && Mine() && !Stops());
}
static bool Done1() { return LiveUntil([] { return Phase() == CTP_DONE; }); }
static bool Free1() { g_pad = 0; for (int i = 0; i < 4; ++i) Live(); return Clean() && !Stops() && !g_ctFz.hold; }
static bool Start1() { return LiveUntil([] { return Phase() == CTP_READY && !Stops(); }, 4000); }
static void OneByOne() {
    float* const p = Pos(); p[0] = 100; p[1] = 50; p[2] = 200; const HWND w = g_front; Seen() = 1; *(uint64_t*)(g_actor + 0x20) = (uint64_t)g_model;
    SetIni("Mode", "1"); Sleep(700); PlayIt(); Stand(); CHECK(g_one.want && !Mine() && Within(500, [] { return !strcmp(g.view.mode, "One by one"); }));
    for (int real : {1, 0}) {
        g_stillAsks = real != 0;
        // a wrong first move: the game gets it, nothing stands still, the trial waits
        g_pad = 0; Lives(600); memset(g_dn, 0, sizeof g_dn); g_pad = 0x8000; Lives(100); g_pad = 0; for (int i = 0; i < 120; ++i) Live(); Sleep(50); CHECK(g_dn[1] == 1 && Phase() == CTP_READY && !Stops() && !Mine() && !g_play.tries);
        // all right: it never stands still, and the game has its own object back
        One1(); Lives(740); g_pad = 0x8000; CHECK(Done1() && g_dn[1] == 1 && !Stops() && g_one.o.helped == 0 && Free1()); Lives(2700);
        // nothing pressed: it stands still while the move can still come; the needed move and the seconds are on the strip
        One1(); CHECK(LiveUntil(Holds)); CHECK(g_gms - g_xAt >= 899 && g_gms - g_xAt < 940 && Phase() == CTP_RUN);
        CHECK(Within(500, [] { return !strcmp(g.view.big, "Too late") && g.view.r[1].mark == CTM_HOLD && !strcmp(g.view.sub, "Now: Mid Strong 9") && strstr(g.view.ms, " s"); }));
        { const double t = g_gms; for (int i = 0; i < 20; ++i) Live(); CHECK(g_gms == t); g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); })); Live(); CHECK(g_dn[1] == 1 && g_gms - t < 17); }  // the game's first look at the buttons has it
        CHECK(Done1() && g_play.tries == 0 && Free1()); Lives(2700);
        // wrong in the middle: the game never gets it; it stands still when the step is due; a wrong one there changes nothing; still held at the end it stays away until it is let go
        One1(); Lives(150); g_pad = 0x1000; Lives(60); CHECK(!g_dn[4] && !Stops() && g_one.o.state == CTO1_WRONG && Within(500, [] { return !strcmp(g.view.big, "Wrong move") && g.view.r[1].has; }));
        CHECK(LiveUntil(Holds) && fabs(g_gms - g_xAt - 900) < 40); g_pad = 0; for (int i = 0; i < 4; ++i) { Live(); Sleep(20); } g_pad = 0x1000; for (int i = 0; i < 6; ++i) { Live(); Sleep(20); } CHECK(LiveUntil(Holds) && !g_dn[4]);
        g_pad = 0x9000; CHECK(Within(400, [] { return !Stops(); }) && Done1() && g_dn[1] == 1 && !g_dn[4]); g_pad = 0x1000; for (int i = 0; i < 20; ++i) Live(); CHECK(!g_dn[4] && Mine());
        CHECK(Free1()); g_pad = 0x1000; Live(); CHECK(g_dn[4] == 1); g_pad = 0; Lives(2700);
        // wrong, and right in time: no standstill at all
        const int stood = g_one.o.helped; One1(); Lives(150); g_pad = 0x1000; Lives(60); g_pad = 0; Lives(520); g_pad = 0x8000; CHECK(Done1() && !g_dn[4] && g_dn[1] == 1 && !Stops() && g_one.o.helped == stood && Free1()); Lives(2700);
        // the right one much too early: kept back, and due it stands still
        One1(); Lives(150); g_pad = 0x8000; Lives(60); CHECK(!g_dn[1] && g_one.o.verdict == CTV_EARLY); CHECK(LiveUntil(Holds)); g_pad = 0; for (int i = 0; i < 3; ++i) { Live(); Sleep(20); } g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); }) && Done1() && g_dn[1] == 1 && Free1()); Lives(2700);
        // the pad is read while it stands still: the button is down before time runs again, and still the game sees it go down, once
        g_stillAsks = true;
        One1(); CHECK(LiveUntil(Holds)); g_pad = 0x8000; PadRead(); memcpy(g_padWas, g_real, 32); CHECK(Within(400, [] { return !Stops(); })); Live();
        { const uint8_t* e = g_in0 + 0x9B0; e += *(const uint32_t*)(e + 0x600) * 0x60; CHECK(*(const uint64_t*)e == 2 && *(const uint64_t*)(e + 0x20) == 2); } CHECK(Done1() && g_dn[1] == 1 && Free1()); Lives(2700); g_stillAsks = false;
        // the game's own window ends 17 ms after the recorded time: it stands still before that
        g_anim = true; One1(); int16_t& ends = *(int16_t*)(*(uint8_t**)(g_action + g_offs.row) + 0x102); const int16_t was = ends; ends = 54;
        CHECK(LiveUntil(Holds)); CHECK(g_gms - g_xAt >= 880 && g_gms - g_xAt < 902); g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); }) && Done1() && g_dn[1] == 1 && Free1()); ends = was; Lives(2700); g_anim = false;
        // only tapped: down for a moment all the same, and not for ever
        One1(); CHECK(LiveUntil(Holds)); Sleep(60); g_pad = 0x8000; Within(400, [] { return !Stops(); }); g_pad = 0; CHECK(Done1() && g_dn[1] == 1); Lives(80); CHECK(!Down(1) && Free1()); Lives(2700);
        // nobody knows yet what the button does: the game says it. A wrong one: it stands still again; the right one goes through
        g_window = 1e9;  // each question takes a frame or two
        One1(); CHECK(LiveUntil(Holds)); { AcquireSRWLockExclusive(&g_lock); g_map[0].votes[1] = 0; g_map[0].votes[4] = 0; ReleaseSRWLockExclusive(&g_lock); } Sleep(60); g_pad = 0x1000; CHECK(Within(400, [] { return !Stops(); }) && LiveUntil(Holds) && !g_dn[4]);
        g_pad = 0; Sleep(60); Live(); { AcquireSRWLockExclusive(&g_lock); g_map[0].votes[1] = g_map[0].votes[4] = 0; ReleaseSRWLockExclusive(&g_lock); } g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); }) && Done1() && g_dn[1] == 1 && !g_dn[4] && Free1()); Lives(2700);
        g_window = 69;
        // the limit: back to the start
        int n = g_puts; One1(); p[0] = 400; CHECK(LiveUntil(Holds)); { const ULONGLONG t = GetTickCount64(); CHECK(Within(CT_ONE_MS, [] { Live(); return !Stops(); }, 2)); const ULONGLONG d = GetTickCount64() - t; CHECK(d > CT_ONE_MS - 300 && d < CT_ONE_MS + 600); }
        CHECK(Start1() && g_puts == n + 1 && p[0] == 100 && g_play.tries == 1 && Free1()); g_play.tries = 0; g.tries = 0;
        // hit while it stands still, and while the trial runs: back to the start, no long look
        for (int k = 0; k < 2; ++k) { n = g_puts; One1(); p[0] = 400; if (k) CHECK(LiveUntil(Holds)); Hp() = 900; { const ULONGLONG t = GetTickCount64(); CHECK(Start1() && GetTickCount64() - t < 1200); } CHECK(g_puts == n + 1); CHECK(g_play.verdict == CTV_HIT); if (g_puts != n + 1 || g_play.verdict != CTV_HIT) printf("  hit %d: puts %d, %s\n", k, g_puts - n, k_ct_verdict[g_play.verdict]); CHECK(Free1()); Hp() = 1000; g_play.tries = 0; g.tries = 0; }
        // a menu, its button, another window, the setting: time runs, every button is his, the trial starts over where he is. Polled(): the mod's thread has seen that it is over
        for (int k = 0; k < 5; ++k) {
            n = g_puts; p[0] = 100; One1(); CHECK(LiveUntil(Holds));
            if (k == 0) g_menuOpen = 1; if (k == 1) g_gsOn = N3GS_MENU; if (k == 2) g_pad = 0x10; if (k == 3) g_front = nullptr; if (k == 4) SetIni("Mode", "0");
            CHECK(Within(800, [] { return !Stops() && Phase() == CTP_READY; })); Live(); CHECK(!Mine()); g_pad |= 0x1000; Live(); CHECK(g_dn[4] == 1); g_pad = 0; Live();
            g_menuOpen = 0; g_gsOn = 0; g_front = w; if (k == 4) { SetIni("Mode", "1"); Sleep(700); } Polled(); CHECK(g_puts == n && g.mode == kPlay && Free1());
        }
        // in a menu while the trial runs: his buttons are for the menu
        One1(); g_gsOn = N3GS_MENU; Polled(); Live(); g_pad = 0x1000; Live(); CHECK(g_dn[4] == 1 && Phase() == CTP_READY); g_gsOn = 0; Polled(); CHECK(Free1());
        // what ends the trial ends this, without another frame of the game
        for (int k = 0; k < 4; ++k) {
            One1(); CHECK(LiveUntil(Holds)); if (k == 0) g_gsOn = N3GS_LOADING; if (k == 1) g_modeObj[13] = 2; if (k == 2) Order(CTO_STOP); if (k == 3) { g_flag = 0; Nioh3Mod_SetEnabled(0); }
            CHECK(Within(500, [k] { return k == 3 ? !g_running && !Stops() : Off(); }) && !Mine() && !g_csh.obj); g_gsOn = 0; g_modeObj[13] = 0;
            if (k == 3) { g_flag = 1; Nioh3Mod_SetEnabled(1); Polled(); } g_pad = 0; Tick(); CHECK(Clean()); PlayIt(); Stand();
        }
        // the right button, but the game makes another move of it: a mistake as in Full, and back
        n = g_puts; g_yMove = 0x624D; One1(); CHECK(LiveUntil(Holds)); Sleep(60); g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); }) && LiveUntil([] { return Phase() == CTP_FAIL; })); { const ULONGLONG t = GetTickCount64(); CHECK(Within(500, Frozen) && g_puts == n && !g_ctFz.hold); CHECK(Start1() && g_puts == n + 1 && GetTickCount64() - t > CT_FREEZE_MS - 200); CHECK(!CtBkMuted() && Free1()); } g_yMove = 0x63AC; g_play.tries = 0; g.tries = 0;
        // the frames stop coming: the game's own look at the buttons gets everything
        One1(); Sleep(CSH_FEED_MS + 100); g_pad = 0x1000; GameInput(); CHECK(Down(4)); g_pad = 0; GameInput(); Order(CTO_STOP); CHECK(Within(500, Off)); Tick(); PlayIt(); Stand();
    }
    Within(3000, [] { return Said("the trial was started over"); }); CHECK(Said("at step 2, recorded 900 ms after the step before, kept 17 ms by the game, now 9") && Said("the right press CONNECTED") && Said("the right press did NOT connect: Wrong move, another move came") && Said("no right press came: Too late") && Said("the trial was started over"));
    // "Show me" is the same in both; then it is his turn, one by one
    g_stillAsks = true; Order(CTO_STOP); CHECK(Within(500, Off)); ShowIt(); CHECK(ShowUntil(CSH_OFF, 9000) && Clean() && Within(500, [] { return g_toast == "Combo Trials: now you"; })); One1(); CHECK(LiveUntil(Holds)); Sleep(60); g_pad = 0x8000; CHECK(Within(400, [] { return !Stops(); }) && Done1() && Free1());
    Order(CTO_STOP); CHECK(Within(500, Off));
    // the game's input is not as known: this trial is played as Full, and nothing is kept back
    { const uintptr_t u = g_csh.bitsAt; g_csh.from = 0; g_csh.bitsAt = 0; PlayIt(); Stand(); Push(0x4000, 0x61CC); CHECK(Phase() == CTP_RUN && !Mine() && g_one.odd); g_pad = 0; for (int i = 0; i < 110 && Phase() == CTP_RUN; ++i) Tick(); CHECK(Phase() == CTP_FAIL || g_play.told); g_csh.bitsAt = u; }
    Order(CTO_STOP); CHECK(Within(500, Off));
}

static DWORD WINAPI Watchdog(void*) { for (int at = 0, same = 0; same < 60; Sleep(1000)) { if (g_line == at) ++same; else { at = g_line; same = 0; } } printf("FAIL: nothing new for a minute at line %d\n", g_line); TerminateProcess(GetCurrentProcess(), 9); return 0; }
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {  // each case is a process of its own: the mod starts once
        int bad = 0;
        for (const char* c : {"normal", "press", "play", "show", "ghost", "one", "trips", "nooverlay", "refused", "noframes", "otherframes", "nofolder", "off", "nocore"}) bad += system((std::string("\"\"") + argv[0] + "\" " + c + "\"").c_str()) != 0;
        Sleep(200);
        char log[MAX_PATH]; GetModuleFileNameA(nullptr, log, sizeof log); snprintf(strrchr(log, (char)92), 30, "\\Nioh3ComboTrials.log"); if (!bad) DeleteFileA(log);
        printf("ct_mod_test: %s\n", bad ? "FAILED" : "all cases passed");
        return bad != 0;
    }
    const std::string c = argv[1];
    CreateThread(nullptr, 0, Watchdog, nullptr, 0, nullptr);
    { char p[MAX_PATH]; GetModuleFileNameA(nullptr, p, sizeof p); snprintf(strrchr(p, (char)92), 30, "\\Nioh3ComboTrials.log"); WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExA(p, GetFileExInfoStandard, &d)) g_logFrom = d.nFileSizeLow; }
    DllMain(GetModuleHandleA(nullptr), DLL_PROCESS_ATTACH, nullptr);
    char ini[MAX_PATH]; OwnIniPath((const void*)&Run, "Nioh3ComboTrials.ini", ini);
    DeleteFileA(ini);
    WritePrivateProfileStringA("ComboTrials", "Record", "1", ini);
    MakeTable(); MakeInput(); t_manager = (uint64_t)g_mgr; t_mode = (uint64_t)g_modeObj;
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CtTestGame"; RegisterClassW(&wc);
    g_front = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, -9000, -9000, 1920, 1080, nullptr, nullptr, wc.hInstance, nullptr);
    g_frames.hdr = N3SvcHeader{sizeof g_frames, N3_FRAMES_VERSION}; g_frames.fp_stride = sizeof(FmSlot); g_frames.caps_now = FrCaps; g_frames.need = FrNeed;
    g_frames.feed_add = FrAdd; g_frames.feed_remove = FrDel; g_frames.fp = g_slots; g_frames.gms = &g_gms; g_frames.frame = &g_frame;
    g_overlay.hdr = N3SvcHeader{sizeof g_overlay, N3_OVERLAY_VERSION}; g_overlay.layer_set = OvSet; g_overlay.layer_hide = OvHide; g_overlay.layer_live = OvLive; g_overlay.toast = OvToast; g_overlay.panel_at = OvPanel;
    g_mstate.hdr = N3SvcHeader{sizeof g_mstate, N3_MENUSTATE_VERSION}; g_mstate.overlay_hide = MsHide; g_mstate.menu_open = MsOpen; g_mstate.button_style = MsStyle;
    g_gstate.hdr = N3SvcHeader{sizeof g_gstate, N3_GAMESTATE_VERSION}; g_gstate.get = GsGet;
    g_api.version = NIOH3_CORE_API_VERSION; g_api.size = sizeof g_api; g_api.svc_get = CGet; g_api.svc_acquire = CAcq; g_api.svc_release = CRel; g_api.svc_publish = CPub; g_api.mod_flag = CFlag; g_api.ctx_get = CCtx; g_api.tick_add = CTick;
    g_slots[N3FR_PLAYER].valid = 1; g_slots[N3FR_PLAYER].run.act = AO_ACT_NONE; g_slots[N3FR_PLAYER].ctrl = (uint64_t)g_ctrl;

    g_tripsSvc.hdr = N3SvcHeader{sizeof g_tripsSvc, N3_TRIPS_VERSION}; g_tripsSvc.try_begin = TrBegin; g_tripsSvc.try_again = TrAgain; g_tripsSvc.try_end = TrEnd; g_tripsSvc.saves_hold = TrSaves; g_tripsSvc.last_refusal = TrWhy;
    if (c == "trips" || c == "play" || c == "show") g_has[4] = true;
    if (c == "nooverlay") g_has[1] = g_has[2] = g_has[3] = false;
    if (c == "refused") g_accept = 0;  // an overlay from before this mod
    if (c == "noframes") g_has[0] = false;
    if (c == "otherframes") g_frames.fp_stride = sizeof(FmSlot) + 8;
    if (c == "off") g_flag = 0;
    CHECK(Nioh3Mod_Init(c == "nocore" ? nullptr : &g_api) == 7);
    NoFiles();
    if (c != "off" && c != "nocore") CHECK(Within(3000, [] { return g_polls > 2; }));  // the mod knows its key: a press before that is none
    if (c == "normal") Normal();
    if (c == "press") Pressing();
    if (c == "play") Playing();
    if (c == "show") { MakeSword1(); g_slots[N3FR_PLAYER].run.act = AO_ACT_NONE; ShowMe(); }
    if (c == "ghost") Ghosts();
    if (c == "trips") { MakeSword1(); Service(); HisSave(); }
    if (c == "one") { MakeSword1(); OneByOne(); }
    if (c == "nooverlay" || c == "refused") {
        Press(); CHECK(Ready()); Combo();
        CHECK(Within(2000, [] { return g.pic.wnd && g.pic.wndUp; }) && !g_layer);
        Press(); CHECK(Within(1000, [] { return g.saved; })); Good(File(1), 3);
        CHECK(Within(7000, Off));
    }
    if (c == "nooverlay") { CHECK(Within(2000, [] { return Said("the Menu tool is missing or off (Mods\\Tools\\Menu, service 'overlay')"); }) && Said("service 'menustate')") && Said("the GameState tool is missing or off") && !Said("the Frames tool") && Said("codes: the Menu tool is missing or older")); }
    if (c == "noframes" || c == "otherframes") {
        // the page is opened: it is in the log and on the page, and its buttons say so instead of doing nothing
        static N3PkLine lines[300]; static N3PkSink sink = {lines, 0, 300};
        CHECK(Within(3000, [] { sink.n = 0; CtpRows(&g_ctpKit, CTPG_ROOT, &sink); return g_ctp.no && strstr(lines[2].text, "Frames tool"); }));
        CHECK(Within(2000, [&] { return Said(c == "noframes" ? "the Frames tool is missing or off (Mods\\Tools\\Frames, service 'frames')" : "the Frames tool is of another version"); }) && !Said("GameState tool is missing"));
        CHECK(Within(4000, Off));
        Press(); CHECK(Within(5000, [] { return g.mode == kIdle; }) && Within(1000, Off) && Row() == 0 && g_toast == "Combo Trials: the Frames tool (Mods\\Tools\\Frames) is missing");
    }
    if (c == "nofolder") {  // something else is where the folder should be: said, nothing lost elsewhere
        FILE* f = fopen(g_set.dir, "wb"); CHECK(f); if (f) fclose(f);
        Press(); CHECK(Ready()); Combo(); Press();
        CHECK(Within(1000, Off) && g_toast == "Combo Trials: the trial could not be saved, the log says why");
        DeleteFileA(g_set.dir);
    }
    if (c == "off") { Sleep(200); CHECK(Off() && !g_running); }
    if (c == "nocore") { Sleep(300); CHECK(Off()); }
    NoFiles();
    DeleteFileA(ini);
    printf("%s: %d checks, %d failed\n", c.c_str(), g_checks, g_fail);
    return g_fail != 0;
}
