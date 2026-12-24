// #69771: guard the common HP damage entry, not only hit-apply's 329890 call.
// Native 787268 writes death at hp+10 and zero at hp+20 before tick refills.
// Uses the current player identity on EVERY call; no cached actor survives load.
typedef uint64_t (*PhDamageFn)(uint64_t, int, uint8_t, uint8_t);
#include "../../shared/pattern_skip.h"  /* #163749: PSkip_Off on a pattern miss (also when a test includes this header alone) */
#ifndef PH_EXTRA_PROTECTION
#define PH_EXTRA_PROTECTION() 0
#endif
#ifndef PH_MODE
#define PH_MODE() (g_cfg_cantdie)
#endif
#ifndef PH_FBR_LIVE
#define PH_FBR_LIVE() 0
#define PH_FBR_APPLY(hp, dmg) (dmg)
#endif
#ifndef PH_NODEATH_PROTECT
#define PH_NODEATH_PROTECT() 0
#endif
// GH #158 (#128707): native NoDeath (keep 1) covers combat hits only; a world kill (fall / void, native hazard
// flag set) reaches this entry with keep 0 and empties the bar, so a NoDeath session saw HP 0 and retried forever.
// NoDeath ON and Infinite health OFF: a hazard hit is cut to 0 and left to the pump rescue (warp to safe ground);
// any other hit keeps the native NoDeath floor of 1 HP. Combat damage below the bar is untouched.
static int PhNoDeathDamage(int hazard,uint64_t cur,int dmg) {
    if (dmg<=0 || !cur) return dmg;
    if (hazard) return 0;
    return (uint64_t)dmg>=cur ? (int)(cur-1) : dmg;
}
// human 2026-12-20 Can't die (player_hp.h PhCantDieHit): plan the hit on the player's HP object, write the 'full HP first' preset, log it.
// Both hooks call this (329890 in the hit apply first, then the 787268 entry for every caller, where it is then a no-op). Returns the damage.
static volatile LONG g_cd_saves;  // g_cd_hit_t / g_cd_hit_saved (player_hp.h) feed CdTraceTick (training_session.h)
static int PhCantDieApply(uint64_t hp, int dmg, const char* where) {
    int64_t cur = 0, mx = 0;
    __try { cur = *(volatile int64_t*)(hp + 0x20); mx = *(volatile int64_t*)(hp + 0x18); } __except (EXCEPTION_EXECUTE_HANDLER) { return dmg > 0 ? 0 : dmg; }
    uint64_t pre = 0; const int d0 = dmg;
    dmg = PhCantDieHit(cur > 0 ? (uint64_t)cur : 0, mx > 0 ? (uint64_t)mx : 0, dmg, &pre);
    if (pre) { __try { *(volatile int64_t*)(hp + 0x20) = (int64_t)pre; } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    if (d0 > 0) {  // the same hit passes here up to 3 times (930C20 pre-check, 329890, 787268 entry): a later 'ordinary' pass must not relabel a saved hit
        const uint32_t now = (uint32_t)GetTickCount();
        if (pre || dmg != d0) { g_cd_hit_t = now; g_cd_hit_saved = 1; g_cd_last_out = dmg; }
        else if (!(g_cd_hit_saved && d0 == g_cd_last_out && now - (uint32_t)g_cd_hit_t <= 100)) { g_cd_hit_t = now; g_cd_hit_saved = 0; g_cd_last_out = -1; }  // same saved hit again (its capped damage): keep the label
    }
    if (pre || dmg != d0) {
        const LONG n = InterlockedIncrement(&g_cd_saves);
        if (n <= 40 || n % 50 == 0) Log("CANTDIE SAVE #%ld (%s): hit %d on HP %lld / %lld would %s -> HP set to %lld first, hit lands as %d, HP after %lld (%d %% of max; the game's low-HP band <= %d %% never reached: no dying / low-HP reaction)",
            n, where, d0, (long long)cur, (long long)mx, (int64_t)d0 >= cur ? "kill" : "end in the low-HP band", (long long)(pre ? (int64_t)pre : cur), dmg,
            (long long)((pre ? (int64_t)pre : cur) - dmg), mx > 0 ? (int)((((pre ? (int64_t)pre : cur) - dmg) * 100) / mx) : -1, PH_LOW_PCT);
    }
    return dmg;
}
static PhDamageFn g_ph_damage_original;
static volatile LONG g_ph_entry_state, g_ph_entry_cuts;
static const uint8_t kPhDamagePrologue[17]={
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x83,0x79,0x10,0x01,0x48,0x8B,0xD9
}; // five whole instructions; no RIP-relative data or branch
static __attribute__((noinline)) uint64_t PhDamageEntry(uint64_t hp,int dmg,uint8_t keep,uint8_t p4) {
    const int cdMode = PH_MODE();  // human 2026-12-18: Can't die is off in online play outside a session
    const int protected_player = cdMode || PH_EXTRA_PROTECTION();
    if (protected_player && hp && dmg>0) {
        uint64_t player=PlayerChar(), stats=0;
        if (player && PhCanBlock(player) && Rd64(player+0x3A0,&stats) && stats && stats+0x38==hp) {
            PhNoteHazard(player); // recover on the pump, never teleport inside native damage
            const int before=dmg;
            if (cdMode==PH_CANTDIE) dmg=PhCantDieApply(hp,dmg,"HP damage entry 787268");  // human 2026-12-20: never into the game's low-HP band
            else dmg=PhDamageCut(protected_player,1,1,dmg);
            if (dmg!=before) {
                LONG n=InterlockedIncrement(&g_ph_entry_cuts);
                uintptr_t caller=(uintptr_t)__builtin_return_address(0);
                if(n<=20 || n%100==0) Log("INFHP ENTRY #%ld: player HP damage %d -> %d before native death check; caller %llX keep %u p4 %u",n,before,dmg,
                    (unsigned long long)(caller>=B && caller<B+g_imgSize ? caller-B : 0),keep,p4);
            }
        }
    }
    else if (!protected_player && PH_FBR_LIVE() && hp && dmg>0) {  // user 2026-12-23 field boss instant reset (fieldboss_hit.h)
        uint64_t player=PlayerChar(), stats=0;
        if (player && PhCanBlock(player) && Rd64(player+0x3A0,&stats) && stats && stats+0x38==hp) dmg=PH_FBR_APPLY(hp,dmg);
    }
    else if (!protected_player && PH_NODEATH_PROTECT() && hp && dmg>0) {
        uint64_t player=PlayerChar(), stats=0;
        if (player && PhCanBlock(player) && Rd64(player+0x3A0,&stats) && stats && stats+0x38==hp) {
            const int hazard=PlayerNativeHazard(player), before=dmg;
            uint64_t cur=0; __try { cur=*(volatile uint64_t*)(hp+0x20); } __except(EXCEPTION_EXECUTE_HANDLER) { cur=0; }
            if (hazard) PhNoteHazard(player);
            dmg=PhNoDeathDamage(hazard,cur,dmg);
            if (dmg!=before) {
                LONG n=InterlockedIncrement(&g_ph_entry_cuts);
                uintptr_t caller=(uintptr_t)__builtin_return_address(0);
                if(n<=20 || n%100==0) Log("INFHP ENTRY #%ld: NoDeath %s: player HP damage %d -> %d (HP %llu); caller %llX keep %u p4 %u",n,hazard ? "world kill" : "lethal hit floor",
                    before,dmg,(unsigned long long)cur,(unsigned long long)(caller>=B && caller<B+g_imgSize ? caller-B : 0),keep,p4);
            }
        }
    }
    // Native result and both flags preserved. Heals, OFF and non-player damage
    // use the same original function. Already dead actors are never revived.
    return g_ph_damage_original(hp,dmg,keep,p4);
}
static int PhDamageEntryInstall(void) {
    if (g_ph_entry_state) return g_ph_entry_state==1;
    const uintptr_t rva=Grva(0x787268);
    uint8_t* site=(uint8_t*)(B+rva);
    if(!rva || memcmp(site,kPhDamagePrologue,sizeof kPhDamagePrologue)) {
        g_ph_entry_state=-1; Log("INFHP ENTRY 787268 unavailable: prologue mismatch; call-site protection only"); PSkip_Off("Training", "INFHP ENTRY 787268", "PlayerCantDie");  /* #163749 */ return 0;
    }
    uint8_t* trampoline=(uint8_t*)VirtualAlloc(0,64,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    if(!trampoline) { g_ph_entry_state=-1; Log("INFHP ENTRY unavailable: trampoline allocation failed"); return 0; }
    memcpy(trampoline,site,sizeof kPhDamagePrologue);
    uint8_t* j=trampoline+sizeof kPhDamagePrologue;
    j[0]=0xFF; j[1]=0x25; *(uint32_t*)(j+2)=0; *(uint64_t*)(j+6)=(uint64_t)(site+sizeof kPhDamagePrologue);
    FlushInstructionCache(GetCurrentProcess(),trampoline,64);
    DWORD old;
    if(!VirtualProtect(site,sizeof kPhDamagePrologue,PAGE_EXECUTE_READWRITE,&old)) {
        VirtualFree(trampoline,0,MEM_RELEASE); g_ph_entry_state=-1; Log("INFHP ENTRY unavailable: site protection failed"); return 0;
    }
    // Publish original before redirecting the first possible native caller.
    g_ph_damage_original=(PhDamageFn)trampoline; MemoryBarrier();
    uint8_t patch[sizeof kPhDamagePrologue]; memset(patch,0x90,sizeof patch);
    patch[0]=0x48; patch[1]=0xB8; *(uint64_t*)(patch+2)=(uint64_t)PhDamageEntry; patch[10]=0xFF; patch[11]=0xE0;
    memcpy(site,patch,sizeof patch); VirtualProtect(site,sizeof patch,old,&old);
    FlushInstructionCache(GetCurrentProcess(),site,sizeof patch);
    g_ph_entry_state=1; Log("INFHP ENTRY 787268 installed: all HP-damage callers, player only, live toggle, heals/boss damage unchanged"); return 1;
}
