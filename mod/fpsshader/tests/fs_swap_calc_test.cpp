// fs_swap_calc_test.cpp - ShaderSwap / ShaderHot file names and twin rules (fs_swap_calc.h). Built and run by ../build.bat.
#include <cstdio>
#include "../fs_swap_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    using namespace fscalc;
    psokey::Key k, d;
    int pol = -1;
    const wchar_t* dig = L"00112233445566778899aabbccddeeff";
    CHECK(psokey::ParseKeyName(dig, 32, d));
    CHECK(FileKey(L"00112233445566778899aabbccddeeff.dxbc", false, k, pol) && k == d && pol == 1);
    CHECK(FileKey(L"00112233445566778899AABBCCDDEEFF.DXIL", false, k, pol) && k == d);
    CHECK(FileKey(L"f0123456789abcdef.cso", false, k, pol) && k.fnv == 1 && k.a == 0x0123456789abcdefull);
    CHECK(!FileKey(L"00112233445566778899aabbccddeeff.txt", false, k, pol));
    CHECK(!FileKey(L"00112233445566778899aabbccddeeff", false, k, pol));
    CHECK(!FileKey(L"00112233.bin", false, k, pol) && !FileKey(L".bin", true, k, pol) && !FileKey(L"on_.bin", true, k, pol));
    // on_ / off_ only mean something in a hot set
    CHECK(!FileKey(L"on_00112233445566778899aabbccddeeff.dxil", false, k, pol));
    CHECK(FileKey(L"on_00112233445566778899aabbccddeeff.dxil", true, k, pol) && k == d && pol == 1);
    CHECK(FileKey(L"OFF_00112233445566778899aabbccddeeff.bin", true, k, pol) && k == d && pol == 0);
    CHECK(FileKey(L"00112233445566778899aabbccddeeff.bin", true, k, pol) && pol == 1);

    CHECK(HotStart(1, 0) == 0 && HotStart(0, 2) == 1 && HotStart(1, 1) == 0);

    Kinds kinds;
    kinds.Add(false);
    kinds.Add(false);
    CHECK(!kinds.Mixed());
    kinds.Add(true);
    CHECK(kinds.Mixed());

    TwinPick t;
    CHECK(t.set < 0 && t.Take(3, 0) && t.set == 3 && t.pol == 0);
    CHECK(t.Take(3, 0) && !t.Take(3, 1) && !t.Take(2, 0) && t.conflicts == 2 && t.set == 3);

    if (!g_fail) std::printf("fs_swap_calc_test: OK\n");
    return g_fail ? 1 : 0;
}
