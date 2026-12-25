"""Bosses and Training: no option gets lost while its menus are put together.
Every row that Boss Match, Boss Rush, Training, Player and Combo Trials had on 2026-12-23, and every ini key and hotkey they
read, is still in the code of the four mods. Boss Match is One boss, a part of Boss Rush, since then: its row "Boss Match difficulty" is called
"Journey", "Leave Boss Match" is "Leave the fight" and "Startup settings" is "Advanced". A row may move to another page or mode; to take one away, take it out here too.
python3 -I mod/bossrush/tests/all_rows_test.py"""
import re
import sys
from pathlib import Path

MOD = Path(__file__).resolve().parents[2]
PLACES = {  # where a row of this mode may be written
    "Boss Match": ("bossrush/one",),
    "Boss Rush": ("bossrush", "common/boss_run"),
    "Training": ("Nioh3Training", "training", "practice", "tools/bosses"),
    "Combo Trials": ("combotrials",),
    "Soul Cores": ("soulcores", "soul_cores"),
}
ROWS = {
    "Boss Match": """
Level Sync
Journey:
Leave the fight
Leave Picture Scroll
List:
Staged start
Full climb
Final wave
Fight now
Shrine before the boss
Reset to defaults
Replay from the boss shrine
End mission replay
Open Battle Scroll replays
Play first owned Picture Scroll
Cancel pending replay
Fight again directly
Fight again after visiting the shrine
End stuck arena session
Return to where I was
Advanced
Decrypt wait seconds
Start cleared replay directly
Show hidden duels in replay
Show every catalogue boss
Allow unverified boss routes
Keep my items and gear in arenas
Boss start-point actions
Arena warp fallback
Arena spawn override
Record arena positions
Remote tools pipe
Log boss events
Log replay requests
Log inventory additions
ShowUnverified
SelfTest
Catalog
Verified
Arenas
""",
    "Boss Rush": """
Start:
Record
Run:
Run arena
First boss's arena
Boss Rush HUD
HUD
left/right
up/down
HUD size
Edit custom run
Add a boss
Copy from
Clear the custom run
Difficulty
Modifiers
Boss Ki bar colours
Move cancelling
Cancel lock: chance to leave an attack early
Cancel lock: wait after leaving one
Base boss speed
Rhythm: pressure
Rhythm: more pressure under 40% HP
Faster attacks
Faster: speed
Slower attacks
Slower: speed
Overdrive attacks
Overdrive: speed
Boss health
Boss damage
Momentum: boss damage per later boss
Momentum: boss speed per later boss
End run
Clear the result
Return to where I was
Roguelike
Run code
Code:
Code of the
Take
Buffs
Deals
Curses
List:
Main story
Gauntlet
Era finales
Hardest 5
Era openers
Sengoku story
Heian story
Yamatai & Edo story
Bakumatsu story
Keian solos
Shimabara solos
Crucible yokai
Story warlords
Side duellists
Tag teams
Veteran Dojo
Quick 3 (random)
Random 5
Random 10
Everything
Base game
DLC bosses (story)
DLC 1: Keian
DLC 2: Shimabara
Era: Sengoku
Era: Heian
Era: Yamatai & Edo
Era: Bakumatsu
Yokai only
Humans only
Duos & groups
Dojo masters
Custom
""",
    "Training": """
Train in a boss arena
waits in the arena
No boss (empty arena)
Train here
Return to where I was
End stuck arena session
Active bosses
Add a boss
Remove all summoned bosses
Freeze fight
Step 1 frame
Reset fight
Dojo practice
Enemy health
Enemy start health
Enemies don't die
Refill all enemies now
Fight options
Boss death animation
Require final blow
Boss loot
No grapple in Ki break
Final blow ends after
He dies after
Summon a boss here
Add an enemy
First letter
Page
Reset to defaults
Stand still
Repeat last move
Repeat delay
Reset boss position
Remove this boss
Follow and target me
Between repeated moves
Wait before attacking
Repeat selected move
Show non-attack moves
Switch every boss to
Health and Ki
Infinite boss health
Infinite boss Ki
Set boss HP
Set boss Ki
Refill boss
Boss Ki
Sequences
Enter Dark Realm now
Dark Realm whole fight
Boss damage
Boss Ki drain
One-hit Ki break
Hold Ki break
Hold with negative Ki
Negative Ki depth
Log Ki breaks
HP / Ki numbers
Boss speed
Fight again
Player can't die
Beyond Infinity
Ki Pulse timing
Stone of Penance
Player stats
Infinite Ki
Infinite ninjutsu
Infinite soul cores
Player damage
Player Ki damage
Player animation speed
Arts Proficiency always full
Arts Proficiency never ends
""",
    "Soul Cores": """
Soul core damage
Soul core transform damage
""",
    "Combo Trials": """
Trial mode
Timing
Freeze after a mistake
Back to the start after a mistake
Refill everything on each try
Cheer me on
Sounds
Sound volume
Size
Left-right
Up-down
Opacity
Record a trial / stop
Weapon in your hand
Record a new trial
Stop and save the recording
Stop playing
Play
Show me
Rename
Delete
Letter
Erase the last letter
Save this name
Files that do not work
""",
}
KEYS = {  # settings and hotkeys, by the mod that reads them: in its ini file or in a [Hotkey] / [Row] of its manifest
    "Boss Match": """
AnyBoss ArenaCapture Arenas BossLog Catalog DecryptWaitSeconds DirectStart FightAgainDirect FightNow FightNowSpawn FightNowWarp
FightNudgeMs FightSettleMs HiddenDuels HostedFightTest IgnoreProgress InvLog LevelSync Pipe RematchLog SelfTest
SelfTestHoldMs SelfTestPlaceAt SelfTestStagedFinal ShowAll ShowUnverified TeleportCoverReleaseMs TeleportFastLoad TeleportGateMs
TeleportLoadingScreenEndMs Verified
""",
    "Combo Trials": """
Record Mode Strict Freeze BackToStart Refill Cheer Sounds SoundVolume Size X Y HotKey HotKeyShift
""",
    "Training": """
ArtsProficiencyAlwaysFull ArtsProficiencyNeverEnds AddRegularEnemies AggroFace AggroRangeCm AggroWalkTimeoutMs AreaWaitCrossMs AreaWaitMs AttackCooldownPct AttackCooldownScope
AttackRecoveryPct AutoArena AutoMoves AutoRetryOnDeath AwareDelayMs AwareFix AwareFlag BeatenRespawnMs BodyFade BodyFadeDelayMs
BossAggro BossBarAfterVisibleMs BossDistance BossGraceAfterCoverMs BossHoldMaxMs BossHotkeys BossHotkeysShift BossKeyDarkKeep
BossKeyDarkNow BossKeyInfHp BossKeyInfKi BossKeyKiBreak BossKeyKill BossKeyOneHp BossKeyRepeat BossKeyStill BossKeyThirdHp
BossKiDrainPerSec BossLoot BossNumbers BossNumbersX BossNumbersY BossRefillDelayMs BossSpeedPct BugKey Chr CollProbe
CoverReleaseMs CrossWorld CrossWorldAreaObjSkipMs CrossWorldBlockCells CrossWorldCellLoads CrossWorldEarlySwap
CrossWorldPlaceableSkip CrossWorldPlaceableSkipMaxMs CrossWorldPreload CrossWorldPreloadAfterSwitch CrossWorldPrewarm
CrossWorldPrewarmHoldMs CrossWorldPrewarmMission CrossWorldSettleMs CutsceneOnKill DamageDealtPct DamageTakenPct DeathBlowRequired
Distance Edit Enable Enabled EnemiesDontDie EnemyHealthPct Enlightened EntryLoadScreen FightNowArena FightNowSummon
FinisherKillTimeoutMs FrameMeterDrawCost FrameMeterUnfocused FrameProbe FreezeKey GateProbe GateProbeRadius GaugeStateReset
GoldKiBar GoldKiColors GoldKiDump GoldKiRGB GroupTurnLog GroupTurnsTogether HandMoves HoldKiBreak HoldKiBreakV2
Hotkeys HpBar IFrameBytes IFrameProbe InMs KeyBossNumbers KiBreakActBadIds KiBreakActFix KiBreakActFixGapMs KiBreakActFixMax
KiBreakActFixMode KiBreakActFixMs KiBreakActFixWindowMs KiBreakActGoodId KiBreakBareFix KiBreakBareMs KiBreakBlockDeathBlow
KiBreakGoldFadeMs KiBreakGoldUnbreak KiBreakHp0AiHold KiBreakHp0ClearDeathBlow KiBreakHp0FadeDelayMs KiBreakHp0Kneel
KiBreakHp0NonLethal KiBreakHp0Prime KiBreakHp0Reserve KiBreakHp0Stagger KiBreakHp0WindowMs KiBreakKneelBlockAll KiBreakLog
KiBreakNoFinisher KiDamageDealtPct KiFloorDepth KiLog KiPressProbe KillFadeDelayMs KillFadeFrames LoadScreen LoadingScreenEndMs
Log MaxHoldMs MaxMinutes MenuPause MinHoldMs Mission NearArenaMaxMs NearArenaOnly NearArenaRadius Nioh On OneHitKiBreak OutMs
OwnerActivate OwnerWaitMs PadPollFast PerceptionDiag PerceptionFix PlaceableWaitMs PlayerCantDie PlayerInfiniteKi
PlayerInfiniteNinjutsu PlayerInfiniteSoulCore PlayerKeyCantDie PlayerNoDeath PlayerSpeedPct PostTrace Preload PreloadAmbient
PreloadMax RepeatGapMs RepeatProbe RespawnOnWinMs ReturnGate ReturnGateAlways ReturnGateBlockDialog ReturnGateBlockNativePrompt
ReturnGateDistance ReturnGateFakeRecord ReturnGateGround ReturnGateHookScriptBox ReturnGateIds ReturnGateMaskHoldMs
ReturnGateMaskRadius ReturnGateOpenButtons ReturnGateOpenOnA ReturnGateRadius ReturnGateTouchMs ReturnGateZone
RewardProbe RushKiBarColors SessionNoDeath SettleMs Shogun SpawnVerify StableMs StartHealthPct StepKey StepPct StepSec
SummonNoDeath SummonPassiveMs TimeOfDayMin TokoyamiLog TwoBars Url WallRelease Weather X Y Yaw Z
""",
}
SHARED = ("shared", "common")  # rows that several mods write with the same code
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"((?:[^"\\\n]|\\.)*)"', re.S)


def texts(folder):
    """The words in the strings of a mod's code, no comments. Tests do not count."""
    out = []
    for f in sorted((MOD / folder).rglob("*")):
        if f.suffix not in (".h", ".cpp", ".ini") or {"tests", "build", "bin"} & set(f.relative_to(MOD).parts):
            continue
        code = f.read_text(encoding="utf-8", errors="replace")
        code = code.replace('" BR_NAME "', "Boss Rush")  # the shared run code takes the mode's name from its mod
        if f.suffix == ".ini":
            out += [line for line in code.splitlines() if not line.lstrip().startswith((";", "#"))]
        else:
            out += [m.group(1) for m in TOKEN.finditer(code) if m.group(1)]
    return out


def keys():
    """Every key of the four mods' ini files, and every key their manifests name."""
    out = set()
    for folder in ("bossrush", "Nioh3Training", "combotrials"):
        for f in (MOD / folder).glob("*.ini"):
            named = f.name == "manifest.ini"
            for k, v in re.findall(r"^[ \t]*(\w+)[ \t]*=[ \t]*(.*?)\s*$", f.read_text(encoding="utf-8-sig", errors="replace"), re.M):
                if not named or k == "Key":
                    out.add(v if named else k)
    return out


def missing(rows, have):
    # a row's text starts a string, or follows the mark of the selected row ("%s Text", "  Text")
    return [r for r in rows if not any(re.search(r"(?:^|[^\w])" + re.escape(r) + r"(?!\w)", t) for t in have)]


def main():
    shared = [t for p in SHARED if (MOD / p).is_dir() for t in texts(p)]
    bad = n = 0
    for mode, listed in ROWS.items():
        rows = [r.strip() for r in listed.splitlines() if r.strip()]
        have = shared + [t for p in PLACES[mode] for t in texts(p)]
        n += len(rows)
        for r in missing(rows, have):
            print(f"FAIL {mode}: '{r}' is gone")
            bad += 1
    there = keys()
    for mode, listed in KEYS.items():
        for k in listed.split():
            n += 1
            if k not in there:
                print(f"FAIL {mode}: the setting '{k}' is gone")
                bad += 1
    assert missing(["No such row at all"], ["No such row", "at all"]), "the test itself finds a lost row"
    print(f"{'FAIL' if bad else 'PASS'}: {n - bad} of {n} rows and keys of Bosses & Training are there")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
