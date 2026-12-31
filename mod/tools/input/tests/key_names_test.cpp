// key_names_test.cpp - shared/key_names.h: None means no key, every key name works, an unknown name is told apart. Offline; build.bat runs it.
#include <initializer_list>
#include "../../../shared/key_names.h"
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    using namespace n3key;
    for (const char* s : {"None", "none", "  OFF ", "0", "", "   ", "false", "Disabled", "Unbound"}) CHECK(FromName(s) == kOff);
    CHECK(FromName(nullptr) == kOff);
    CHECK(FromName("F1") == 0x70 && FromName("f7") == 0x76 && FromName(" F10 ") == 0x79 && FromName("F24") == 0x87);
    CHECK(FromName("Insert") == 0x2D && FromName("HOME") == 0x24 && FromName("End") == 0x23 && FromName("Delete") == 0x2E);
    CHECK(FromName("PageUp") == 0x21 && FromName("Page Up") == 0x21 && FromName("PgDn") == 0x22 && FromName("ScrollLock") == 0x91);
    CHECK(FromName("k") == 'K' && FromName("Num 5") == 0x65 && FromName("numpad5") == 0x65 && FromName("Mouse4") == 0x05);
    CHECK(FromName("0x2D") == 0x2D && FromName("45") == 45);
    for (const char* s : {"F0", "F25", "F7x", "F 7", "Shift+F7", "Banana", "0x", "0x1FF", "0xZZ", "300", "12a", "num", "num10", "F7 ; comment", "a very long key name that is not one"})
        CHECK(FromName(s) == kUnknown);
    for (int vk = 0; vk < 256; ++vk) { char b[24]; CHECK(FromName(Label(vk, b, sizeof b)) == vk); }
    int n = 0; const Name* k = Names(&n);
    for (int i = 0; i < n; ++i) CHECK(FromName(k[i].name) == k[i].vk);
    char b[24]; CHECK(!strcmp(Label(0x76, b, sizeof b), "F7") && !strcmp(Label(0x2D, b, sizeof b), "Insert") && !strcmp(Label(0, b, sizeof b), "None"));
    printf(g_bad ? "%d FAILED\n" : "PASS key names\n", g_bad);
    return g_bad != 0;
}
