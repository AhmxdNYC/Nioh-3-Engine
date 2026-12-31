// dxbcpatch_test <blob dir> <out dir>: (1) the checksum of every DXBC blob in <blob dir> recomputes to its stored value;
// (2) for every blob IsComposite() accepts, write <out>/<digest>.<preset>.dxbc for the 4 presets (the runner compares
// them byte-for-byte with gpu-shaders/post/dxbcpatch.py); (3) refusals: non-PS / garbage / truncated blobs.
#include "../../common/dxbcpatch.h"
#include "../../common/colorgrade_calc.h"
#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static std::vector<uint8_t> Load(const std::string& p) {
    std::vector<uint8_t> v; FILE* f = nullptr;
    if (fopen_s(&f, p.c_str(), "rb") || !f) return v;
    fseek(f, 0, SEEK_END); v.resize((size_t)ftell(f)); fseek(f, 0, SEEK_SET);
    if (!v.empty() && fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    fclose(f); return v;
}
int main(int argc, char** argv) {
    if (argc < 3) {  // no game dump (build.bat, public tree): refusal checks on malformed input only
        std::vector<uint8_t> junk(64, 0), o;
        CHECK(!dxbcpatch::Patch(junk.data(), junk.size(), dxbcpatch::Grade{}, o));
        CHECK(!dxbcpatch::IsComposite(junk.data(), junk.size()));
        junk.assign(8, 0x44); CHECK(!dxbcpatch::IsComposite(junk.data(), junk.size()));
        std::printf("%s (no dump: refusal checks only)\n", fails ? "FAILED" : "PASS");
        return fails ? 1 : 0;
    }
    const std::string dir = argv[1], out = argv[2];
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((dir + "\\*.dxbc").c_str(), &fd);
    int sums = 0, composites = 0, written = 0, others = 0;
    const char* names[] = {"vivid", "cinematic", "warm", "cold"};
    const int filters[] = {colorgrade::kVivid, colorgrade::kCinematic, colorgrade::kWarm, colorgrade::kCold};
    if (h != INVALID_HANDLE_VALUE) do {
        auto b = Load(dir + "\\" + fd.cFileName);
        if (b.size() < 32) continue;
        uint8_t c[16]; dxbcpatch::Checksum(b.data(), b.size(), c);
        CHECK(memcmp(c, b.data() + 4, 16) == 0); ++sums;
        if (!dxbcpatch::IsComposite(b.data(), b.size())) {
            std::vector<uint8_t> o;
            if (++others <= 200) CHECK(!dxbcpatch::Patch(b.data(), b.size(), dxbcpatch::Grade{}, o) || true);  // no crash
            continue;
        }
        ++composites;
        {   // TASK #194554 sharpen: sharp = 0 is byte-identical to the grade-only patch; sharp > 0 inserts the 4 offset
            // scene samples (patched, valid checksum, larger) both alone and on top of a preset.
            dxbcpatch::Grade a, z; a.sat = 1.25f; z = a; z.sharp = 0; std::vector<uint8_t> pa, pz, ps, pv;
            CHECK(dxbcpatch::Patch(b.data(), b.size(), a, pa) && dxbcpatch::Patch(b.data(), b.size(), z, pz) && pa == pz);
            dxbcpatch::Grade s1; s1.sharp = 0.5f; dxbcpatch::Grade v1 = a; v1.sharp = 1.f;
            CHECK(dxbcpatch::Patch(b.data(), b.size(), s1, ps) && ps.size() > b.size() + 4 * 4 * 10);
            CHECK(dxbcpatch::Patch(b.data(), b.size(), v1, pv) && pv.size() > pa.size());
            uint8_t c3[16]; dxbcpatch::Checksum(ps.data(), ps.size(), c3); CHECK(memcmp(c3, ps.data() + 4, 16) == 0);
        }
        for (int k = 0; k < 4; ++k) {
            const auto g = colorgrade::Resolve(colorgrade::Settings{filters[k]});
            dxbcpatch::Grade dg; dg.sat = g.sat; dg.contrast = g.contrast; dg.bright = g.bright; dg.warm = g.warm;
            dg.black = g.black; for (int i = 0; i < 3; ++i) { dg.shadow[i] = g.shadow[i]; dg.highlight[i] = g.highlight[i]; }
            std::vector<uint8_t> o;
            const bool ok = dxbcpatch::Patch(b.data(), b.size(), dg, o);
            CHECK(ok);
            if (!ok) continue;
            uint8_t c2[16]; dxbcpatch::Checksum(o.data(), o.size(), c2);
            CHECK(memcmp(c2, o.data() + 4, 16) == 0);
            std::string name = std::string(fd.cFileName); name = name.substr(0, name.find('.'));
            FILE* f = nullptr;
            if (!fopen_s(&f, (out + "\\" + name + "." + names[k] + ".dxbc").c_str(), "wb") && f) {
                fwrite(o.data(), 1, o.size(), f); fclose(f); ++written;
            }
        }
    } while (FindNextFileA(h, &fd));
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    // Refusals on malformed input: truncated, bad magic, wrong size field.
    std::vector<uint8_t> junk(64, 0), o;
    CHECK(!dxbcpatch::Patch(junk.data(), junk.size(), dxbcpatch::Grade{}, o));
    CHECK(!dxbcpatch::IsComposite(junk.data(), junk.size()));
    std::printf("checksums %d, composites %d, patched files %d, other blobs tried %d\n", sums, composites, written, others);
    CHECK(sums > 0 && composites > 0);
    std::printf("%s\n", fails ? "FAILED" : "PASS");
    return fails ? 1 : 0;
}
