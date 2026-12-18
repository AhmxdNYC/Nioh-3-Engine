// DPS Meter ABI (TASK #197455, human #197448: the DPS meter is its own mod, not part of Training).
// Nioh3DpsMeter.dll holds the meter (dps_meter_game.h). Training feeds it hits from its shared HP / Ki damage hooks and its pump
// (no second hook), and forwards the Nioh3Training_Dps* exports Boss Rematch's Player page calls. A missing DLL = no meter.
#ifndef N3_DPS_ABI_H
#define N3_DPS_ABI_H
#include <stdint.h>
#include <windows.h>
#define N3_DPSMETER_VERSION 1
#define N3_DPSMETER_HOST_VERSION 1
typedef struct DpsMeterApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    void (*IniPoll)(void);  // re-reads [DpsMeter] when the ini changed (menu tab rows), at most twice a second
    void (*Tick)(void);     // game thread pump, only while on
    void (*HpEvent)(uint64_t hp, int raw, uint64_t hit);
    void (*KiEvent)(uint64_t K, float amt, uint64_t hit);
    int (*Get)(void);
    int (*Set)(int on);
    int (*TimerGet)(void);
    int (*TimerSet)(int sec);
} DpsMeterApi;
// Training objects the DLL reads (filled by Nioh3DpsMeter_Attach). The DLL does not link Training.
typedef struct DpsHost {
    uint32_t version;
    volatile LONG* dps_on;         // Training's flag: its Ki hook only snapshots Ki while this is 1
    volatile LONG* pst_atk_ok;
    volatile LONG* pst_ki_hooked;
    volatile LONG* hpdmg_hooked;
    int (*HpDmgHookInstall)(const char*);
    void (*PstKiHookInstall)(void);
    int (*ActorDeadNow)(uint64_t, int*, uint64_t*, uint64_t*);
    int (*GateMenuOpen)(void);
} DpsHost;
#endif
