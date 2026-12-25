// chara_file_test.c - character -> move file table (chara_file_gen.h) and the grab starts of the DLC files.
#include <assert.h>
#include <stdio.h>
#include "../../ai/reactions_data_gen.h"
#include "../../ai/chara_file_gen.h"
#include "../../ai/grab_init_gen.h"
#include "../../ai/squad_rules_data_gen.h"
static uint32_t FileKey(uint32_t chr) { const int f = CfFileOf(chr); return f >= 0 ? kRxFileKey[f] : (uint32_t)f; }
static int HasInit(uint32_t file, uint32_t init) { for (int i = 0; i < GI_N; ++i) if (kGi[i].file == file && kGi[i].init == init) return 1; return 0; }
static int Grab(uint32_t file, uint32_t id) { for (int f = 0; f < RX_NFILES; ++f) if (kRxFileKey[f] == file) for (int i = kSqGRABOff[f]; i < kSqGRABOff[f + 1]; ++i) if (kSqGRAB[i].id == id) return 1; return 0; }
int main(void) {
    for (int i = 0; i < CF_N; ++i) { assert(!i || kCfChar[i - 1].key < kCfChar[i].key); assert(kCfChar[i].file == 0xFFFF || kCfChar[i].file < RX_NFILES); }
    assert(FileKey(663148) == 0xBB272FEBu);   // Flying Bolt: the vote says Takurobi
    assert(FileKey(766716) == 0x88643664u);   // Takurobi
    assert(FileKey(272983) == 0x9EC60595u && FileKey(774101) == 0xFD292269u);   // the two Garappa
    assert(FileKey(279367) == 0x28900D68u && FileKey(149808) == 0x38CE6BC7u && FileKey(859974) == 0x591BC770u);
    assert(FileKey(240622) == 0xA204F078u && FileKey(715969) == 0x45D2ACC0u);   // alchemists: hands-off files
    assert(CfFileOf(224415) == -2 && CfFileOf(358668) == -2);   // Amakusa Shiro, Yatsu-no-Kami: not in the tables
    assert(FileKey(100702) == 0xD44F5CA1u && FileKey(161580) == 0xA4DE8500u);   // Scampuss and the second Onryoki: the class of their twin file
    assert(CfFileOf(1) == -1);
    assert(HasInit(0x28900D68u, 0x4E4B) && HasInit(0x38CE6BC7u, 0x5078) && HasInit(0x9EC60595u, 0x4E33) && HasInit(0xFD292269u, 0x4E33) && HasInit(0x2C7F6F72u, 0xC6F) && HasInit(0x591BC770u, 0xC7C));
    assert(!Grab(0x591BC770u, 0x12) && !Grab(0x98A39544u, 0x12) && Grab(0x9EC60595u, 0x1700) && Grab(0xFD292269u, 0x1702));
    printf("chara_file_test: ok (%d characters, %d grab rows)\n", CF_N, (int)GI_N); return 0;
}
