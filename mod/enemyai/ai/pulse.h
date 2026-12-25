// pulse.h - purple screen-edge pulse: a brief vignette when an enemy turns cursed (second wind). Drawn by the shared overlay (overlay_abi.h
// layer_set, layer N3OV_LAYER_ENEMYAI), so it is in recordings too and needs no window of ours. No overlay = no pulse, nothing else changes.
#pragma once
#include "../../shared/abi/overlay_abi.h"
enum { PU_W = 160, PU_H = 90 };   // the picture is smooth: the overlay stretches it over the game view
static int g_pu_on = 1, g_pu_ms = 1100; static volatile ULONGLONG g_pu_t0;
static float PuEnv(uint32_t el, uint32_t total) {   // quick rise (110 ms), brief hold, ease-out fade; two soft beats feel like a heartbeat
    if (el >= total) return 0.0f;
    const float t = (float)el / (float)total, up = el < 110 ? (float)el / 110.0f : 1.0f, fade = 1.0f - t, beat = 0.82f + 0.18f * cosf(t * 6.2832f * 2.0f);
    return up * fade * fade * beat;
}
static void PuPicture(uint32_t* px, float cr, float cg, float cb) {   // premultiplied BGRA (second wind purple, ambush red), alpha rises toward the edges and corners
    for (int y = 0; y < PU_H; ++y) for (int x = 0; x < PU_W; ++x) {
        const float nx = ((float)x + 0.5f) / PU_W * 2.0f - 1.0f, ny = ((float)y + 0.5f) / PU_H * 2.0f - 1.0f;
        float a = (sqrtf(nx * nx * 0.55f + ny * ny * 0.85f) - 0.45f) / 0.55f; a = a < 0 ? 0 : a > 1 ? 1 : a; a = a * a * (3.0f - 2.0f * a) * 235.0f;
        px[y * PU_W + x] = ((uint32_t)a << 24) | ((uint32_t)(cr * a) << 16) | ((uint32_t)(cg * a) << 8) | (uint32_t)(cb * a);
    }
}
#ifndef RX_PURE_ONLY
static volatile int g_pu_red;
static void PulseTick(void) {   // every frame, from the tick
    static int shown, off, have = -1; static uint32_t px[PU_W * PU_H];
    const ULONGLONG t0 = g_pu_t0; if (!t0 || off) return;
    const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, "Nioh3Menu");
    const uint32_t el = (uint32_t)(GetTickCount64() - t0);
    if (el >= (uint32_t)g_pu_ms || !o) { if (o && shown) o->layer_hide(N3OV_LAYER_ENEMYAI); shown = 0; g_pu_t0 = 0; return; }
    if (have != g_pu_red) { have = g_pu_red; shown = 0; if (have) PuPicture(px, 0.92f, 0.05f, 0.04f); else PuPicture(px, 0.62f, 0.16f, 0.95f); }
    if (!o->layer_set(N3OV_LAYER_ENEMYAI, 0, 0, PU_W, PU_H, PU_W, PU_H, shown ? 0 : px, PU_W * 4, PuEnv(el, (uint32_t)g_pu_ms))) { off = 1; Log("PULSE: the overlay refused layer %d: no pulse", N3OV_LAYER_ENEMYAI); return; }
    shown = 1;
}
static void PulseRed(const char* why) { g_pu_red = 1; g_pu_t0 = GetTickCount64(); Log("PULSE: red screen-edge flash (%s)", why); }
static void PulseFire(const char* why) { if (!g_pu_on) return; g_pu_red = 0; g_pu_t0 = GetTickCount64(); Log("PULSE: purple screen-edge pulse (%s), %d ms", why, g_pu_ms); }
#endif
