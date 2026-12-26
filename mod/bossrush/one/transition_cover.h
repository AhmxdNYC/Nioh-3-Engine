#pragma once
#include <cstdint>
#include "native_branch_entrances_gen.h"
// Presentation state only. Never owns native requests, recovery records or saves.
namespace transition_cover {
enum Phase : uint32_t { Off, AwaitPresent, AwaitNative, Loading, Ready, Failed, Cancelled };
struct Model {
    uint64_t token=0, deadline=0, requestedAt=0, attempt=0, settledAt=0, lastSample=0;
    uint64_t fightAt=0;  // since when a boss fight runs and the player can act, whoever the boss is
    uint32_t row=0, mission=0, start=0, placement=0, observedPlacement=0;
    Phase phase=Off;
    bool presented=false, issued=false, bossEntry=false, placementEntry=false, encounterObserved=false;
    const char* reason="";  // for the log
    const char* say="";     // for the player once the cover is gone; "" = nothing to tell him
    bool Active() const { return phase>=AwaitPresent && phase<=Loading; }
    bool Begin(uint64_t next,uint32_t r,uint32_t m,uint32_t s,uint32_t p,uint64_t now) {
        if(Active()||!next||!m||!s||!p)return false;
        *this={};token=next;row=r;mission=m;start=s;placement=p;
        // Measured Ally Yamagata load: 102.6s plus a second5.7s load.
        // This exact flow gets a finite180s budget, not a sliding freshness grace.
        const uint64_t budget=(m==0x1CBC && s==67064 && p==65092)?180000:90000;
        requestedAt=now;deadline=now+budget;phase=AwaitPresent;reason="Preparing covered transition";return true;
    }
    void End(Phase state,const char* why,const char* text){phase=state;reason=why;say=text;settledAt=0;}
    void End(Phase state,const char* why){End(state,why,state==Failed?kEarly:"");}
    static constexpr uint64_t kAnyBossMs=3000;
    static constexpr const char* kLate="The fight took too long to load. If no fight starts, leave it in the mod menu: Bosses, Boss Rush.";
    static constexpr const char* kEarly="The loading screen closed early. The boss fight goes on.";
    static constexpr const char* kNotStarted="The boss fight was not started. Please try again.";
    void Expire(uint64_t now){
        if(!Active())return;
        if(now<requestedAt || now>=deadline)End(Failed,deadline-requestedAt==180000?"Transition timed out after 180 s; native recovery remains owned":"Transition timed out after 90 s; native recovery remains owned",issued?kLate:kNotStarted);
        else if(phase==AwaitPresent && now-requestedAt>=5000)End(Failed,"Cover was not presented; no native request sent",kNotStarted);
    }
    bool Presented(uint64_t id,uint64_t now){
        Expire(now);if(id!=token||phase!=AwaitPresent)return false;
        presented=true;phase=AwaitNative;reason="Starting requested boss";return true;
    }
    bool Issue(uint64_t sequence){
        if(phase!=AwaitNative||!presented||issued||!sequence)return false;
        issued=true;attempt=sequence;return true;
    }
    void Wait(uint64_t ms){requestedAt+=ms;deadline+=ms;}  // time that was not the transition's
    void Cancel(uint64_t id){if(id==token&&Active())End(Cancelled,"Transition cover cancelled; native request is not cancelled","");}
    bool BranchRoute() const { return NativeBranchAlt(mission, start, placement) != 0; }
    bool PreplacedRoute() const { return mission==0x1A5E && start==5021112 && placement==5027806; }
    bool AllowsPlacement(uint32_t p) const {
        // The alternate is the other BossBattleMode placement on the one script
        // whose script_main tests mission flag 187. Not a general multi-boss list.
        const uint32_t alt = NativeBranchAlt(mission, start, placement);
        return p==placement || (alt && p==alt);
    }
    uint32_t ActorPlacement() const { return observedPlacement?observedPlacement:placement; }
    void PlayerState(uint64_t sequence,bool exact,bool known,bool notDead) {
        if(Active() && issued && sequence==attempt && exact && known && !notDead)
            End(Failed,"Player died during transition; native recovery remains owned","You died before the loading screen was gone.");
    }
    void Entry(uint64_t sequence,uint32_t m,uint32_t p,bool begin){
        if(!Active()||!issued||sequence!=attempt||m!=mission)return;
        if(begin) { if(placementEntry || !BranchRoute())bossEntry=true; }
        else if(AllowsPlacement(p)) {
            if(observedPlacement && observedPlacement!=p) {
                End(Failed,"Boss branch changed during transition; native recovery remains owned",kEarly);return;
            }
            observedPlacement=p;placementEntry=true;
        }
    }
    void Observe(uint64_t now,uint64_t sequence,bool matched,bool uncertain,bool valid,bool exactMission,
                 bool loading,bool player,bool paused,bool fightActive,bool controlReady,bool bossReady){
        Expire(now);if(!Active()||!issued)return;
        if(uncertain||sequence>attempt){End(Failed,"Native request refused or uncertain; recovery remains owned",kNotStarted);return;}
        if(sequence==attempt&&matched)phase=Loading;
        if(phase!=Loading){if(now-requestedAt>=10000)End(Failed,"Native request was not admitted; no automatic retry",kNotStarted);return;}
        // BFC230194A06 TeacherZakoRushCommon uses the already materialized
        // Duel boss, not Character::Create. bossReady is the caller's exact
        // placement double-read + active algorithm + native not-dead predicate.
        // Only this fresh mission entry may substitute that current observation.
        if(PreplacedRoute() && sequence==attempt && matched && valid && exactMission &&
           !loading && player && !paused && fightActive && controlReady && bossReady && bossEntry) {
            observedPlacement=placement;placementEntry=true;
        }
        if(sequence==attempt && valid && exactMission && encounterObserved && loading) {
            End(Failed,"Encounter reloaded during transition; native recovery remains owned",kEarly);return;
        }
        if(sequence==attempt && valid && exactMission && !loading && player && !paused && fightActive &&
           controlReady && bossReady && bossEntry && placementEntry)encounterObserved=true;
        const bool continuous=lastSample&&now>=lastSample&&now-lastSample<=500;
        lastSample=now;
        // A mission may begin with another boss than the listed one (RD617 draws one of four, RCB08 and RAC1F begin with a partner). A boss
        // fight in which the player can act is never hidden longer than this, long enough for the listed boss to be ready first.
        if(sequence!=attempt||!continuous||!valid||!exactMission||loading||!player||paused||!fightActive||!controlReady)fightAt=0;
        else if(!fightAt)fightAt=now;
        else if(now-fightAt>=kAnyBossMs&&!settledAt){End(Ready,"Boss fight and player control ready; the listed boss was not seen","");return;}
        if(sequence!=attempt||!continuous||!valid||!exactMission||loading||!player||paused||!fightActive||!controlReady||!bossReady||!bossEntry||!placementEntry){settledAt=0;return;}
        if(!settledAt)settledAt=now;
        if(now-settledAt>=500)End(Ready,"Requested boss and player control ready","");
    }
};
}
