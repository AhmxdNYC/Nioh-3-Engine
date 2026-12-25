// cue.h - OFF since 2026-12-24 (user 21:32: "Can we also remove the red border indicator and the thump sound to notify an ambush has happened?"); the two switches of the ini bring it back. Was: an ambush must startle (user 2026-12-23 20:12: "no sound cue or anything"): one deep drum hit of our own and a short red flash at the screen edges the moment the first enemy stands
// there. Yokai bring the game's own entrance (smoke, pool, sound) on top; humans have none. The sound is computed here (no file, nothing of the game). [Spawns] AmbushSound = volume 0-100
// (0 = off), AmbushFlash. Pure part: tests/ai/cue_test.c.
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#define CUE_HZ 44100
#define CUE_N (CUE_HZ * 14 / 10)
static uint8_t g_cue_wav[44 + CUE_N * 2];
static int CueMake(int vol) {   // a big drum: a skin falling from 120 to 52 Hz, the stick, and a quiet second hit like an echo. Returns the peak
    const uint32_t bytes = CUE_N * 2; uint8_t* w = g_cue_wav; int16_t* s = (int16_t*)(w + 44); int peak = 0; uint32_t r = 7; double ph1 = 0, ph2 = 0, lp = 0;
    const uint32_t h[11] = {0x46464952u, 36 + bytes, 0x45564157u, 0x20746D66u, 16, 1u | 1u << 16, CUE_HZ, CUE_HZ * 2, 2u | 16u << 16, 0x61746164u, bytes}; memcpy(w, h, 44);
    for (int i = 0; i < CUE_N; ++i) { const double t = (double)i / CUE_HZ, u = t - 0.17; double v = 0; r ^= r << 13; r ^= r >> 17; r ^= r << 5; lp += 0.25 * ((double)(int32_t)r / 2147483648.0 - lp);
        ph1 += 6.283185307 * (52.0 + 68.0 * exp(-t * 26.0)) / CUE_HZ; v += (sin(ph1) + 0.35 * sin(ph1 * 1.59) * exp(-t * 9.0)) * exp(-t * 4.2) * (t < 0.004 ? t / 0.004 : 1.0) + 0.9 * lp * exp(-t * 70.0);
        if (u > 0) { ph2 += 6.283185307 * (50.0 + 60.0 * exp(-u * 26.0)) / CUE_HZ; v += 0.45 * (sin(ph2) * exp(-u * 4.6) * (u < 0.004 ? u / 0.004 : 1.0) + 0.8 * lp * exp(-u * 70.0)); }
        const double left = (double)(CUE_N - i) / (0.15 * CUE_HZ); if (left < 1.0) v *= left; v = tanh(v * 1.25) * 30000.0 * vol / 100.0; s[i] = (int16_t)v; const int a = abs(s[i]); if (a > peak) peak = a; }
    return peak;
}
#ifndef RX_PURE_ONLY
static int g_cue_vol = 0, g_cue_flash = 0; static int (WINAPI *g_cue_play)(const char*, HMODULE, DWORD);
static void CueLoadIni(const char* ini) {
    g_cue_vol = EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushSound", 0, ini), 0, 100); g_cue_flash = GetPrivateProfileIntA("Spawns", "AmbushFlash", 0, ini) != 0;
    if (g_cue_vol) { const HMODULE m = LoadLibraryA("winmm.dll"); g_cue_play = m ? (__typeof__(g_cue_play))(void*)GetProcAddress(m, "PlaySoundA") : 0; CueMake(g_cue_vol); }
    Log("AMBUSH cue: drum %d%%%s, red flash %s", g_cue_vol, g_cue_vol && !g_cue_play ? " (no winmm: silent)" : "", g_cue_flash ? "on" : "off");
}
static DWORD WINAPI CueThread(LPVOID p) { (void)p; g_cue_play((const char*)g_cue_wav, 0, 0x0004 | 0x0002); return 0; }   // from memory, no beep if it fails. A thread of its own: opening the sound device takes time
static void CuePlay(void) { if (g_cue_flash) PulseRed("ambush"); if (g_cue_vol && g_cue_play) { const HANDLE h = CreateThread(0, 0, CueThread, 0, 0, 0); if (h) CloseHandle(h); } }
#endif
