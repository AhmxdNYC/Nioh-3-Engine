// sc_ini_defaults.h - Soul Cores keys of the shipped-default table (shared/ini_defaults.h). Moved out of Boss Rematch's
// ini_defaults_gen.h (tools plan S25) with their value history; same revision, so an ini migrated from Nioh3BossRematch.ini
// (its [IniDefaults] Rev comes along) is not moved twice. A new soul core default goes here, in the same form.
#pragma once
#include "../shared/ini_defaults.h"
#define SC_INI_DEFAULTS_REV 10899  /* next public version after shipped 1.8.88 (10888 still has SealBodyOpacity 60) */
static const IniDefHist kIniDefH9[] = {{10800, 0}, {10844, L"1"}};
static const IniDefHist kIniDefH10[] = {{10800, 0}, {10854, L"1"}};
static const IniDefHist kIniDefH11[] = {{10800, 0}, {10811, L""}};
static const IniDefHist kIniDefH12[] = {{10800, 0}, {10850, L"8D402:13"}};
static const IniDefHist kIniDefH13[] = {{10800, 0}, {10850, L"8D402:1"}};
static const IniDefHist kIniDefH14[] = {{10800, 0}, {10844, L"1.6"}};
static const IniDefHist kIniDefH15[] = {{10800, L"4"}, {10844, L"2"}};
static const IniDefHist kIniDefH16[] = {{10800, 0}, {10844, L"0"}};
static const IniDefHist kIniDefH17[] = {{10800, 0}, {10844, L"10"}};
static const IniDefHist kIniDefH18[] = {{10800, 0}, {10844, L"300"}};
static const IniDefHist kIniDefH19[] = {{10800, 0}, {10844, L"5"}};
static const IniDefHist kIniDefH20[] = {{10800, 0}, {10850, L"1500"}};
static const IniDefHist kIniDefH21[] = {{10800, 0}, {10844, L"0"}};
static const IniDefHist kIniDefH22[] = {{10800, 0}, {10844, L"1"}};
static const IniDefHist kIniDefH23[] = {{10800, 0}, {10844, L"6"}};
static const IniDefHist kIniDefH24[] = {{10800, 0}, {10852, L"200"}};
static const IniDefHist kIniDefH25[] = {{10800, 0}, {10854, L"2"}};
static const IniDefHist kIniDefH26[] = {{10800, 0}, {10854, L"0"}};
static const IniDefHist kIniDefH27[] = {{10800, 0}, {10854, L"0"}};
static const IniDefHist kIniDefH28[] = {{10800, 0}, {10854, L"0"}};
static const IniDefHist kIniDefH29[] = {{10800, L"300"}, {10844, L"0"}};
static const IniDefHist kIniDefH30[] = {{10800, 0}, {10826, L"200"}};
static const IniDefHist kIniDefH31[] = {{10800, 0}, {10826, L"1"}};
static const IniDefHist kIniDefH32[] = {{10800, 0}, {10811, L"0"}};
static const IniDefHist kIniDefH33[] = {{10800, 0}, {10821, L"150"}, {10844, L"0"}};
static const IniDefHist kIniDefH34[] = {{10800, 0}, {10844, L"80"}, {10854, L"100"}};
static const IniDefHist kIniDefH35[] = {{10800, 0}, {10844, L"200"}};
static const IniDefHist kIniDefH36[] = {{10800, 0}, {10844, L"700"}, {10850, L"0"}};
static const IniDefHist kIniDefH37[] = {{10800, 0}, {10850, L"1"}};
static const IniDefHist kIniDefH38[] = {{10800, 0}, {10850, L"60"}, {10889, L"80"}};
static const IniDefHist kIniDefH39[] = {{10800, 0}, {10854, L"1"}};
static const IniDefHist kIniDefH40[] = {{10800, 0}, {10854, L"20"}};
static const IniDefHist kIniDefH41[] = {{10800, 0}, {10854, L"2.5"}};
static const IniDefHist kIniDefH42[] = {{10800, 0}, {10854, L"6"}};
static const IniDefHist kIniDefH43[] = {{10800, 0}, {10854, L"15"}};
static const IniDefHist kIniDefH44[] = {{10800, 0}, {10854, L"1"}};
static const IniDefHist kIniDefH45[] = {{10800, 0}, {10854, L"60"}};
static const IniDefHist kIniDefH46[] = {{10800, 0}, {10854, L"3"}};
static const IniDefHist kIniDefH47[] = {{10800, 0}, {10811, L"1"}};
static const IniDefHist kIniDefH48[] = {{10800, 0}, {10862, L"1"}};
static const IniDefHist kIniDefH49[] = {{10800, 0}, {10862, L"300"}};
static const IniDefKey kScIniDefaults[] = {
    {L"Spirit", L"FormPreloadCores", L"1", kIniDefH9, 2},
    {L"Spirit", L"FormPreloadSmoke", L"1", kIniDefH10, 2},
    {L"Spirit", L"FormCoresOff", L"", kIniDefH11, 2},
    {L"Spirit", L"FormCoreSpeed", L"8D402:13", kIniDefH12, 2},
    {L"Spirit", L"FormCoresMove", L"8D402:1", kIniDefH13, 2},
    {L"Spirit", L"SealSpeed", L"1.6", kIniDefH14, 2},
    {L"Spirit", L"SealTailSpeed", L"2", kIniDefH15, 2},
    {L"Spirit", L"FormSteer", L"0", kIniDefH16, 2},
    {L"Spirit", L"FormSteerCm", L"10", kIniDefH17, 2},
    {L"Spirit", L"FormSteerTravelCm", L"300", kIniDefH18, 2},
    {L"Spirit", L"FormSteerMove", L"5", kIniDefH19, 2},
    {L"Spirit", L"FormSteerSpeed", L"1500", kIniDefH20, 2},
    {L"Spirit", L"FastSummonSpeed", L"0", kIniDefH21, 2},
    {L"Spirit", L"FastSummonStartSpeed", L"1", kIniDefH22, 2},
    {L"Spirit", L"FastSummonEndSpeed", L"6", kIniDefH23, 2},
    {L"Spirit", L"FastSummonPoseMs", L"200", kIniDefH24, 2},
    {L"Spirit", L"FastSummonPlayerSpeed", L"2", kIniDefH25, 2},
    {L"Spirit", L"FastSummonSpawnCm", L"0", kIniDefH26, 2},
    {L"Spirit", L"FastSummonSpawnSideCm", L"0", kIniDefH27, 2},
    {L"Spirit", L"FastSummonSpawnEarlyF", L"0", kIniDefH28, 2},
    {L"Spirit", L"SealIdleMinMs", L"0", kIniDefH29, 2},
    {L"Spirit", L"FormCrouchCancel", L"200", kIniDefH30, 2},
    {L"Spirit", L"FormCrouchCancelKeepCore", L"1", kIniDefH31, 2},
    {L"Spirit", L"SealExitAtLastHitMs", L"0", kIniDefH32, 2},
    {L"Spirit", L"SealExitOnHelperMs", L"0", kIniDefH33, 3},
    {L"Spirit", L"SealExitEndPct", L"100", kIniDefH34, 3},
    {L"Spirit", L"SealExitSettleMs", L"200", kIniDefH35, 2},
    {L"Spirit", L"SealExitAfterShotMs", L"0", kIniDefH36, 3},
    {L"Spirit", L"SealExitZero", L"1", kIniDefH37, 2},
    {L"Spirit", L"SealBodyOpacity", L"80", kIniDefH38, 3},
    {L"Spirit", L"FormShrink", L"1", kIniDefH39, 2},
    {L"Spirit", L"FormShrinkPct", L"20", kIniDefH40, 2},
    {L"Spirit", L"FormSizeTriggerX", L"2.5", kIniDefH41, 2},
    {L"Spirit", L"FormHugeTriggerX", L"6", kIniDefH42, 2},
    {L"Spirit", L"FormHugeShrinkPct", L"15", kIniDefH43, 2},
    {L"Spirit", L"FormScaleAttacks", L"1", kIniDefH44, 2},
    {L"Spirit", L"FormAttackOpacity", L"60", kIniDefH45, 2},
    {L"Spirit", L"FormAfterHitSpeed", L"3", kIniDefH46, 2},
    {L"SoulCore", L"CameraFollowVertical", L"1", kIniDefH47, 2},
    {L"SoulCore", L"CameraOnYokai", L"1", kIniDefH48, 2},
    {L"SoulCore", L"CameraSizeMaxPct", L"300", kIniDefH49, 2},
};
#define SC_INI_DEFAULTS_N 41
