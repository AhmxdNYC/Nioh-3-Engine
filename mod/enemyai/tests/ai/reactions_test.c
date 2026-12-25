// reactions_test.c - [Reactions] pure logic, no game: link-data lookups, file vote, neutral guard, odds, learned distances,
// move choice, learned-file parse / format (TSV and the Cheat Engine Lua). Uses the real src/reactions.h with RX_PURE_ONLY.
// Build: zig cc -target x86_64-windows-gnu -O0 tests/reactions_test.c -o reactions_test.exe   (or any host cc: no Windows calls)
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG  // Zig -O2 defines it; harness assertions must execute.
#include <assert.h>
#define RX_PURE_ONLY
#include "../../ai/reactions.h"

static int FileOf(const char* key8) { return RxFileByKey((uint32_t)strtoul(key8, 0, 16)); }
static RxLearnTab T;  // big (4096 entries): static, not on the stack

int main(void) {
    // 1. triggers: the live-proven ids of CE v7 and nothing else
    assert(RxTriggerBit(0x1FA7) == RX_T_HEAL && RxTriggerBit(0x28B6) == RX_T_TALISMAN);
    assert(RxTriggerBit(0x28FD) == RX_T_ITEM && RxTriggerBit(0x2717) == RX_T_ITEM && RxTriggerBit(0x853B) == RX_T_NINJUTSU);
    assert(RxTriggerBit(0x450) == RX_T_SWITCH && RxTriggerBit(0x44F) == RX_T_SWITCH && RxTriggerBit(0x3BB) == RX_T_BOW);
    assert(RxTriggerBit(0x1FAA) == 0 && RxTriggerBit(0x6248) == 0 && RxTriggerBit(0) == 0);
    assert(RxTriggerBit(0x42F1) == RX_T_SPIRIT && RxTriggerBit(0x42DF) == RX_T_SPIRIT && RX_T_ALL == 127);   // rule 7: guardian spirit skill (2026-12-03)

    // 2. odds by engaged enemies (live-tuned 60 / 40 / 35)
    assert(RxChance(0, 60, 40, 35) == 60 && RxChance(1, 60, 40, 35) == 60 && RxChance(2, 60, 40, 35) == 40);
    assert(RxChance(3, 60, 40, 35) == 35 && RxChance(9, 60, 40, 35) == 35);

    // 3. link data: tables sorted and consistent
    for (int i = 1; i < RX_NHASH; ++i) assert(kRxHash[i - 1].h < kRxHash[i].h);
    for (int f = 0; f < RX_NFILES; ++f) {
        assert(kRxPokeOff[f] <= kRxPokeOff[f + 1] && kRxBusyOff[f] <= kRxBusyOff[f + 1]);
        for (uint32_t i = kRxBusyOff[f] + 1; i < kRxBusyOff[f + 1]; ++i) assert(kRxBusy[i - 1].id < kRxBusy[i].id);
    }
    assert(RxFindHash(0) < 0 && RxFindHash(0xFFFFFFFFu) < 0);
    { const int k = RxFindHash(kRxHash[RX_NHASH / 2].h); assert(k == RX_NHASH / 2); }

    // 4. known files from the CE session: spear soldier EEB022BC (forced 0x4E48 live) and katana C36664C0
    const int spear = FileOf("EEB022BC"), kat = FileOf("C36664C0");
    assert(spear >= 0 && kat >= 0);
    assert(RxIsPoke(spear, 20036) || RxIsPoke(spear, 20037) || RxIsPoke(spear, 20040));  // learned spear pokes are pool moves
    { int last = 0; assert(RxBusyLast(spear, 20036, &last) && last >= 0); }                // an attack with a known last frame
    assert(!RxIsPoke(kat, 0x6229) && !RxIsPoke(kat, 0x62BA));                            // stance change / Ki pulse never in a pool

    // 5. file vote: most votes wins; a tie goes to the file whose row count matches the scanned block
    {
        static uint16_t v[RX_NFILES];
        memset(v, 0, sizeof v); assert(RxBestFile(v, 10) == -1);
        v[3] = 5; v[7] = 9; assert(RxBestFile(v, 10) == 7);
        memset(v, 0, sizeof v); v[3] = 9; v[7] = 9;
        const int rows = kRxNRows[7];
        // file 7 matches the block exactly; file 3 only wins the tie if its row count matches just as well (then lowest index)
        assert(RxBestFile(v, rows) == ((int)kRxNRows[3] == rows ? 3 : 7));
    }

    // 6. neutral guard
    assert(RxEngineMotion(9100) && RxEngineMotion(9000) && RxEngineMotion(9199) && !RxEngineMotion(8999) && !RxEngineMotion(9200) && !RxEngineMotion(3300) && !RxEngineMotion(1080));
    assert(RxState(30000, 1, 1, 40, 10.0f) == RX_ST_REACT);   // hit reaction: never
    assert(RxState(64100, 2, 0, -1, 10.0f) == RX_ST_BUSY && RxState(41030, 2, 0, -1, 10.0f) == RX_ST_BUSY && RxState(51010, 1, 1, 40, 10.0f) == RX_ST_BUSY && RxState(30102, 2, 1, 40, 10.0f) == RX_ST_REACT && RxState(65535, 2, 0, -1, 0) == RX_ST_REACT);   // attacks with high motion numbers
    assert(RxState(4100, 0, 1, 40, 10.0f) == RX_ST_FREE);     // guard off
    assert(RxState(4100, 1, 0, -1, 0.0f) == RX_ST_FREE);      // not an attack (idle / move): free
    assert(RxState(4100, 1, 1, 40, 99.0f) == RX_ST_BUSY);     // strict: an attack is busy to the end
    assert(RxState(4100, 2, 1, 40, 39.0f) == RX_ST_BUSY);     // relaxed, before the last hit frame
    assert(RxState(4100, 2, 1, 40, 41.0f) == RX_ST_TAIL);     // relaxed, recovery tail
    assert(RxState(4100, 2, 1, 32767, 500.0f) == RX_ST_BUSY); // open-ended move never has a tail
    assert(RxState(4100, 2, 1, -1, 500.0f) == RX_ST_BUSY);    // unknown last frame: busy

    // 7. learned distances: last 8 kept, lower median
    memset(&T, 0, sizeof T);
    for (int i = 0; i < 10; ++i) assert(RxLearnAdd(&T, spear, 20036, 100 * (i + 1)));  // 100..1000 -> keeps 300..1000
    { RxLearn* e = RxLearnFind(&T, spear, 20036); assert(e && e->n == 8); assert(RxMedian(e) == 600); }
    assert(T.n == 1 && T.dirty);
    assert(!RxLearnAdd(&T, -1, 1, 100) && !RxLearnAdd(&T, spear, 1, -5));

    // 8. move choice: learned within tolerance, else close poke within reach, else nothing (never a punish that cannot reach)
    {
        memset(&T, 0, sizeof T); uint32_t rng = 1234; int why = -1;
        RxLearnAdd(&T, spear, 20036, 400); RxLearnAdd(&T, spear, 20036, 420);
        const int poke = RxIsPoke(spear, 20036);
        uint32_t id = RxChooseMove(&T, spear, 430, 300, 150, &rng, &why);
        if (poke) assert(id == 20036 && why == RX_MV_LEARNED);
        id = RxChooseMove(&T, spear, 800, 300, 150, &rng, &why); assert(id == 0 && why == RX_MV_FAR);
        id = RxChooseMove(&T, spear, 200, 300, 150, &rng, &why);
        assert(why == RX_MV_CLOSE && RxIsPoke(spear, id));
        id = RxChooseMove(&T, -1, 200, 300, 150, &rng, &why); assert(id == 0 && why == RX_MV_NOFILE);
    }

    // 9. learned file: the CE snapshot (2026-12-02) parses, our TSV round-trips
    {
        static const char lua[] =
            "-- learned by Nioh3_Reactions\nRX_LEARNED = {\n"
            "  [\"4CFC2E99\"] = {[20057]={235,239},},\n"
            "  [\"EEB022BC\"] = {[20160]={111,144},[20097]={430,302,320,87,95},},\n"
            "  [\"FFFFFFFF\"] = {[1]={5},},\n}\n";   // unknown file: skipped
        memset(&T, 0, sizeof T);
        assert(RxLearnParseLua(&T, lua) == 3 && T.n == 3 && !T.dirty);
        RxLearn* e = RxLearnFind(&T, spear, 20097); assert(e && e->n == 5 && RxMedian(e) == 302);
        char* txt = RxLearnFormat(&T); assert(txt);
        static RxLearnTab U; memset(&U, 0, sizeof U);
        assert(RxLearnParseTsv(&U, txt) == 3 && U.n == 3);
        RxLearn* u = RxLearnFind(&U, spear, 20097); assert(u && u->n == 5 && RxMedian(u) == 302);
        // full ring: order kept oldest-first so a reload keeps the same "last 8"
        for (int i = 0; i < 9; ++i) RxLearnAdd(&T, spear, 20160, 1000 + i);
        free(txt); txt = RxLearnFormat(&T); memset(&U, 0, sizeof U); RxLearnParseTsv(&U, txt);
        // 20160 now holds 111,144 + 1000..1008 -> kept 1001..1008; after the reload one more sample must push out 1001, not 1008
        RxLearnAdd(&U, spear, 20160, 5000);
        u = RxLearnFind(&U, spear, 20160); int has1001 = 0, has1008 = 0;
        for (int k = 0; k < u->n; ++k) { has1001 |= u->d[k] == 1001; has1008 |= u->d[k] == 1008; }
        assert(u->n == 8 && !has1001 && has1008);
        free(txt);
    }

    // 10. exclusions: every listed never-touch / boss file exists in the link data; the categories land where expected
    assert(RxExclInit() == 72);   // every listed boss / never-touch key except Saoirse 7880FF77, whose file is not in this link data
    assert(RxExcl(FileOf("CE81267D")) == RX_EX_NEVER && RxExcl(FileOf("52D75C87")) == RX_EX_NEVER);   // Scampuss, Sudama
    assert(RxExcl(FileOf("A4DE8500")) == RX_EX_BOSS && RxExcl(FileOf("0DF39322")) == RX_EX_BOSS);     // Onryoki, Gozuki
    assert(RxExcl(spear) == RX_EX_NONE && RxExcl(FileOf("4D7175D7")) == RX_EX_NONE && RxExcl(-1) == RX_EX_NONE);  // soldier, Jailer

    // 11. boss vs regular instance (RxSkipFor): never-touch always skipped; yokai-boss types only with a boss bar; other boss bars by setting
    assert(RxHostileTeam(1) && RxHostileTeam(3) && !RxHostileTeam(0) && !RxHostileTeam(2) && !RxHostileTeam(-999));   // companions, neutrals and freed actors are no enemies
    assert(RxSkipFor(RX_EX_NEVER, 0, 1) && RxSkipFor(RX_EX_NEVER, 1, 1));
    assert(RxSkipFor(RX_EX_BOSS, 1, 1) && !RxSkipFor(RX_EX_BOSS, 0, 1));       // boss-bar Gozuki skipped, a regular Gozuki placement joins
    assert(!RxSkipFor(RX_EX_NONE, 1, 1) && RxSkipFor(RX_EX_NONE, 1, 0));       // boss Yasha joins with Bosses = 1, not with 0
    assert(!RxSkipFor(RX_EX_NONE, 0, 0));                                      // regular enemies always join

    puts("reactions_test: ALL OK");
    return 0;
}
