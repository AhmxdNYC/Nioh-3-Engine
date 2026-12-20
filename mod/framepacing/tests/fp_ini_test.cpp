// fp_ini_test.cpp - fp_ini_calc.h: the default flips of the move out of Nioh3EngineFix.ini, the integer check, and that the key
// list covers every [Section] Key the Frame Pacing sources read (argv[1] = mod/framepacing).
#define _CRT_SECURE_NO_WARNINGS
#include "../fp_ini_calc.h"

#include <cstdio>
#include <cstring>
#include <string>

static int g_fail = 0, g_pass = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (c) ++g_pass;                                            \
        else { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

static bool Listed(const std::string& sec, const std::string& key) {
    for (const fpini::Key& k : fpini::kKeys)
        if (sec == k.section && key == k.key) return true;
    return false;
}

int main(int argc, char** argv) {
    using fpini::FlipOnMove;
    const fpini::Stamps none{0, 0, 0}, all{1, 1, 1};
    CHECK(FlipOnMove("FileLoadPrio", 0, none) == 1);
    CHECK(FlipOnMove("FileLoadPrio", 0, all) == 0);  // a manual 0 after the stamp sticks
    CHECK(FlipOnMove("PollFix", 0, none) == 1 && FlipOnMove("PollFix", 0, {1, 1, 0}) == 0);
    CHECK(FlipOnMove("FileLoadPoll_MaxCpus", 6, none) == 8 && FlipOnMove("FileLoadPoll_MaxCpus", 4, none) == 4);
    CHECK(FlipOnMove("FileLoadPrio_Stream", 0, none) == 1 && FlipOnMove("FileLoadPrio_Stream", 0, all) == 0);
    CHECK(FlipOnMove("TR", 0, none) == 0 && FlipOnMove("RTP", 2, none) == 2 && FlipOnMove(nullptr, 3, none) == 3);
    int v = 0;
    CHECK(fpini::IsInt("25", &v) && v == 25);
    CHECK(fpini::IsInt("-1", &v) && v == -1);
    CHECK(!fpini::IsInt("", &v) && !fpini::IsInt("1 ; x", &v) && !fpini::IsInt("abc", &v));
    int shared = 0;
    for (const fpini::Key& k : fpini::kKeys) shared += k.shared;
    CHECK(shared == 2);

    if (argc > 1) {  // every L"<Section>", L"<Key>" pair in the sources is listed
        static const char* const kFiles[] = {"aitimer120.cpp", "frameoverlap.cpp", "fullrate120.cpp", "groupthink120.cpp", "pmode.cpp",
                                             "rnt.cpp", "thrsched.cpp", "thrsched_flp.cpp", "thrsched_fpw.cpp", "thrsched_rtp.cpp",
                                             "timerres.cpp"};
        static const char* const kSecs[] = {"Debug", "General", "GpuOpt", "Latency", "Patches", "Profiler", "Report", "Tuning"};
        int pairs = 0;
        for (const char* f : kFiles) {
            const std::string path = std::string(argv[1]) + "/" + f;
            FILE* fp = fopen(path.c_str(), "rb");
            CHECK(fp != nullptr);
            if (!fp) continue;
            std::string t;
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof buf, fp)) > 0) t.append(buf, n);
            fclose(fp);
            for (const char* s : kSecs) {
                const std::string pat = std::string("L\"") + s + "\", L\"";
                for (size_t at = t.find(pat); at != std::string::npos; at = t.find(pat, at + 1)) {
                    const size_t k0 = at + pat.size(), k1 = t.find('"', k0);
                    const std::string key = t.substr(k0, k1 - k0);
                    ++pairs;
                    if (!Listed(s, key)) {
                        ++g_fail;
                        printf("FAIL %s reads [%s] %s, not in fpini::kKeys\n", f, s, key.c_str());
                    }
                }
            }
        }
        CHECK(pairs > 30);
    }
    printf("fp_ini_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
