// overlay_list_test.cpp - shared/overlay_list_calc.h: which lists are accepted, which paths, and when a group is stale.
#include <stdio.h>
#include "../../shared/overlay_list_calc.h"
using namespace n3ovl;
static int g_bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_bad; } } while (0)
static bool Ok(const std::string& s, std::vector<Group>* out = nullptr) {
    std::vector<Group> g;
    std::string e;
    const bool r = Parse(s, g, e);
    if (out) *out = g;
    return r && e.empty();
}
int main() {
    const std::string h = "N3OVERLAY\t1\n", p = h + "group\tpackage\n";
    std::vector<Group> g;
    CHECK(Ok(p + "base\tpackage\\root.rdb\t24136152\t133999999999999999\t00c0ffee\r\ncount\tarchive\\*.bin\t63\nfile\tpackage\\0x98989898.fdata\t7\nend\n", &g));
    CHECK(g.size() == 1 && g[0].name == "package" && g[0].bases.size() == 1 && g[0].bases[0].size == 24136152 && g[0].bases[0].crc == 0x00C0FFEE && g[0].bases[0].hasCrc);
    CHECK(g.size() == 1 && g[0].counts.size() == 1 && g[0].counts[0].n == 63 && g[0].files.size() == 1 && g[0].files[0].size == 7);
    CHECK(Ok(h + "end\n") && !Ok("") && !Ok(h) && !Ok("N3OVERLAY\t2\nend\n") && !Ok("something else\n"));
    CHECK(!Ok(p + "file\tpackage\\a.fdata\t7\n") && !Ok(p + "end\nfile\tpackage\\a.fdata\t7\n"));                       // cut short, text after the end
    CHECK(!Ok(h + "file\tpackage\\a.fdata\t7\nend\n") && !Ok(p + "group\tpackage\nend\n") && !Ok(p + "what\tx\nend\n"));  // no group, twice, unknown
    CHECK(!Ok(p + "file\tpackage\\a.fdata\t-7\nend\n") && !Ok(p + "file\tpackage\\a.fdata\t\nend\n") && !Ok(p + "base\tpackage\\a.b\t1\t1\txyz\nend\n"));
    CHECK(SafeRel("package\\root.rdb") && SafeRel("archive\\lfm_order_31.bin") && SafeRel("archive\\*.bin", true));
    for (const char* bad : {"", "Nioh3.exe", "root.rdb", "..\\x.bin", "package\\..\\x.bin", "C:\\x.bin", "\\\\srv\\x.bin", "\\x.bin", "package/root.rdb", "package\\\\a.bin", "package\\a.dll",
                            "package\\A.EXE", "scripts\\x.asi", "package\\a.bin.", "package\\a b.bin", "package\\*.bin", "package\\a?.bin", "package\\", "package\\a.bin:s", "package.\\a.bin"})
        CHECK(!SafeRel(bad));
    CHECK(!SafeRel("arch*\\a.bin", true));
    Base b;
    b.size = 10; b.time = 5; b.crc = 1; b.hasCrc = true;
    CHECK(SameBase(b, true, 10, 5) == 1 && SameBase(b, true, 10, 6) == -1 && SameBase(b, true, 11, 5) == 0 && SameBase(b, false, 0, 0) == 0);
    b.hasCrc = false;
    CHECK(SameBase(b, true, 10, 6) == 0);
    CHECK(Crc32(0, "123456789", 9) == 0xCBF43926u && Crc32(Crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);
    if (!g_bad) puts("overlay_list_test OK");
    return g_bad;
}
