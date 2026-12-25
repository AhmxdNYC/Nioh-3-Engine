// ini_sec_test.c - values out of an ini section in memory (ai/ini_sec.h).
#include <stdio.h>
#include <string.h>
#include "../../ai/ini_sec.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    static const char S[] = "PersistSpawns=1\0WorldCode = W1RJ-HS34-6ADR \0EnterCode=\0Seeded=0\0SeededSpawns=1\0Q=\"a b\"\0 neg = -5\0Recent1=E1 x = y\0NoValue\0"; char b[40], c[5];
    CK(IsInt(S, "PersistSpawns", 0) == 1 && IsInt(S, "persistspawns", 0) == 1 && IsInt(S, "Persist", 7) == 7 && IsInt(S, "SeededSpawns", 0) == 1 && IsInt(S, "neg", 0) == -5 && IsInt(S, "EnterCode", 3) == 3 && IsInt(S, "NoValue", 9) == 9);
    CK(IsGet(S, "WorldCode", b, sizeof b) == 14 && !strcmp(b, "W1RJ-HS34-6ADR")); CK(!IsGet(S, "EnterCode", b, sizeof b) && !b[0]); CK(IsGet(S, "Q", b, sizeof b) == 3 && !strcmp(b, "a b")); CK(IsGet(S, "Recent1", b, sizeof b) && !strcmp(b, "E1 x = y"));
    CK(IsGet(S, "WorldCode", c, sizeof c) == 4 && !strcmp(c, "W1RJ")); CK(!IsGet("\0", "a", b, sizeof b));
    printf(fails ? "ini_sec_test: %d FAILED\n" : "ini_sec_test: OK\n", fails); return fails != 0;
}
