// new_code_targets_test.cpp - the new code BuildRepl makes for each patches.json "bytes" site, on one game image. Not a game test.
// run_new_code_targets_test.py pastes ef_patch.cpp's BuildRepl at the marker and reads what is printed: "<id> <hex>" or "<id> refused".
//   new_code_targets_test.exe <Nioh3.dump.exe> <id>=<address, hex> ...
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "patches_gen.h"

struct Item { const gen::Site* s = nullptr; uint8_t* addr = nullptr; std::vector<uint8_t> repl; };
struct NearData { double ticks120, ticks60; uint32_t r1Timeout; };
static uint8_t g_nearPage[4096];
static uint8_t* g_near = g_nearPage;
static int g_lcCapWanted = 16;
static void* TargetFn(gen::Target) { return g_nearPage; }
static uint8_t* Trampoline(gen::Target) { return g_nearPage; }
static bool Rel32(const uint8_t* next, const void* target, int32_t* out) {
    const intptr_t d = (const uint8_t*)target - next;
    *out = (int32_t)d;
    return d == *out;
}
// BUILDREPL

int main(int argc, char** argv) {
    FILE* f = argc > 2 ? fopen(argv[1], "rb") : nullptr;
    if (!f) return 2;
    _fseeki64(f, 0, SEEK_END);
    std::vector<uint8_t> img((size_t)_ftelli64(f));
    rewind(f);
    const bool all = fread(img.data(), 1, img.size(), f) == img.size();
    fclose(f);
    if (!all) return 2;
    for (int i = 2; i < argc; ++i) {
        const char* eq = strchr(argv[i], '=');
        for (const gen::Site& s : gen::kSites) {
            if (!eq || strlen(s.id) != (size_t)(eq - argv[i]) || strncmp(s.id, argv[i], strlen(s.id))) continue;
            Item it;
            it.s = &s;
            it.addr = img.data() + strtoul(eq + 1, nullptr, 16);
            printf("%s ", s.id);
            if (!BuildRepl(it)) printf("refused");
            else for (uint8_t b : it.repl) printf("%02X", b);
            printf("\n");
        }
    }
    return 0;
}
