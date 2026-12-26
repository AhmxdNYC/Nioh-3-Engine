// env_weather.h - time of day / weather presets and the sky (RenderConfig S) field writes, pure (no game access). Plain C.
// Was part of practice/practice_stats.h; common/ so the Weather mod and Training both compile it and an edit to either mod rebuilds only
// that mod (rule 12). practice_stats.h includes it (PS_TIME_OF_DAY / PS_WEATHER rows use PS_TOD_STEPS / PS_WX_N).
#ifndef N3_ENV_WEATHER_H
#define N3_ENV_WEATHER_H
#include <stdint.h>
enum { PS_TOD_STEPS = 48 };  // 00:00 .. 23:30 in 30-min steps (internal 1..48; 0 = Stock)
enum { PS_WX_STOCK = 0, PS_WX_CLEAR = 1, PS_WX_OVERCAST = 2, PS_WX_RAIN = 3, PS_WX_STORM = 4, PS_WX_SNOW = 5, PS_WX_N = 6 };
// user #22942 Time of day / Weather (notes/training-time-of-day-22942.md). S = the active RenderConfig ([[B+0x4751490]]->+0x28 = GetActiveSessionObj
// 164188), the r8 of RenderFrameSettingsApply 39B570; the game does not advance the clock (TimeSpanPerDay ~1e20 s, AutoDateTimeStepType 0 every frame).
// SkylightDateTime S+0xB0 = fraction of a day (0.5 = noon), read by SkySunMoonDirections 5EBD08 as max(+B0, 0); it is not clamped above 1, so keep < 1.
// ini TimeOfDayMin (-1 = Stock, else minutes 0..1439, rounded down to 30 min) <-> internal 0 (Stock) / 1..48.
static inline int PstTodFromIni(int min) { if (min < 0) return 0; if (min > 1439) min = 1439; return min / 30 + 1; }
static inline int PstTodClamp(int v) { return v < 0 ? 0 : v > PS_TOD_STEPS ? PS_TOD_STEPS : v; }  // = PstClamp(PS_TIME_OF_DAY, v)
static inline int PstWxClamp(int w) { return w < 0 ? 0 : w >= PS_WX_N ? PS_WX_N - 1 : w; }          // = PstClamp(PS_WEATHER, w)
static inline int PstTodToIni(int v) { v = PstTodClamp(v); return v ? (v - 1) * 30 : -1; }
static inline int PstTodMinutes(int v) { return PstTodToIni(v); }  // -1 = Stock
static inline float PstTodFraction(int v) { const int m = PstTodMinutes(v); return m < 0 ? -1.0f : (float)m / 1440.0f; }
static inline const char* PstWeatherName(int w) {
    static const char* const n[PS_WX_N] = {"Stock", "Clear", "Overcast", "Rain", "Storm", "Snow"};
    return w >= 0 && w < PS_WX_N ? n[w] : "?";
}
// Weather fields of S (re/out/renderconfig_fields.tsv; the storm targets are the ones the native storm lerp 39BED0 writes on the same S).
enum { PS_EF_CLOUDY, PS_EF_TEMP, PS_EF_HUMID, PS_EF_PRECIP, PS_EF_FOG, PS_EF_HAZE, PS_EF_CLEAR, PS_EF_RAINDROP, PS_EF_FOGSCATTER, PS_EF_GUST, PS_EF_GUSTINT, PS_EF_TREEWIND, PS_EF_N };
static inline uint32_t PstEnvFieldOff(int f) {
    static const uint32_t o[PS_EF_N] = {0x7C, 0x80, 0x84, 0x88, 0x8C, 0x90, 0x98, 0x15C8, 0x13C8, 0xF70, 0xF84, 0x1968};
    return f >= 0 && f < PS_EF_N ? o[f] : 0;
}
// Value of field f for weather preset w: 1 = write *out, 0 = leave the stock value (Stock writes nothing). Values from the shipped preset ranges
// (Cloudy 0.3..1, Precipitation 0..0.25, Temperature -50..20) and the 39BED0 storm targets (fog key-light scatter 12, gust 750 / 550, tree wind x2).
static inline int PstWeatherValue(int w, int f, float* out) {
    float v = 0.0f; int set = 0;
    switch (w) {
    case PS_WX_CLEAR:
        set = f == PS_EF_CLOUDY || f == PS_EF_CLEAR || f == PS_EF_FOG || f == PS_EF_HAZE || f == PS_EF_PRECIP || f == PS_EF_RAINDROP;
        v = f == PS_EF_CLOUDY ? 0.3f : f == PS_EF_CLEAR ? 1.0f : 0.0f; break;
    case PS_WX_OVERCAST: case PS_WX_RAIN: case PS_WX_STORM: case PS_WX_SNOW:
        set = f == PS_EF_CLOUDY || f == PS_EF_CLEAR || f == PS_EF_HUMID || f == PS_EF_PRECIP || f == PS_EF_RAINDROP;
        v = f == PS_EF_CLOUDY ? 1.0f : f == PS_EF_HUMID ? 0.7f : 0.0f;
        if (w != PS_WX_OVERCAST && f == PS_EF_PRECIP) v = w == PS_WX_STORM ? 0.25f : 0.2f;
        if (w != PS_WX_OVERCAST && f == PS_EF_RAINDROP) v = 1.0f;
        if (w == PS_WX_STORM && (f == PS_EF_FOGSCATTER || f == PS_EF_GUST || f == PS_EF_GUSTINT || f == PS_EF_TREEWIND)) {
            set = 1; v = f == PS_EF_FOGSCATTER ? 12.0f : f == PS_EF_GUST ? 750.0f : f == PS_EF_GUSTINT ? 550.0f : 2.0f; }
        // cold makes it snow: a snowy stage (Heian world, -50) needs a warm value too, or Rain and Storm stay its own snow
        if (w != PS_WX_OVERCAST && f == PS_EF_TEMP) { set = 1; v = w == PS_WX_SNOW ? -20.0f : 10.0f; }
        break;
    default: break;
    }
    if (set) *out = v;
    return set;
}
// Display sky scope (#38871): 0 = no memory access (unknown/loading/non-active object),
// 1 = release our previous override only (no player or event scene), 2 = apply selected overrides.
// There is deliberately no Practice-session input. eventScene also means unknown event-signature state.
static inline int PstEnvScope(int gameStateKnown, int loading, int activeObject, int playerPresent, int eventScene) {
    if (!gameStateKnown || loading || !activeObject) return 0;
    return playerPresent && !eventScene ? 2 : 1;
}
// One overridden float of S, written every frame after the native fill. Stock is remembered so switching back restores it even if the game does NOT
// re-fill S each frame (open question of the plan): stock = the value seen whenever it differs from what we wrote last frame (= the game wrote it).
// Release: the first frame without an override; restores stock only if S still holds our last write (else the game already re-filled it).
typedef struct { float stock, last; uint8_t wrote, haveStock; uint32_t refills, frames; } PstEnvField;
static inline float PstEnvApply(PstEnvField* e, float cur, float want) {
    if (!e->wrote || cur != e->last) { e->stock = cur; e->haveStock = 1; if (e->wrote) e->refills++; }
    if (e->wrote) e->frames++;
    e->last = want; e->wrote = 1;
    return want;
}
static inline int PstEnvRelease(PstEnvField* e, float cur, float* out) {
    const int r = e->wrote && e->haveStock && cur == e->last && cur != e->stock;
    if (r) *out = e->stock;
    e->wrote = 0; e->refills = e->frames = 0;
    return r;
}
// Sanity of a read: a float S field is finite and within a loose bound (garbage pointer guard; the shipped values are within -50..1000).
static inline int PstEnvSane(float v) { return v == v && v > -100000.0f && v < 100000.0f; }
#endif
