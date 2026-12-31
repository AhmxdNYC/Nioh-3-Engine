// dg_settings_calc_test.cpp - ../dg_settings_calc.h. Built and run by build.bat.
#include <cstdio>
#include <cwchar>
#include "../dg_settings_calc.h"
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    const wchar_t t[] = L"; VrrPresent = 9\0VrrPresentX=3\0 vrrpresent\t= 1 ; on\0Empty=\0Last=7\0";
    CHECK(dgset::Find(t, L"VrrPresent") && _wtoi(dgset::Find(t, L"VrrPresent")) == 1);
    CHECK(dgset::Find(t, L"Empty") && !*dgset::Find(t, L"Empty"));
    CHECK(dgset::Find(t, L"Last") && !wcscmp(dgset::Find(t, L"Last"), L"7"));
    CHECK(!dgset::Find(t, L"Las") && !dgset::Find(t, L"Other") && !dgset::Find(L"\0", L"Last") && !dgset::Find(nullptr, L"Last"));
    printf(g_fail ? "dg_settings_calc: %d FAILED\n" : "dg_settings_calc: ALL OK\n", g_fail);
    return g_fail != 0;
}
