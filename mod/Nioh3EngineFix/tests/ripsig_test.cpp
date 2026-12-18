// GH #331: offline check of ripsig::Match / TargetOk with the real menu / control-off signatures (src/menu/engine_stopflags.h)
// against the decrypted game dumps: 3.00.02 (the Steam build, where the byte-exact check failed and hold-to-repeat in
// time-running game menus stopped) and 3.00.01. Unit checks always run; the dump checks run when the dumps are present.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../src/menu/ripsig.h"
#include "../src/menu/engine_stopflags.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(x) do { if (x) ++g_pass; else { ++g_fail; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Img {
    std::vector<uint8_t> b;
    struct Sec { char name[9]; uint32_t va, vs, ro, rs; };
    std::vector<Sec> secs;
    bool Load(const char* p) {
        FILE* f = nullptr;
        if (fopen_s(&f, p, "rb") || !f) return false;
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        b.resize((size_t)n);
        const size_t got = fread(b.data(), 1, b.size(), f);
        fclose(f);
        if (got != b.size() || n < 0x400) return false;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b.data());
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b.data() + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            Sec x{};
            memcpy(x.name, s[i].Name, 8);
            x.va = s[i].VirtualAddress; x.vs = s[i].Misc.VirtualSize; x.ro = s[i].PointerToRawData; x.rs = s[i].SizeOfRawData;
            secs.push_back(x);
        }
        return true;
    }
    const uint8_t* At(uint32_t rva) const {
        for (const Sec& s : secs)
            if (rva >= s.va && rva < s.va + s.rs) return b.data() + s.ro + (rva - s.va);
        return nullptr;
    }
    bool Data(uint32_t& lo, uint32_t& hi) const {
        for (const Sec& s : secs)
            if (!strcmp(s.name, ".data")) { lo = s.va; hi = s.va + s.vs; return true; }
        return false;
    }
};

// rva of the instruction in the dump -> rva the disp32 points at (computed in rva space, the dump is not mapped)
static bool SigAt(const Img& im, uint32_t rva, const uint8_t* expect, size_t n, size_t disp, uint32_t& tgt) {
    const uint8_t* p = im.At(rva);
    if (!p) return false;
    uintptr_t t = 0;
    if (!ripsig::Match(p, expect, n, disp, disp + 4, t)) return false;
    tgt = (uint32_t)(rva + (t - (uintptr_t)p));
    return true;
}

int main() {
    using namespace ripsig;
    // unit: only the disp32 may differ; the target follows the disp32
    const uint8_t ref[] = {0x48, 0x8B, 0x0D, 0x11, 0x22, 0x33, 0x04, 0xB2, 0x0C, 0x84, 0xC0};
    uint8_t live[sizeof ref];
    memcpy(live, ref, sizeof ref);
    live[3] = 0x00; live[4] = 0x10; live[5] = 0x00; live[6] = 0x00;  // disp32 = 0x1000
    uintptr_t t = 0;
    CHECK(Match(live, ref, sizeof ref, 3, 7, t) && t == (uintptr_t)live + 7 + 0x1000);
    CHECK(TargetOk(t, (uintptr_t)live + 7 + 0x1000, 0, 0));
    CHECK(!TargetOk(t, (uintptr_t)live + 8, 0, 0));
    CHECK(TargetOk(t, 0, (uintptr_t)live, (uintptr_t)live + 0x2000));
    CHECK(!TargetOk(t, 0, (uintptr_t)live, (uintptr_t)live + 0x100));
    live[8] = 0x0D;  // a non-disp byte differs -> no match
    CHECK(!Match(live, ref, sizeof ref, 3, 7, t) && t == 0);
    live[8] = 0x0C; live[0] = 0x49;
    CHECK(!Match(live, ref, sizeof ref, 3, 7, t));
    CHECK(!Match(live, ref, sizeof ref, 8, 12, t));  // disp past the end
    CHECK(!Match(nullptr, ref, sizeof ref, 3, 7, t));

    // the real signatures on the dumps (rvas located with the rvas.json patterns, each unique in its dump)
    struct Build {
        const char* path; const char* name;
        uint32_t menuA, menuB, ctl;
        bool exactOk;                                // the old byte-exact check passes on this build
    } builds[] = {
        {"D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe", "3.00.02", 0x716D24, 0x67E50, 0x262D1DC, false},
        {"D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe", "3.00.01", 0x716D24, 0x67E50, 0x262BC44, true},
    };
    int dumps = 0;
    for (Build& B : builds) {
        Img im;
        if (!im.Load(B.path)) { std::printf("skip %s (dump not present)\n", B.name); continue; }
        ++dumps;
        uint32_t lo = 0, hi = 0, a = 0, mb = 0, c = 0;
        CHECK(im.Data(lo, hi));
        CHECK(SigAt(im, B.menuA, kMenuABytes, sizeof kMenuABytes, kMenuADisp, a));
        CHECK(SigAt(im, B.menuB, kMenuBBytes, sizeof kMenuBBytes, kMenuBDisp, mb));
        CHECK(SigAt(im, B.ctl, kCtlOffWrap, sizeof kCtlOffWrap, kCtlOffDisp, c));
        // MenuA loads the same global the game's 0x15C6F4 getter does (rvas.json 45C84A8); the wrap loads the 0x27A8B8 getter's
        // global (rvas.json 45BBD58, the one ReadControlOff reads); MenuB's global is in .data
        CHECK(a >= lo && a < hi && mb >= lo && mb < hi && c >= lo && c < hi);
        CHECK(TargetOk(c, c, 0, 0));
        std::printf("%s: menuA -> %X, menuB -> %X, control-off -> %X (.data %X..%X)\n", B.name, a, mb, c, lo, hi);
        const bool exactA = memcmp(im.At(B.menuA), kMenuABytes, sizeof kMenuABytes) == 0;
        const bool exactC = memcmp(im.At(B.ctl), kCtlOffWrap, sizeof kCtlOffWrap) == 0;
        CHECK(exactA == B.exactOk && exactC == B.exactOk);  // 3.00.02: the old check failed here (the #331 cause)
        // a wrong function at the same place never passes: shift by one byte
        uint32_t x = 0;
        CHECK(!SigAt(im, B.ctl + 1, kCtlOffWrap, sizeof kCtlOffWrap, kCtlOffDisp, x));
        CHECK(!SigAt(im, B.menuA + 1, kMenuABytes, sizeof kMenuABytes, kMenuADisp, x));
    }
    // cross-check the globals with the getter patterns (rvas.json anchors) on the 3.00.02 dump
    {
        Img im;
        if (im.Load(builds[0].path)) {
            uint32_t a = 0, c = 0;
            SigAt(im, builds[0].menuA, kMenuABytes, sizeof kMenuABytes, kMenuADisp, a);
            SigAt(im, builds[0].ctl, kCtlOffWrap, sizeof kCtlOffWrap, kCtlOffDisp, c);
            CHECK(a == 0x48FAFA0 && c == 0x48EE868);  // = the 45C84A8 / 45BBD58 globals resolved on 3.00.02 (sig331b.py)
        }
    }
    std::printf("%s %d ripsig assertions (%d dumps)\n", g_fail ? "FAIL" : "PASS", g_pass + g_fail, dumps);
    return g_fail ? 1 : 0;
}
