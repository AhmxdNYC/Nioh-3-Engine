// an_calc_test.c - the rules of Attack Names: names and lists (the cases of Zack7214's test, public v2.0.28), the offsets read out of the
// game's code, the weapon of a move table, the settings against manifest.ini and the shipped ini, and the drawing at every size.
//   an_calc_test <mod/attacknames folder>
#undef NDEBUG
#include <assert.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../an_look_calc.h"
#include "../../common/tests/overlay_rows_check.h"
#include "../../common/move_names/an_row_calc.h"
#include "../an_draw.h"
static int Wi(const char* name) { for (int i = 0; i < AO_WEAPONS_N; ++i) if (!strcmp(k_ao_weapons[i].name, name)) return i; return -1; }
static void Names(void) {
    // the tables: skills sorted + unique, every label table sorted, no empty names
    assert(AO_SKILLS_N > 1000);
    for (int i = 1; i < AO_SKILLS_N; ++i) assert(k_ao_skills[i - 1].id < k_ao_skills[i].id);
    int nk[4] = {0};
    for (int i = 0; i < AO_SKILLS_N; ++i) { assert(k_ao_skills[i].name[0]); assert(k_ao_skills[i].kind >= 1 && k_ao_skills[i].kind <= 3); nk[k_ao_skills[i].kind]++;
        for (const char* c = k_ao_skills[i].name; *c; ++c) assert(*c >= 32 && *c <= 126); }
    assert(nk[AO_K_TA] == 110);  // every Transformed Art has a name (base art + kind word)
    assert(AO_WEAPONS_N == 16 && AO_GENERAL_N == 3);
    for (int w = 0; w < AO_WEAPONS_N; ++w) { assert(k_ao_weapons[w].n > 100); for (int i = 1; i < k_ao_weapons[w].n; ++i) assert(k_ao_weapons[w].lab[i - 1].id < k_ao_weapons[w].lab[i].id); }
    for (int g = 0; g < AO_GENERAL_N; ++g) for (int i = 1; i < k_ao_general[g].n; ++i) assert(k_ao_general[g].lab[i - 1].id < k_ao_general[g].lab[i].id);
    assert(AO_SIG_N == 79);  // Bonhomme's N3.SIG

    // skill words -> the game's names (low 16 bits; bit 31 = no skill)
    assert(AoSkill(0x67D2) && !strcmp(AoSkill(0x67D2)->name, "Deflect") && AoSkill(0x67D2)->kind == AO_K_SKILL);
    assert(AoSkill(0x000160C7) && !strcmp(AoSkill(0x60C7)->name, "Sword Ki") && AoSkill(0x60C7)->kind == AO_K_MA);
    assert(!strcmp(AoSkill(0xC62E)->name, "Sword Ki: Wind") && AoSkill(0xC62E)->kind == AO_K_TA);  // DLC2 Transformed Art
    // only weapon moves + martial arts are listed (ids from the user's 21:19 log)
    assert(!AoListed(AoSkill(0x67D2)->kind) && !AoListed(AoSkill(0xCEC4)->kind));            // Deflect, Flux: universal, dropped
    assert(AoSkill(0x454C)->kind == AO_K_MA && AoListed(AO_L_MA));                            // Sword of Celerity (sword skill) stays
    assert(AoSkill(0x6CB8)->kind == AO_K_MA);                                                  // Light in Darkness (weapon skill) stays
    assert(AoSkill(0x4A8E)->kind == AO_K_MA && AoSkill(0xC9CA)->kind == AO_K_MA && AoSkill(0xD28C)->kind == AO_K_MA);  // Frost Moon x3
    assert(AoSkill(0x759E)->kind == AO_K_MA && AoSkill(0x04B9)->kind == AO_K_MA && AoSkill(0x2EE1)->kind == AO_K_MA);  // Switch Stance x3
    assert(AoSkill(0x7D1E)->kind == AO_K_MA);                                                  // Rising Frost Moon (common row, kept)
    assert(AoListed(AO_L_TA) && AoListed(AO_L_BASIC) && AoListed(AO_L_UNKNOWN));
    for (int i = 0; i < AO_SKILLS_N; ++i) assert(!strstr(k_ao_skills[i].name, "UNUSED"));
    assert(!strcmp(AoSkill(0x1B8F)->name, "Mountain Breaker: Lightning"));
    assert(!strcmp(AoSkill(0x4A8E)->name, "Frost Moon: Earth"));
    assert(!AoSkill(0xFFFFFFFFu) && !AoSkill(0x80004A8Eu) && !AoSkill(0));

    // weapon hashes + labels
    const int sw = Wi("Sword"), ax = Wi("Axe"), ns = Wi("Ninja Sword");
    assert(sw >= 0 && ax >= 0 && ns >= 0 && AoWeaponOfHash(0x987020A5) == sw && AoWeaponOfHash(0x12345678) == -1);
    assert(!strcmp(AoBasicLabel(sw, 1, 0x61CC), "Mid Quick 1"));
    assert(!strcmp(AoBasicLabel(ax, 1, 0x61D0), "Mid Strong 1"));
    assert(!strcmp(AoBasicLabel(sw, 1, 0x63A4), "Deflect"));
    assert(!AoBasicLabel(ax, 1, 0x61CF));                     // "wep disappear,,r" is a note, not a move: dropped
    assert(!strcmp(AoBasicLabel(-1, 0, 0x0061), "Jump"));     // shared table (common)
    assert(!strcmp(AoBasicLabel(ns, 0, 0x0445), "Style shift to ninja 3"));  // shared table first when the row is not in the weapon's own table

    char n[AO_NAME];
    assert(AoNameMove(0x63E2, 0x4A8E, 0x63E2, sw, 1, n, sizeof n) == AO_K_MA && !strcmp(n, "Frost Moon: Earth"));
    assert(AoNameMove(0x61CC, 0xFFFFFFFFu, 0x61CC, sw, 1, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Mid Quick 1"));
    assert(AoNameMove(0x7FFE, 0xFFFFFFFFu, 0x7FFE, sw, 1, n, sizeof n) == AO_L_UNKNOWN && !strcmp(n, "Sword move 0x7FFE"));
    assert(AoNameMove(0x7FFE, 0xFFFFFFFFu, AO_ACT_NONE, -1, 0, n, sizeof n) == AO_L_UNKNOWN && !strcmp(n, "Move 0x7FFE"));
    assert(AoNameMove(0x61CC, 0xFFFFFFFFu, 0x61CC, sw, 1, n, sizeof n) != AO_L_UNKNOWN && n[0]);  // never blank

    // the list: a basic move is listed when it opens a hit window, a skill move at its start, once per run
    AoList a; AoReset(&a);
    assert(!AoStep(&a, 0x61CC, 100.0, 0, 0));                 // Quick 1 started, no window yet
    assert(AoStep(&a, 0x61CC, 100.0, 1, 0));                  // window opened: list it
    AoPush(&a, "Mid Quick 1", AO_L_BASIC, 130.0, 0x61CC);
    assert(!AoStep(&a, 0x61CC, 100.0, 2, 0));                 // the same run: not again
    assert(!AoStep(&a, 0x61A8, 400.0, 0, 0));                 // idle: never
    assert(AoStep(&a, 0x61CC, 600.0, 1, 0));                  // Quick 1 again (a new run, same id)
    AoPush(&a, "Mid Quick 1", AO_L_BASIC, 620.0, 0x61CC);
    assert(a.n == 2);                         // repeated basic moves are separate lines
    assert(AoStep(&a, 0x63AC, 900.0, 0, 1));                  // a martial art: listed at its start
    AoPush(&a, "Frost Moon: Earth", AO_K_MA, 900.0, 0x63AC);
    assert(AoStep(&a, 0x63E2, 1300.0, 0, 1));                 // its next action row, same name within 900 ms: one line
    AoPush(&a, "Frost Moon: Earth", AO_K_MA, 1300.0, 0x63E2);
    assert(a.n == 3 && !strcmp(a.l[0].name, "Frost Moon: Earth") && a.l[0].t == 1300.0 && !strcmp(a.l[1].name, "Mid Quick 1"));
    AoPush(&a, "Frost Moon: Earth", AO_K_MA, 5000.0, 0x63AC);  // used again later: a new line
    assert(a.n == 4);
    for (int i = 0; i < 20; ++i) AoPush(&a, "Low Strong 1", AO_L_BASIC, 6000.0 + i, 0x624D);
    assert(a.n == AO_MAX && a.l[0].t == 6019.0);              // capped, newest first
    assert(!AoStep(&a, AO_ACT_NONE, 0, 1, 1) && !AoStep(&a, 0xFFFF, 0, 1, 1));

    // Switch Glaive Mid light showed "Switchglaive move 0x61CC". Bonhomme labels the press row 0x61CB (no hit window),
    // the hit row 0x61CC has no label in his switchglaive sheet. Sequences below are the user's own log (21:19 / 19:5x).
    {
        const int sg = Wi("Switchglaive"); assert(sg >= 0);
        assert(!strcmp(AoBasicLabel(sg, 1, 0x61CB), "Mid Quick 1") && !strcmp(AoBasicLabel(sg, 1, 0x61CC), "Mid Quick 1") && !AoBasicLabel(sg, 1, 0x61CD));  // hit row inherits its press row
        assert(!strcmp(AoBasicLabel(sg, 0, 0x0468), "Aerial Strong"));   // shared row: was spear's "Recovery to idle (Mid)"
        assert(!strcmp(AoBasicLabel(sw, 1, 0x0468), "Aerial Strong"));   // the hand fix wins in a sheet that has the row too
        assert(!AoBasicLabel(sg, 0, 0x0836) || strcmp(AoBasicLabel(sg, 0, 0x0836), ""));
        AoCtx c; AoCtxReset(&c); int k;
        // 0x61CB (press, 100 ms, no window) -> 0x61CC opens the window: lead-in
        AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sg, 1, 0);
        AoRunNote(&c, 0x61CC, 1100.0, 0x61CC, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x61CC, 0xFFFFFFFFu, 0x61CC, sg, 1, 1100.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Mid Quick 1"));
        AoNoteListed(&c, k, 0x61CC, 0x61CC, sg, 1100.0, n);
        // then 0x61CD straight after: next step
        AoRunNote(&c, 0x61CD, 1500.0, 0x61CD, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x61CD, 0xFFFFFFFFu, 0x61CD, sg, 1, 1500.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Mid Quick 2"));
        AoNoteListed(&c, k, 0x61CD, 0x61CD, sg, 1500.0, n);
        // the lead-in is not used when the row before opened a window itself, nor from another weapon, nor when too old
        AoCtxReset(&c);
        AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sg, 1, 1); AoRunNote(&c, 0x7FF0, 1100.0, 0x7FF0, sg, 1, 1);
        assert(AoNameMoveCtx(&c, 0x7FF0, 0xFFFFFFFFu, 0x7FF0, sg, 1, 1100.0, n, sizeof n) == AO_L_UNKNOWN && !strcmp(n, "Switchglaive move 0x7FF0"));
        AoCtxReset(&c);
        AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sw, 1, 0); AoRunNote(&c, 0x7FF0, 1100.0, 0x7FF0, sg, 1, 1);
        assert(AoNameMoveCtx(&c, 0x7FF0, 0xFFFFFFFFu, 0x7FF0, sg, 1, 1100.0, n, sizeof n) == AO_L_UNKNOWN);
        AoCtxReset(&c);
        AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sg, 1, 0); AoRunNote(&c, 0x61CC, 1000.0 + AO_LEAD_MS + 1, 0x61CC, sg, 1, 1);
        // 0x61CC now carries its press row's label statically, so it is named even with no lead-in in time
        assert(AoNameMoveCtx(&c, 0x61CC, 0xFFFFFFFFu, 0x61CC, sg, 1, 1000.0 + AO_LEAD_MS + 1, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Mid Quick 1"));
        // (log 22:59:08.716): Switch Stance: Edge (0x62E9, a skill) straight into the Mid light hit row 0x61CC, no press row -> Mid Quick 1,
        // then 0x61CD -> Mid Quick 2 (step rule from the now-named row)
        AoCtxReset(&c);
        AoRunNote(&c, 0x62E9, 5000.0, 0x62E9, sg, 1, 1); AoRunNote(&c, 0x61CC, 5900.0, 0x61CC, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x61CC, 0xFFFFFFFFu, 0x61CC, sg, 1, 5900.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Mid Quick 1"));
        AoNoteListed(&c, k, 0x61CC, 0x61CC, sg, 5900.0, n);
        AoRunNote(&c, 0x61CD, 6300.0, 0x61CD, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x61CD, 0xFFFFFFFFu, 0x61CD, sg, 1, 6300.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Mid Quick 2"));
        // static press-row rule never re-labels a step: 0x623A (after the labelled pair 0x6238 / 0x6239 Low Quick 1) stays unlabelled in the table
        { int found = 0; for (int i = 0; i < k_ao_weapons[sg].n; ++i) if (k_ao_weapons[sg].lab[i].id == 0x623A) found = 1; assert(!found); }
        // Low Quick 1 (0x6239, own label) -> 0x623A = Low Quick 2
        AoCtxReset(&c);
        AoRunNote(&c, 0x6238, 2000.0, 0x6238, sg, 1, 0); AoRunNote(&c, 0x6239, 2100.0, 0x6239, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x6239, 0xFFFFFFFFu, 0x6239, sg, 1, 2100.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Low Quick 1")); AoNoteListed(&c, k, 0x6239, 0x6239, sg, 2100.0, n);
        AoRunNote(&c, 0x623A, 2450.0, 0x623A, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x623A, 0xFFFFFFFFu, 0x623A, sg, 1, 2450.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Low Quick 2"));
        // too late for a next step: unknown
        AoCtxReset(&c);
        AoRunNote(&c, 0x6239, 2100.0, 0x6239, sg, 1, 1); k = AoNameMoveCtx(&c, 0x6239, 0xFFFFFFFFu, 0x6239, sg, 1, 2100.0, n, sizeof n);
        AoNoteListed(&c, k, 0x6239, 0x6239, sg, 2100.0, n);
        AoRunNote(&c, 0x61A8, 2500.0, 0x61A8, sg, 1, 0);  // idle in between
        AoRunNote(&c, 0x623A, 2100.0 + AO_STEP_MS + 1, 0x623A, sg, 1, 1);
        assert(AoNameMoveCtx(&c, 0x623A, 0xFFFFFFFFu, 0x623A, sg, 1, 2100.0 + AO_STEP_MS + 1, n, sizeof n) == AO_L_UNKNOWN);
        // plunge: jump 0x636F -> 0x0468 Aerial Strong (window) -> 0x6271 -> 0x6273: one line
        AoList b; AoReset(&b); AoCtxReset(&c);
        AoRunNote(&c, 0x636F, 3000.0, 0x636F, sg, 1, 0);
        AoRunNote(&c, 0x0468, 3300.0, 0x0468, sg, 0, 1);
        k = AoNameMoveCtx(&c, 0x0468, 0xFFFFFFFFu, 0x0468, sg, 0, 3300.0, n, sizeof n);
        assert(k == AO_L_BASIC && !strcmp(n, "Aerial Strong")); AoNoteListed(&c, k, 0x0468, 0x0468, sg, 3300.0, n); AoPush(&b, n, k, 3300.0, 0x0468);
        AoRunNote(&c, 0x6271, 3600.0, 0x6271, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x6271, 0xFFFFFFFFu, 0x6271, sg, 1, 3600.0, n, sizeof n);
        assert(k == AO_L_MERGE); AoNoteListed(&c, k, 0x6271, 0x6271, sg, 3600.0, n); AoPushMerge(&b, 3600.0, 0x6271);
        AoRunNote(&c, 0x6273, 3800.0, 0x6273, sg, 1, 1);
        k = AoNameMoveCtx(&c, 0x6273, 0xFFFFFFFFu, 0x6273, sg, 1, 3800.0, n, sizeof n);
        assert(k == AO_L_MERGE); AoNoteListed(&c, k, 0x6273, 0x6273, sg, 3800.0, n); AoPushMerge(&b, 3800.0, 0x6273);
        assert(b.n == 1 && !strcmp(b.l[0].name, "Aerial Strong") && b.l[0].t == 3800.0 && b.l[0].count == 3);
        // an unnamed move after a martial art is not merged into it (kind breaks the string)
        AoNoteListed(&c, AO_K_MA, 0x63E2, 0x63E2, sg, 4000.0, "Frost Moon: Earth");
        AoRunNote(&c, 0x63E2, 4000.0, 0x63E2, sg, 1, 1); AoRunNote(&c, 0x7FF1, 4300.0, 0x7FF1, sg, 1, 1);
        assert(AoNameMoveCtx(&c, 0x7FF1, 0xFFFFFFFFu, 0x7FF1, sg, 1, 4300.0, n, sizeof n) == AO_L_UNKNOWN);
        // a labelled move is never renamed by the context
        AoCtxReset(&c); AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sg, 1, 0); AoRunNote(&c, 0x61CF, 1100.0, 0x61CF, sg, 1, 1);
        assert(AoNameMoveCtx(&c, 0x61CF, 0xFFFFFFFFu, 0x61CF, sg, 1, 1100.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Mid Strong 1"));
        // a burst counter (shared row 0x0447, seen as "Sword move 0x0447" / "Switchglaive move 0x0447") is not listed,
        // with any weapon, and even right after a Quick press (no lead-in rename); other shared rows / universal labels neither
        AoCtxReset(&c); AoRunNote(&c, 0x61CB, 1000.0, 0x61CB, sg, 1, 0); AoRunNote(&c, 0x0447, 1100.0, 0x0447, sg, 0, 1);
        assert(AoNameMoveCtx(&c, 0x0447, 0xFFFFFFFFu, 0x0447, sg, 0, 1100.0, n, sizeof n) == AO_L_SKILL && !strcmp(n, "Burst Counter") && !AoListed(AO_L_SKILL));
        assert(AoNameMoveCtx(0, 0x0447, 0xFFFFFFFFu, 0x0447, Wi("Sword"), 0, 0.0, n, sizeof n) == AO_L_SKILL);
        assert(AoNameMoveCtx(0, 0x0447, 0xFFFFFFFFu, 0x0447, -1, 0, 0.0, n, sizeof n) == AO_L_SKILL);
        assert(AoNameMoveCtx(0, 0x27EE, 0xFFFFFFFFu, 0x27EE, Wi("Sword"), 0, 0.0, n, sizeof n) == AO_L_SKILL);  // shared, unnamed
        assert(AoNameMoveCtx(0, 0x1632, 0xFFFFFFFFu, 0x1632, Wi("Sword"), 0, 0.0, n, sizeof n) == AO_L_SKILL);  // "Grapple hit"
        assert(AoNameMoveCtx(0, 0x0468, 0xFFFFFFFFu, 0x0468, Wi("Sword"), 0, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Aerial Strong"));
        assert(AoUniversalLabel("Ki Pulse (Mid)") && AoUniversalLabel("Parry") && AoUniversalLabel("Charge forward grapple") && AoUniversalLabel("Warriors oath gesture"));
        assert(!AoUniversalLabel("Mid Quick 1") && !AoUniversalLabel("Low Strong 2") && !AoUniversalLabel("Running low strong") && !AoUniversalLabel("Heron Kick"));
        // "still showing dodges on the overlay for spear" + "extra no-id moves for Spear" (log 23:32-23:36): the guard
        // dodges 0x6255 ("Dodge") and 0x6256..0x6258 (bare ids, between Bonhomme's dodge rows) open a 0-frame window -> never listed;
        // the Spear dash / dodge attacks get names; dodge-ish labels are universal unless they name an attack
        {
            const int sp = Wi("Spear"); assert(sp >= 0);
            const uint32_t dg[] = {0x6255, 0x6256, 0x6257, 0x6258};
            for (int i = 0; i < 4; ++i) {
                AoCtxReset(&c); AoRunNote(&c, 0x637E, 2000.0, 0x637E, sp, 1, 0); AoRunNote(&c, dg[i], 2050.0, dg[i], sp, 1, 1);
                assert(AoNameMoveCtx(&c, dg[i], 0xFFFFFFFFu, dg[i], sp, 1, 2050.0, n, sizeof n) == AO_L_SKILL && !AoListed(AO_L_SKILL));
            }
            assert(AoNameMoveCtx(0, 0x63DA, 0xFFFFFFFFu, 0x63DA, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Dash Strong"));
            assert(AoNameMoveCtx(0, 0x6254, 0xFFFFFFFFu, 0x6254, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Low Dash Strong"));
            assert(AoNameMoveCtx(0, 0x6253, 0xFFFFFFFFu, 0x6253, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Low Dash Quick"));
            // "High stance running attacks for Spear ... just id" (log 23:45): 0x6213 A+X / 0x6214 A+Y out of the dash
            // 0x629B; the stance goes into every Spear dash name; 0x621F (pad A, window at frame 0) is a High dodge -> not listed
            assert(AoNameMoveCtx(0, 0x6213, 0xFFFFFFFFu, 0x6213, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "High Dash Quick"));
            assert(AoNameMoveCtx(0, 0x6214, 0xFFFFFFFFu, 0x6214, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "High Dash Strong"));
            assert(AoNameMoveCtx(0, 0x61D5, 0xFFFFFFFFu, 0x61D5, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Mid Dash Quick"));
            assert(AoNameMoveCtx(0, 0x61D6, 0xFFFFFFFFu, 0x61D6, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Mid Dash Strong"));
            assert(!AoListed(AoNameMoveCtx(0, 0x621F, 0xFFFFFFFFu, 0x621F, sp, 1, 0.0, n, sizeof n)));
            assert(AoNameMoveCtx(0, 0x6322, 0xFFFFFFFFu, 0x6322, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Dodge Strong"));
            assert(AoNameMoveCtx(0, 0x6246, 0xFFFFFFFFu, 0x6246, sp, 1, 0.0, n, sizeof n) == AO_L_BASIC && !strcmp(n, "Low Quick 1"));
            assert(AoUniversalLabel("Dodge") && AoUniversalLabel("Dodge variant") && AoUniversalLabel("Aerial dodge") && AoUniversalLabel("Roll back")
                   && AoUniversalLabel("Stance change Mid -> High") && AoUniversalLabel("Idle no weapon") && AoUniversalLabel("Wep disappear,,r"));
            assert(!AoUniversalLabel("Roll atk") && !AoUniversalLabel("Back roll atk") && !AoUniversalLabel("Toranosuke rolling heel")
                   && !AoUniversalLabel("Mumyo-ryu forward Quick = roll and slash") && !AoUniversalLabel("Dodge Strong") && !AoUniversalLabel("Dash Strong"));
        }
        // weapon martial arts named by the game stay (Fending Kick, Kibosh Kicker, Frost Moon)
        assert(AoNameMoveCtx(0, 0x6400, 0x5EC0, 0x6400, Wi("Sword"), 1, 0.0, n, sizeof n) == AO_K_MA && !strcmp(n, "Fending Kick"));
        assert(AoNameMoveCtx(0, 0x6365, 0x4000, 0x6365, sg, 1, 0.0, n, sizeof n) == AO_K_MA && !strcmp(n, "Kibosh Kicker"));
        char pre[AO_NAME]; int sn;
        assert(AoStepLabel("High Strong 2", pre, sizeof pre, &sn) && !strcmp(pre, "High Strong ") && sn == 2);
        assert(!AoStepLabel("Running low quick", pre, sizeof pre, &sn) && !AoStepLabel("Mid Quick 1 (alt)", pre, sizeof pre, &sn));
    }

    {   // not in the list: an attack out of a dodge, a move without a name. In it: every other attack, and skills whatever their name says
        static const char* const off[] = {"Dodge attack (Mid)", "Dodge Quick", "High Dodge Strong", "Roll atk", "Back roll atk", "Heaven Flash dodge", "Sidestep slash"};
        static const char* const on[] = {"Mid Quick 1", "High Dash Strong", "Aerial Strong", "Mumyo-ryu forward Quick = roll and slash", "Heron Kick"};
        for (int i = 0; i < 7; ++i) assert(AoHiddenMove(AO_L_BASIC, off[i]) && !AoHiddenMove(AO_L_MA, off[i]) && !AoHiddenMove(AO_L_TA, off[i]) && !AoHiddenMove(AO_L_MERGE, off[i]));
        for (int i = 0; i < 5; ++i) assert(!AoHiddenMove(AO_L_BASIC, on[i]));
        assert(AoHiddenMove(AO_L_UNKNOWN, "Spear move 0x6321") && AoHiddenMove(AO_L_UNKNOWN, "Move 0x7FFE"));
        int n = 0, all = 0;
        for (int w = 0; w < AO_WEAPONS_N; ++w) for (int j = 0; j < k_ao_weapons[w].n; ++j) { ++all; n += AoHiddenMove(AO_L_BASIC, k_ao_weapons[w].lab[j].name); }
        assert(n > 0 && n < all / 4);
    }
    // fade: full for the first half of the life, gone at the end
    assert(AoFade(0, 8000) == 255 && AoFade(3999, 8000) == 255 && AoFade(6000, 8000) > 100 && AoFade(6000, 8000) < 160 && AoFade(8000, 8000) == 0 && AoFade(-5, 8000) == 255);
    {   // 2026-12-21: frame-0 window = a dodge (any weapon); attacks open later; MA / skill / merge rows never tested
        assert(AoDodgeWindow(AO_L_UNKNOWN, 1, 0.0) && AoDodgeWindow(AO_L_BASIC, 1, 16.7) && AoDodgeWindow(AO_L_BASIC, 1, 33.0));
        assert(!AoDodgeWindow(AO_L_BASIC, 1, 133.0) /* dash 8 f */ && !AoDodgeWindow(AO_L_BASIC, 1, 250.0) /* dodge attack 15 f */);
        assert(!AoDodgeWindow(AO_L_MA, 1, 0.0) && !AoDodgeWindow(AO_L_TA, 1, 0.0) && !AoDodgeWindow(AO_L_MERGE, 1, 0.0) && !AoDodgeWindow(AO_L_BASIC, 0, -1.0));
        // Spear rows named from the log
        int sp = -1; for (int w = 0; w < AO_WEAPONS_N; ++w) if (!strcmp(k_ao_weapons[w].name, "Spear")) sp = w;
        assert(sp >= 0);
        char n2[AO_NAME]; AoCtx c2; AoCtxReset(&c2);
        assert(AoNameMoveCtx(&c2, 0x62AD, 0xFFFFFFFFu, 0x62AD, sp, 1, 100.0, n2, sizeof n2) == AO_L_BASIC && !strcmp(n2, "Dodge Quick"));
        assert(AoNameMoveCtx(&c2, 0x63A5, 0xFFFFFFFFu, 0x63A5, sp, 1, 100.0, n2, sizeof n2) == AO_L_BASIC && !strcmp(n2, "High Dodge Strong"));
        assert(AoNameMoveCtx(&c2, 0x63A0, 0xFFFFFFFFu, 0x63A0, sp, 1, 100.0, n2, sizeof n2) == AO_L_BASIC && !strcmp(n2, "High Dodge Quick"));
        assert(!AoListed(AoNameMoveCtx(&c2, 0x6219, 0xFFFFFFFFu, 0x6219, sp, 1, 100.0, n2, sizeof n2)));
        assert(!AoListed(AoNameMoveCtx(&c2, 0x621A, 0xFFFFFFFFu, 0x621A, sp, 1, 100.0, n2, sizeof n2)));
    }
}

// ---- offsets out of the two code sites; anything that does not fit together is refused
static void Offsets(void) {
    uint8_t s[42], r[30]; AoOffs o;
    #define FILL() do { memset(s, 0, sizeof s); memset(r, 0, sizeof r); \
        s[3] = 0xE8; s[17] = 0x20; s[20] = 0xDC; s[38] = 0xDC; r[3] = 0xE8; r[15] = 0x20; r[22] = 0x20; r[26] = 0x0C; } while (0)
    FILL(); assert(AoOffsets(s, r, &o) && o.act == 0xE8 && o.row == 0x20 && o.skill == 0xDC && o.id == 0x0C);
    FILL(); s[4] = r[4] = 1; s[17] = r[15] = r[22] = 0x28; assert(AoOffsets(s, r, &o) && o.act == 0x1E8 && o.row == 0x28);  // moved in a newer game: followed
    FILL(); r[3] = 0xF0; assert(!AoOffsets(s, r, &o));
    FILL(); s[38] = 0xE0; assert(!AoOffsets(s, r, &o));
    FILL(); r[22] = 0x28; assert(!AoOffsets(s, r, &o));
    FILL(); s[17] = r[15] = r[22] = 0; assert(!AoOffsets(s, r, &o));
}
// ---- move tables: rows with the signature, foreign bytes around them
#define TAB(i) (mem + (size_t)(i) * AO_ROW)
static void Row(uint8_t* r, uint16_t anim, uint32_t hash) {
    memset(r, 0x55, AO_ROW);
    for (int i = 0; i < AO_SIG_N; ++i) r[k_ao_sig[i].off] = k_ao_sig[i].v;
    memcpy(r + AO_ROW_ANIM, &anim, 2); memcpy(r + AO_ROW_WEAPON, &hash, 4);
}
static void Tables(void) {
    static uint8_t mem[40 * AO_ROW]; AoTable t; AoTables c; int own;
    memset(mem, 0x55, sizeof mem);
    assert(!AoTableOf((uintptr_t)TAB(3), &t));
    for (int i = 2; i < 10; ++i) Row(TAB(i), (uint16_t)i, 0);          // a shared table: no idle row
    for (int i = 12; i < 20; ++i) Row(TAB(i), (uint16_t)i, 0);
    Row(TAB(14), AO_ANIM_NINJA, 0xA0F7A047); Row(TAB(15), AO_ANIM_SAMURAI, 0x987020A5);  // the samurai row decides
    for (int i = 22; i < 30; ++i) Row(TAB(i), (uint16_t)i, 0);
    Row(TAB(25), AO_ANIM_NINJA, 0xA0F7A047);
    for (int i = 0; i < 12; ++i) TAB(17)[k_ao_sig[i].off] ^= 0x33;     // a row may differ in some of the bytes
    assert(AoTableOf((uintptr_t)TAB(18), &t) && t.s == (uintptr_t)TAB(12) && t.e == (uintptr_t)TAB(19) && t.w == AoWeaponOfHash(0x987020A5));
    AoTablesReset(&c);
    assert(AoWeaponIn(&c, 0, &own) == -1 && !own);
    assert(AoWeaponIn(&c, AoTableAdd(&c, &t), &own) == t.w && own);
    assert(AoTableKnown(&c, (uintptr_t)TAB(13)) && !AoTableKnown(&c, (uintptr_t)TAB(13) + 8) && !AoTableKnown(&c, (uintptr_t)TAB(20)));
    assert(AoTableOf((uintptr_t)TAB(2), &t) && t.w == -1 && AoWeaponIn(&c, &t, &own) == AoWeaponOfHash(0x987020A5) && !own);  // keeps the weapon used last
    assert(AoTableOf((uintptr_t)TAB(29), &t) && !strcmp(AoWeaponName(t.w), "Ninja Sword"));
}
// ---- settings: ranges, and the same numbers in manifest.ini and the shipped ini
static void Settings(const char* dir) {
    const N3OvpVal* pl = k_ao_place.v;
    assert(N3OvpTake(&pl[N3OVP_SIZE], 5) == 16 && N3OvpTake(&pl[N3OVP_SIZE], 99) == 36 && N3OvpTake(&pl[N3OVP_SIZE], 27) == 26 && N3OvpTake(&pl[N3OVP_SIZE], 26) == 26);
    assert(AoSetting(AOS_LINES, 0) == 4 && AoSetting(AOS_LINES, 13) == 4 && AoSetting(AOS_LINES, 12) == 12 && AoSetting(AOS_LIFE, 1999) == 8000);
    assert(N3OvpTake(&pl[N3OVP_X], 951) == 790 && N3OvpTake(&pl[N3OVP_Y], -1) == 200 && AoSetting(AOS_ON, 7) == 1 && AoSetting(AOS_ON, 0) == 0);
    char p[MAX_PATH], l[300], type[20] = ""; int cur = -1, seen = 0, keyDef = 0;
    snprintf(p, sizeof p, "%s\\manifest.ini", dir);
    FILE* f = fopen(p, "r"); assert(f);
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0] == '[') { cur = -1; type[0] = 0; continue; }
        char* v = strchr(l, '='); if (!v || l[0] == ';') continue;
        *v++ = 0;
        if (!strcmp(l, "Type")) snprintf(type, sizeof type, "%s", v);
        if (!strcmp(l, "Section")) assert(!strcmp(v, "AttackNames"));
        if (!strcmp(l, "Key") && type[0]) { for (cur = 0; cur < N3OVP_N && strcmp(pl[cur].key, v); ++cur) {} if (cur < N3OVP_N) { cur = -1; continue; } for (cur = 0; cur < AOS_N && strcmp(k_ao_spec[cur].key, v); ++cur) {} assert(cur < AOS_N); seen |= 1 << cur; }
        if (!strcmp(l, "Default") && !type[0]) keyDef = !strcmp(v, "O");
        if (cur < 0) continue;
        if (!strcmp(l, "Default")) assert(atoi(v) == k_ao_spec[cur].def);
        if (!strcmp(l, "Min")) assert(atoi(v) == k_ao_spec[cur].lo);
        if (!strcmp(l, "Max")) assert(atoi(v) == k_ao_spec[cur].hi);
        if (!strcmp(l, "Step")) assert(atoi(v) == k_ao_spec[cur].step);
    }
    fclose(f);
    assert(!N3OvpRowsIn(&k_ao_place, p, 0));
    assert(seen == (1 << AOS_SHIFT) - 1 && keyDef);  // every setting has a row; the key and its Shift are the [Hotkey] block
    snprintf(p, sizeof p, "%s\\Nioh3AttackNames.ini", dir);
    char full[MAX_PATH]; GetFullPathNameA(p, sizeof full, full, 0);
    for (int i = 0; i < AOS_N; ++i) assert(GetPrivateProfileIntA("AttackNames", k_ao_spec[i].key, -7, full) == (UINT)k_ao_spec[i].def);
    for (int i = 0; i < N3OVP_N; ++i) assert(GetPrivateProfileIntA("AttackNames", pl[i].key, -7, full) == (UINT)pl[i].def);
    GetPrivateProfileStringA("AttackNames", "HotKey", "", l, sizeof l, full); assert(!strcmp(l, "O"));
}
// ---- the picture: never outside the game picture, no name cut off, at every size and shape
static void Fit(HDC dc, int W, int H, int xPm, int size, const char* const* names, int n) {
    const AoLook k = AoLookFor(BnGeom(W, H, 0, 0).fontPx, 4, size);
    int x, y, pw = W, ph = W * 9 / 16; if (ph > H) { ph = H; pw = H * 16 / 9; }
    AoPlace(W, H, xPm, 200, &k, &x, &y);
    assert(x >= 0 && x + k.w <= (W - pw) / 2 + pw && y >= 0 && y + k.h <= H);
    HFONT f = CreateFontW(-k.textPx, 0, 0, 0, FW_BOLD, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia");
    const HGDIOBJ of = SelectObject(dc, f);
    for (int i = 0; i < n; ++i) {
        SIZE e; GetTextExtentPoint32A(dc, names[i], (int)strlen(names[i]), &e);
        const int x0 = AoLineX(&k, e.cx);
        assert(x0 >= k.minX && x0 + e.cx <= k.right);
        if (!i) assert(x0 == k.colX);  // a short name keeps the usual column
    }
    SelectObject(dc, of); DeleteObject(f);
}
static void Picture(void) {
    static const int res[][2] = {{1920, 1080}, {2560, 1440}, {2560, 1600}, {3840, 2160}, {1280, 720}, {3440, 1440}};
    static const int sizes[] = {16, 26, 36};
    const char* longest = "";
    char label[AO_NAME] = "";
    for (int i = 0; i < AO_SKILLS_N; ++i) if (strlen(k_ao_skills[i].name) > strlen(longest)) longest = k_ao_skills[i].name;
    for (int w = 0; w < AO_WEAPONS_N; ++w) for (int j = 0; j < k_ao_weapons[w].n; ++j)
        if (strlen(k_ao_weapons[w].lab[j].name) > strlen(label)) snprintf(label, sizeof label, "%s", k_ao_weapons[w].lab[j].name);
    const char* names[] = {"Mid Quick 1", "Switch Stance: Retribution", "Mountain Breaker: Lightning", longest, label};
    HDC dc = CreateCompatibleDC(0);
    for (int s = 0; s < 3; ++s) for (int r = 0; r < 6; ++r) for (int xp = 0; xp < 3; ++xp) Fit(dc, res[r][0], res[r][1], xp == 0 ? 0 : xp == 1 ? 790 : 950, sizes[s], names, 5);
    DeleteDC(dc);

    const AoLook k = AoLookFor(22, 4, 26);
    assert(k.textPx == 26 && k.h == 2 * k.padY + 4 * k.pitch && AoLookFor(44, 4, 26).textPx == 52);
    static uint32_t px[1200 * 400]; assert((size_t)k.w * k.h <= sizeof px / 4);
    AoList a; AoReset(&a);
    for (int i = 0; i < 6; ++i) AoPush(&a, "Mid Quick 1", AO_L_BASIC, 1000.0 + i * 300.0, 0);
    assert(AoAnimating(&a, 2550.0) && !AoAnimating(&a, 2900.0) && AoAlive(&a, 3000.0, 4, 8000.0) == 4 && !AoAlive(&a, 20000.0, 4, 8000.0));
    assert(AoRender(px, &k, &a, 3000.0, 4, 8000.0) == 4);
    int ink = 0; for (int i = 0; i < k.w * k.h; ++i) { ink += (px[i] >> 24) != 0; assert((px[i] & 0xFF) <= px[i] >> 24); }  // premultiplied
    assert(ink > 500);
    assert(AoRender(px, &k, &a, 20000.0, 4, 8000.0) == 0);
    for (int i = 0; i < k.w * k.h; ++i) assert(px[i] == 0);
    assert(AoKindRgb(AO_L_MA) == 0xFFD27A && AoKindRgb(AO_L_TA) == 0xD38CFF && AoKindRgb(AO_L_BASIC) == 0xECE8DE && AoKindRgb(AO_L_UNKNOWN) == 0xA8A8AA);
}
int main(int argc, char** argv) {
    if (argc < 2) { printf("an_calc_test <mod/attacknames folder>\n"); return 2; }
    Names(); Offsets(); Tables(); Settings(argv[1]); Picture();
    printf("an_calc_test: all passed (%d skill names, %d weapons)\n", AO_SKILLS_N, AO_WEAPONS_N);
    return 0;
}
