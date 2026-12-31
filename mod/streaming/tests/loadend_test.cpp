// loadend_test.cpp - ShortLoadEnd (loadend_calc.h, callswap.h): the bytes and times it checks, and the changed place run for real on a
// stand-in with the game's bytes. No game.
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <initializer_list>
#include "../../shared/callswap.h"
#include "../loadend_calc.h"

using namespace loadend;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static bool g_games = true, g_online = false;
static bool Game() { return g_games; }
static bool (*g_long)() = nullptr;
static bool OnChoice() { return LongWait(g_long(), g_online); }

int main() {
    CHECK(LongWait(true, true) && !LongWait(true, false) && !LongWait(false, true) && !LongWait(false, false));
    uint8_t* code = (uint8_t*)VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!code) return 1;
    // float wait(): sub rsp,28h ; the place ; add rsp,28h ; ret
    const uint8_t body[] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x74, 0x0A, 0xF3, 0x0F, 0x10, 0x05, 0, 0, 0, 0,
                            0xEB, 0x08, 0xF3, 0x0F, 0x10, 0x05, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
    memcpy(code, body, sizeof body);
    uint8_t* at = code + 4;
    float* times = (float*)(code + 0x800);
    times[0] = 100.0f;
    times[1] = 30.0f;
    const auto disp = [](uint8_t* field, const void* to) { const int32_t d = (int32_t)((const uint8_t*)to - (field + 4)); memcpy(field, &d, 4); };
    disp(at + kLongAt + 4, &times[0]);
    disp(at + kShortAt + 4, &times[1]);
    codepatch::WriteRelay(code + 0x400, (void*)&Game);
    disp(at + 1, code + 0x400);
    CHECK(BytesOk(at) && Operand(at + kLongAt) == (uint8_t*)&times[0] && Operand(at + kShortAt) == (uint8_t*)&times[1]);
    CHECK(TimesOk(Operand(at + kLongAt), Operand(at + kShortAt)) && !TimesOk(Operand(at + kShortAt), Operand(at + kLongAt)));
    for (const int i : {0, 5, 6, 7, 8, 9, 10, 11, 12, 17, 18, 19, 20, 21, 22}) {
        at[i] ^= 0x10;
        CHECK(!BytesOk(at));
        at[i] ^= 0x10;
    }
    const auto wait = (float (*)())(void*)code;
    CHECK(wait() == 100.0f);
    g_games = false;
    CHECK(wait() == 30.0f);
    g_games = true;

    g_long = (bool (*)())(void*)callswap::Target(at);
    CHECK((uint8_t*)(void*)g_long == code + 0x400);
    uint8_t bytes[5];
    CHECK(callswap::Bytes((uintptr_t)code, (uintptr_t)code + 0x2000, at, (void*)&OnChoice, bytes));
    memcpy(at, bytes, 5);
    FlushInstructionCache(GetCurrentProcess(), code, 0x2000);
    CHECK(BytesOk(at));  // still the same shape
    CHECK(wait() == 30.0f);
    g_online = true;
    CHECK(wait() == 100.0f);
    g_games = false;
    CHECK(wait() == 30.0f);
    std::printf(g_fail ? "loadend_test: %d FAILED\n" : "loadend_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
