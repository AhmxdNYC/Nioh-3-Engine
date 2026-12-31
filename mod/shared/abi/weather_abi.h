// weather_abi.h - "weather" service: the Weather mod (Nioh3Weather.dll) lends the weather to another mod for a while. C and C++. No code that runs.
// User: Boss Rush (bossrush/bossrush_weather.h), a random weather for each fight of a run.
// The borrowed weather is only shown: the player's own Weather setting stays as it is and is shown again after release, or by itself when
// the borrower stops asking (N3WEATHER_LEASE_MS). Nothing is saved, so a crash or a restart leaves nothing behind.
// No service = the Weather mod is not installed or not loaded.
// Append-only: a new field bumps the version (N3_SVC_HAS before use).
#ifndef N3_WEATHER_ABI_H
#define N3_WEATHER_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_WEATHER_SVC "weather"
#define N3_WEATHER_SVC_VERSION 1u
#define N3WEATHER_LEASE_MS 3000  // a request holds this long; ask again every second

enum { N3WEATHER_CLEAR = 1, N3WEATHER_OVERCAST = 2, N3WEATHER_RAIN = 3, N3WEATHER_STORM = 4, N3WEATHER_SNOW = 5, N3WEATHER_COUNT = 5 };
enum { N3WEATHER_UNAVAILABLE = -1, N3WEATHER_OFF = 0, N3WEATHER_READY = 1 };  // state()

typedef struct N3WeatherSvc {
    N3SvcHeader hdr;                                            // N3_SVC_HDR(N3WeatherSvc, N3_WEATHER_SVC_VERSION)
    int32_t (*state)(void);                                     // N3WEATHER_*: OFF = switched off, UNAVAILABLE = not on this game version
    int32_t (*request)(const char* owner, int32_t weather);     // show N3WEATHER_CLEAR .. SNOW; 1 = taken, 0 = no (not READY, bad value, another owner has it)
    int32_t (*release)(const char* owner);                      // give it back at once; 1 = the owner had it
    const char* (*name)(int32_t weather);                       // "Clear" .. "Snow"
    // ---- append new fields below, bump N3_WEATHER_SVC_VERSION ----
} N3WeatherSvc;
N3_SVC_ASSERT_HDR(N3WeatherSvc);

#endif  // N3_WEATHER_ABI_H
