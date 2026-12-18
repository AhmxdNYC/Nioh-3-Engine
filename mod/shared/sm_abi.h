// Style Meter ABI (TASK #196044). Training and Boss Rematch call this table.
// They do not include style_meter_game.h and they do not link the DLL.
#ifndef N3_SM_ABI_H
#define N3_SM_ABI_H
#include <stdint.h>
#include <windows.h>
#define N3_STYLEMETER_VERSION 1
#ifndef N3_SM_ABI_NO_PAD
#include "../style_meter/style_padpoll.h"
#include "../style_meter/style_tmtm.h"
#endif
typedef struct StyleMeterApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    void (*IniPoll)(void);
    void (*Capture)(void);
    void (*Feed)(double gdt);
    void (*HpEvent)(uint64_t hp, int raw, uint64_t hit);
    void (*KiEvent)(uint64_t K, float amt, uint64_t hit);
    int (*WeaponSlot)(void);
    int (*ScoreBosses)(void);
    int (*ScoreBoss)(int i, char* name, int cap);
    int (*ScoreText)(int i, int j, char* out, int cap);
    int (*ScoreShowCard)(int i, int j);
    int (*ScoreDelete)(int i, int j);
    int (*StyleKeys)(void);
    int (*StyleGet)(int what);
    int (*StyleSet)(int what, int value);
} StyleMeterApi;
#endif
