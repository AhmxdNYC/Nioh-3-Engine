// ct_sound_calc.h - the three sounds of a trial, made here out of soft sine tones (pure; tests/ct_play_test.cpp): a light tick for a right step, higher towards the
// end of the trial; a low one for a mistake; four rising notes for the whole trial. They start and end at nothing, so there is no click.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#define CT_SND_HZ 44100
#define CT_SND_MAX (CT_SND_HZ * 3 / 2)
enum { CTT_NONE, CTT_STEP, CTT_FAIL, CTT_CLEAR };

static inline double CtNote(int half) { return 440.0 * pow(2.0, half / 12.0); }  // half tones from A4
// One note added to mix (n samples, -1..1): soft start, fading bell; slide = how many half tones it moves until its end.
static inline void CtTone(float* mix, int n, double at, double ms, double hz, double slide, double level) {
    const int from = (int)(at * CT_SND_HZ / 1000), len = (int)(ms * CT_SND_HZ / 1000);
    double ph = 0;
    for (int i = 0; i < len && from + i < n; ++i) {
        const double u = (double)i / len, in = (double)i / (CT_SND_HZ * .004), out = 1 - u;
        ph += 2 * 3.14159265358979 * hz * pow(2.0, slide * u / 12) / CT_SND_HZ;
        mix[from + i] += (float)(level * (in < 1 ? in : 1) * exp(-4.5 * u) * (out < .1 ? out * 10 : 1) * (sin(ph) + .22 * sin(2 * ph) + .06 * sin(3 * ph)));
    }
}
// Fills out (CT_SND_MAX samples), returns how many. step = 1..n, the step just done; volume 0..100.
static inline int CtSound(int kind, int step, int n, int volume, int16_t* out) {
    static float mix[CT_SND_MAX];
    static const int scale[8] = {3, 5, 7, 10, 12, 15, 17, 19};  // C5 D E G A C6 D E: no two of them sound wrong together
    int len = 0;
    memset(mix, 0, sizeof mix);
    if (kind == CTT_STEP) { const int k = n > 1 ? (step - 1) * 7 / (n - 1) : 0; len = CT_SND_HZ * 110 / 1000; CtTone(mix, len, 0, 105, CtNote(scale[k < 0 ? 0 : k > 7 ? 7 : k]), 0, .5); }
    if (kind == CTT_FAIL) { len = CT_SND_HZ * 330 / 1000; CtTone(mix, len, 0, 320, CtNote(-12), -3, .62); CtTone(mix, len, 0, 320, CtNote(-19), -3, .4); }
    if (kind == CTT_CLEAR) { len = CT_SND_HZ * 900 / 1000; for (int i = 0; i < 4; ++i) { static const int note[4] = {3, 7, 10, 15}; CtTone(mix, len, i * 85, i < 3 ? 300 : 620, CtNote(note[i]), 0, .42); } }
    volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    for (int i = 0; i < len; ++i) { double v = mix[i] * volume / 100.0; v = v > 1 ? 1 : v < -1 ? -1 : v; out[i] = (int16_t)(v * 32000); }
    return len;
}
