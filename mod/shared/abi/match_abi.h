// match_abi.h - "match" service: what Nioh3BossRematch.dll tells other mods about its fight. C and C++. No code that runs.
// Users: the Style Meter's boss result card (style_meter/style_combo.h), Training's menu (training/menu/tr_match.h).
// No service = Boss Rematch off or not installed = no match runs. Every call is a lock-free read of one published value: any thread, no
// side effects, any number of readers. Append-only: a new field bumps the version (N3_SVC_HAS before use).
#ifndef N3_MATCH_ABI_H
#define N3_MATCH_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_MATCH_SVC "match"
#define N3_MATCH_SVC_VERSION 1u
#define N3MATCH_ENDED_MS 2000u  // phase() stays N3MATCH_ENDED this long after the end, so a reader polling slower than a frame sees it

enum { N3MATCH_IDLE = 0, N3MATCH_RUNNING = 1, N3MATCH_ENDED = 2 };                 // phase()
enum { N3MATCH_MODE_NONE = 0, N3MATCH_MODE_FIGHT = 1, N3MATCH_MODE_PRACTICE = 2 };  // mode()

typedef struct N3MatchSvc {
    N3SvcHeader hdr;             // N3_SVC_HDR(N3MatchSvc, N3_MATCH_SVC_VERSION)
    int32_t (*in_match)(void);   // 1 while a Boss Match replay, a Fight now or a native practice attempt runs, else 0
    int32_t (*phase)(void);      // N3MATCH_IDLE / _RUNNING / _ENDED (just ended)
    int32_t (*mode)(void);       // what runs: a Boss Match, or a practice attempt (its boss waits); N3MATCH_MODE_NONE when in_match() is 0
    // ---- append new fields below, bump N3_MATCH_SVC_VERSION ----
} N3MatchSvc;
N3_SVC_ASSERT_HDR(N3MatchSvc);

#endif  // N3_MATCH_ABI_H
