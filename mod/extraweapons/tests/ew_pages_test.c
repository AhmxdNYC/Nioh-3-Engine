// ew_pages_test.c - the Extra Weapons' Weapon slots Page Provider (extraweapons/ew_pages.h) on a fake snapshot, driven the way
// EngineFix drives it, plus the text rules (ew_pages_calc.h, same checks as the 2.0.28 modextras_test they replace).
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../ew_pages.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static EwSnap F; static int g_ok = 1, g_setBag = -9, g_setRc = 1;
static int Snap_(EwSnap* o, int sz) { if (sz != (int)sizeof *o || !g_ok) return 0; *o = F; return 1; }
static int Set(int s, int p, int bag) { (void)s; (void)p; g_setBag = bag; return g_setRc; }
static int Name(int id, char* o, int cap) { snprintf(o, (size_t)cap, "%s", id == 0x303 ? "Odachi" : "Katana"); return 1; }
static void Lg(const char* f, ...) { (void)f; }
static uint64_t S;
static N3PageSnapshot Sn(void) { N3PageSnapshot o; memset(&o, 0, sizeof o); o.size = sizeof o; o.version = N3PAGES_SNAPSHOT_VERSION; CHECK(EwPages_provider.copy_snapshot(S, &o, sizeof o) == N3PG_OK); return o; }
static void Post(uint32_t a) { N3PageSnapshot o = Sn(); CHECK(EwPages_provider.post(S, o.generation, a) == N3PG_OK); }

int main(void) {
    char b[160]; N3PageSnapshot o; EwSnap none;
    const EwPagesData d = {Snap_, Set, Name, Lg};
    memset(&F, 0, sizeof F);
    F.ok = 1; F.style = 1; F.active = 0;
    F.nat[1][0] = 4; F.nat[1][1] = 7;
    F.ringIdx[1][0] = 4; F.ringIdx[1][1] = 7; F.ringIdx[1][2] = 9;
    F.ringId[1][0] = 0x101; F.ringId[1][1] = 0x101; F.ringId[1][2] = 0x303;
    F.ringState[1][0] = EW_ST_OK; F.ringState[1][1] = EW_ST_OK; F.ringState[1][2] = EW_ST_MISSING;
    F.nown[1] = 3; F.own[1][0] = 4; F.own[1][1] = 7; F.own[1][2] = 9;
    F.ownId[1][0] = 0x101; F.ownId[1][1] = 0x101; F.ownId[1][2] = 0x303;
    // text rules
    CHECK(EwpFirstStyle(&F) == 1); memset(&none, 0, sizeof none); CHECK(EwpFirstStyle(&none) == 0);
    CHECK(EwpOwnId(&F, 1, 9) == 0x303 && EwpOwnId(&F, 1, 5) == 0);
    EwpPickName(&F, 1, 4, 0x101, "Katana", b, sizeof b); CHECK(!strcmp(b, "Katana #4"));
    EwpPickName(&F, 1, 9, 0x303, "Odachi", b, sizeof b); CHECK(!strcmp(b, "Odachi"));
    EwpPickName(&F, 1, 9, 0x303, "", b, sizeof b); CHECK(!strcmp(b, "Weapon 303"));
    EwpPickName(&F, 1, EW_NONE, 0, "x", b, sizeof b); CHECK(!strcmp(b, "(empty)"));
    EwpPosValue(&F, 1, 0, "Katana #4", b, sizeof b); CHECK(!strcmp(b, "Katana #4  (in your hands)"));
    EwpPosValue(&F, 1, 1, "Katana #7", b, sizeof b); CHECK(!strcmp(b, "Katana #7  (in a game slot)"));
    EwpPosValue(&F, 1, 2, "Odachi", b, sizeof b); CHECK(!strcmp(b, "Odachi  (not in your inventory)"));
    // the page through the provider table
    CHECK(EwPagesPublish(NULL, &d) == 0 && !strcmp(EwPages_provider.mod, "ExtraWeapons") && !strcmp(EwPages_provider.title, "Weapon slots"));
    CHECK(EwPages_provider.attach(9, &S) == N3PG_OK);
    Post(N3PG_OPEN); o = Sn();
    CHECK((o.flags & N3PG_F_OPEN) && o.row_count == 5 && !strcmp(o.rows[0].text, "Weapon slots") && !strcmp(o.rows[1].text, "Weapon list for\t< Ninja (now) >"));
    CHECK(!strcmp(o.rows[2].text, "Weapon 1 (game slot)\tKatana #4  (in your hands)") && !strcmp(o.rows[4].text, "Weapon 3 (extra)\tOdachi  (not in your inventory)"));
    Post(N3PG_DOWN); Post(N3PG_ACCEPT); o = Sn(); CHECK(strstr(o.toast, "game slots") && g_setBag == -9);  // weapons 1 / 2 are the game's
    Post(N3PG_DOWN); Post(N3PG_DOWN); Post(N3PG_ACCEPT); o = Sn(); CHECK(strstr(o.toast, "Pick a weapon") && g_setBag == -9);
    Post(N3PG_RIGHT); o = Sn(); CHECK(strstr(o.rows[4].text, "-> ") && strstr(o.rows[4].text, "A: set"));
    Post(N3PG_ACCEPT); o = Sn(); CHECK(g_setBag >= -1 && strstr(o.toast, "Ninja extra weapon:") && strstr(o.toast, "Saved."));
    g_setRc = 0; Post(N3PG_LEFT); Post(N3PG_ACCEPT); o = Sn(); CHECK(strstr(o.toast, "Busy"));
    Post(N3PG_UP); Post(N3PG_UP); Post(N3PG_UP); Post(N3PG_ACCEPT); o = Sn(); CHECK(!strcmp(o.rows[1].text, "Weapon list for\t< Samurai >"));
    g_ok = 0; Post(N3PG_DOWN); Post(N3PG_ACCEPT); o = Sn(); CHECK(strstr(o.rows[2].text, "(load a save)") && strstr(o.toast, "Load a save first"));
    printf(g_fail ? "ew_pages_test: %d FAILED\n" : "ew_pages_test: ok\n", g_fail);
    return g_fail != 0;
}
