// report_ctx.h - what a mod's state looks like in a crash / snapshot report, as Core v4 ctx keys (rules 3 / 12 / 13: the report
// writer, EngineFix's crashreport.cpp, looks no mod up and calls no mod's exports). C and C++. No code that runs.
// Each owner publishes its own keys every N3_REPORT_REFRESH_MS and sets its beat (GetTickCount64 ms) last; the report prints a
// section only when the beat is younger than N3_REPORT_FRESH_MS (else "not running"). Values are int64; text (boss names, the fight
// list) stays in the owner's own log (Nioh3Training.log FIGHT lines), which the report upload tails.
#pragma once
#define N3_REPORT_REFRESH_MS 1000
#define N3_REPORT_FRESH_MS   5000
// Training (mod/training)
#define N3_REPORT_TR_BEAT    "report.tr.beat"
#define N3_REPORT_TR_VERSION "report.tr.version"  // Nioh3Training version number
#define N3_REPORT_TR_MODE    "report.tr.mode"     // 0 none, 1 Boss Match, 2 Practice
#define N3_REPORT_TR_ACTIVE  "report.tr.active"   // bit 0 session, bit 1 a summoned boss alive
#define N3_REPORT_TR_SLOTS   "report.tr.slots"    // boss slots (<= N3_REPORT_TR_SLOT_MAX are published)
#define N3_REPORT_TR_SLOT_MAX 8
// per slot s (0 .. slots-1): chr (0 = empty), live (the vitals read: 1 live, <= 0 not), hp / hpmax, ki / kimax (whole Ki),
// cfg = infHP | infKi << 1 | HP% << 8 | Ki% << 20
#define N3_REPORT_TR_SLOT_FMT "report.tr.s%d.%s"  // %s: chr, live, hp, hpmax, ki, kimax, cfg
// Boss Rematch (mod/bossrush/one)
#define N3_REPORT_BR_BEAT    "report.br.beat"
#define N3_REPORT_BR_INMATCH "report.br.in_match"  // 1 while a Boss Match replay / Fight now / native practice attempt runs
#define N3_REPORT_BR_VERSION "report.br.version"  // ADDON_VERSION "a.b.c" as a * 10000 + b * 100 + c
