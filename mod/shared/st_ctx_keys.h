// st_ctx_keys.h - Core ctx keys (ctx_set / ctx_get, n3engine/src/core_api.h) with the game's live load counters. Nioh3Streaming.dll writes
// them about four times a second while its [Profiler] LoadStats is on, a key only when its value changes. Reader: EngineFix's stall lines
// (heartbeat.cpp). Information for logs, never a decision. Absent (no Streaming, LoadStats off) = not measured: pass
// N3ST_LOAD_NONE / -1 and print "-". C and C++.
//   st.load.a / st.load.b   resource request manager A / B: N3StLoadPack(requests in flight, requests waiting)
//   st.load.inflates        zlib chunks being unpacked now
#ifndef N3_ST_CTX_KEYS_H
#define N3_ST_CTX_KEYS_H
#include <stdint.h>
#define N3CTX_ST_LOAD_A "st.load.a"
#define N3CTX_ST_LOAD_B "st.load.b"
#define N3CTX_ST_INFLATES "st.load.inflates"
#define N3ST_LOAD_NONE (-1)  // the default a reader passes, and what an unread manager is written as
static inline int64_t N3StLoadPack(int act, int pend) { return act < 0 || pend < 0 ? N3ST_LOAD_NONE : ((int64_t)act << 32) | (uint32_t)pend; }
static inline int N3StLoadAct(int64_t v) { return v < 0 ? -1 : (int)(v >> 32); }
static inline int N3StLoadPend(int64_t v) { return v < 0 ? -1 : (int)(v & 0x7FFFFFFF); }
#endif
