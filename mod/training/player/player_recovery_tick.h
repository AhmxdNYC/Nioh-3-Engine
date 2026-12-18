// Set when the void stand has been tried enough times. A later load clears the attempt
// counter, so this stays set until the next Fight now or the player is yanked back into the air.
static int g_ph_giveup, g_ph_anchor_dead;
#ifndef PH_NODEATH_PROTECT
#define PH_NODEATH_PROTECT() 0
#endif
#ifndef PH_RECOVER_MODE
#define PH_RECOVER_MODE() (g_cfg_cantdie)  // training.c: PhMode() (human 2026-12-18 online gate)
#endif
#ifndef PH_SAFE_START
#define PH_SAFE_START() ((void)0)
#endif
static inline __attribute__((always_inline)) void PhRecoverClock(void) {
    DWORD now=GetTickCount();
    if(now-g_ph_recovery_last>2000) g_ph_recovery_attempts=0;
    g_ph_recovery_last=now;
}
static inline __attribute__((always_inline)) void PhRecoverWarp(uint64_t player, float* p, int native) {
    // RecoverFull clears native hazard/death/controller state (204E038 -> 6028A4).
    // Warp resets the physics object and stream center, then reset the dead camera.
    g_ph_hazard_actor=player; // retain intent if Warp fails after RecoverFull clears native flags
    ++g_ph_recovery_attempts;
    PlayerRecoverFull();
    int ok=PlayerRecoveryWarp(p);
    if(ok>0) g_ph_hazard_actor=0;
    Log("INFHP RECOVERY native-hazard actor %p source %s pos %.0f %.0f %.0f warp %d",(void*)player,
        native==2 ? "fight anchor" : native ? "game recovery position" : "round start",p[0],p[1],p[2],ok);
}
static void PlayerHazardRecoverTick(void) {
    if (g_field_hold) return; // #89181: the open-world hold is re-placing the player; a void fall here is unloaded ground, not a death
    uint64_t player=PlayerChar(), hp=0, max=0;
    const uint8_t* gs=GameState();
    // GH #158: native NoDeath on is the same promise as Infinite health for a world kill (fall / void).
    if (!(PH_RECOVER_MODE() || PH_NODEATH_PROTECT()) || !player || !gs || gs[2]) {
        g_ph_hazard_actor=0;g_ph_native_death_actor=0;g_ph_recovery_player=0;g_ph_recovery_attempts=0;return;
    }
    if(g_ph_recovery_player!=player) {
        g_ph_recovery_player=player;g_ph_native_death_actor=0;g_ph_recovery_attempts=0;
    }
    if(g_ph_native_death_actor==player) return;
    if (g_ph_hazard_actor && g_ph_hazard_actor!=player) g_ph_hazard_actor=0;
    if (!PlayerNativeHazard(player) && g_ph_hazard_actor!=player) return;
    if (!PlayerHp(&hp,&max) || !max || !hp) return; // do not revive a native death already underway
    PhRecoverClock();
    if(g_ph_recovery_attempts>=4) {
        g_ph_giveup = 1; g_ph_anchor_dead = 1; // stop returning to a floorless stand; the cover reads g_ph_giveup
        PlayerAllowNativeHazardDeath(player); return;
    }
    float p[4]; int native=g_ph_recovery_attempts<2 && PlayerNativeRecoveryPos(p);
    if (NativeFightRecoverPos(p)) native = 2; // far start row: stay at the boss, not the mission respawn
    else if (!native) {
        if (!g_tr.active || !g_tr.hasStart) {PlayerAllowNativeHazardDeath(player);return;}
        PH_SAFE_START(); // GH #158: never the floorless round-1 pose
        memcpy(p,g_tr.pp,sizeof p);
        for(int i=0;i<4;i++) if(!isfinite(p[i])) {PlayerAllowNativeHazardDeath(player);return;}
    }
    PhRecoverWarp(player, p, native);
}
