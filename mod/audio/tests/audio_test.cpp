// audio_test.cpp - Offline unit tests for audio_mods.h, page.Audio (page_kit), and Nioh3Audio.dll load/init.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "../../n3engine/src/core_api.h"
#include "../audio_mods.h"
#include "../audio_page.h"
#include "../audio_tracks.h"

namespace fs = std::filesystem;

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t g_played = 0;
static int g_stopped = 0, g_stung = 0;
static bool FakePlay(uint32_t h) { g_played = h; return true; }
static bool FakeStop() { ++g_stopped; g_played = 0; return true; }
static bool FakeSting() { ++g_stung; return true; }
static uint32_t FakeCur() { return g_played; }
static bool FakeReady() { return true; }

static void WriteText(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f.write(s.data(), (std::streamsize)s.size());
}

static int FindLineContaining(const N3PageProvider* p, uint64_t sess, uint64_t gen, const char* needle) {
    N3PageLine lines[64]{};
    uint32_t total = 0;
    if (p->copy_lines(sess, gen, 0, 64, lines, (uint32_t)sizeof(N3PageLine), &total) != N3PG_OK) return -1;
    for (uint32_t i = 0; i < total && i < 64; ++i) {
        if (std::strstr(lines[i].row.text, needle)) return (int)i;
    }
    return -1;
}

int main(int argc, char** argv) {
    // 1. Offline audio_mods.h scan, manifest.ini + mod.json metadata, clash detection, toggle On/Off
    fs::path tmp = fs::temp_directory_path() / ("nioh3-audio-test-" + std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "mods" / "CombatAudio");
    fs::create_directories(tmp / "mods" / "BossMusicPack");
    WriteText(tmp / "mods" / "CombatAudio" / "0x946059b5.srsa", "ASRS0000FAKE");
    WriteText(tmp / "mods" / "CombatAudio" / "manifest.ini",
              "[Mod]\nDisplayName=Combat Audio Overhaul\nAuthor=Shadow78\nVersion=1.2\nDescription=Sharper parry tones\n");
    WriteText(tmp / "mods" / "BossMusicPack" / "946059B5.SRSA", "ASRS0000SECOND");
    WriteText(tmp / "mods" / "BossMusicPack" / "mod.json",
              "{\"mod_name\":\"Boss Music Pack\",\"author\":\"Tester\",\"version\":\"2.0\"}");

    auto st = audiomod::ScanAudioMods(tmp.wstring());
    CHECK(!st.hasLooseLoader);
    CHECK(st.mods.size() == 2);
    CHECK(st.mods[0].displayName == "Boss Music Pack" && st.mods[0].author == "Tester" && st.mods[0].enabled);
    CHECK(st.mods[1].displayName == "Combat Audio Overhaul" && st.mods[1].author == "Shadow78" && st.mods[1].enabled);
    CHECK(!st.mods[0].clashWith.empty() && !st.mods[1].clashWith.empty());

    WriteText(tmp / "plugins" / "LooseFileLoader.dll", "MZ");
    bool nowOn = true;
    CHECK(audiomod::ToggleAudioModFolder(tmp.wstring(), L"CombatAudio", nowOn) && !nowOn);
    CHECK(fs::exists(tmp / "mods" / "CombatAudio" / "0x946059b5.srsa.shrine-off"));
    st = audiomod::ScanAudioMods(tmp.wstring());
    CHECK(st.hasLooseLoader);
    CHECK(st.mods[0].clashWith.empty());  // clash gone once sibling is toggled Off
    CHECK(audiomod::ToggleAudioModFolder(tmp.wstring(), L"CombatAudio", nowOn) && nowOn);
    CHECK(fs::exists(tmp / "mods" / "CombatAudio" / "0x946059b5.srsa"));

    // 2. page.Audio provider tests: Jukebox live play, victory sting, stop, and mod toggle
    volatile long flag = 1;
    audiopage::HostOps ops{FakePlay, FakeStop, FakeSting, FakeCur, FakeReady};
    audiopage::Init(&flag, tmp.wstring(), ops);
    const N3PageProvider* p = audiopage::Provider();
    CHECK(p != nullptr);
    uint64_t sess = 0;
    CHECK(p->attach(1, &sess) == N3PG_OK);
    N3PageSnapshot snap{};
    snap.size = (uint32_t)sizeof snap;
    snap.version = N3PAGES_SNAPSHOT_VERSION;
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_OPEN) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(FindLineContaining(p, sess, snap.generation, "Audio") >= 0);
    CHECK(FindLineContaining(p, sess, snap.generation, "Combat Audio Overhaul") >= 0);

    // Enter Live Boss Music Jukebox (row 0)
    CHECK(p->post(sess, snap.generation, N3PG_ACCEPT) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(FindLineContaining(p, sess, snap.generation, "Live Boss Music") >= 0);
    // Move down past Restore (0), Victory sting (1) -> first boss track (2) and press Accept
    CHECK(p->post(sess, snap.generation, N3PG_DOWN) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_ACCEPT) == N3PG_OK);  // Victory sting!
    CHECK(g_stung == 1);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_DOWN) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_ACCEPT) == N3PG_OK);  // Play first boss track!
    CHECK(g_played == audiomod::kBossTracks[0].hash);
    // Back -> StopBossBGM
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_BACK) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_DOWN) == N3PG_OK);
    CHECK(p->copy_snapshot(sess, &snap, (uint32_t)sizeof snap) == N3PG_OK);
    CHECK(p->post(sess, snap.generation, N3PG_ACCEPT) == N3PG_OK);
    CHECK(g_stopped == 1 && g_played == 0);
    CHECK(p->detach(sess) == N3PG_OK);

    // 3. DLL load + oldcore init smoke test
    if (argc > 1) {
        HMODULE h = LoadLibraryA(argv[1]);
        CHECK(h != nullptr);
        if (h) {
            using InitFn = int (*)(const Nioh3CoreApi*);
            auto init = reinterpret_cast<InitFn>(GetProcAddress(h, "Nioh3Mod_Init"));
            CHECK(init != nullptr);
            if (init) {
                Nioh3CoreApi oldCore{};
                oldCore.version = 2;
                CHECK(init(&oldCore) == 0);
            }
            FreeLibrary(h);
        }
    }

    fs::remove_all(tmp, ec);
    std::printf("audio_test: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
