// Auto PNG reference chart viewer for community mods (e.g. Nioh3SkillMod\v1.9_*.png).
// Lazy-loads and decodes the active PNG via padviz_png::Decode (8-bit RGB/RGBA) into OSD external layer slot 3
// (Nioh3EngineFix_LayerSet / Nioh3EngineFix_LayerHide resolved dynamically so offline menu tests link cleanly).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <windows.h>
#include "../../../shared/n3png.h"

namespace modcharts {

constexpr int kLayerSlot = 3;          // osd/layers.h: 0 style meter, 1 result card, 2 BI trainer, 3 spare (charts)
constexpr size_t kMaxPngBytes = 16 * 1024 * 1024;
constexpr int kMaxDim = 4096;
constexpr int kBorderPx = 3;           // Warm Dark Graphite frame border around decoded chart

using LayerSetFn = int (*)(int, int, int, int, int, int, int, const void*, int, float);
using LayerHideFn = void (*)(int);

struct State {
    std::wstring path;
    std::vector<uint8_t> bgra;
    int w = 0, h = 0;
    bool uploaded = false;
    bool failed = false;
    bool visible = false;
    int zoomIdx = 0;     // 0=Fit, 1=100%, 2=125%, 3=150%
    int scrollPct = 0;   // 0..100 vertical pan when scaled chart exceeds viewport height
    int placeMode = 0;   // 0=Beside Menu, 1=Center Large
    LayerSetFn setFn = nullptr;
    LayerHideFn hideFn = nullptr;
    bool apiResolved = false;
};

inline State g_st;

inline void ResolveApi() {
    if (g_st.apiResolved) return;
    g_st.apiResolved = true;
    HMODULE hm = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&ResolveApi), &hm) && hm) {
        g_st.setFn = reinterpret_cast<LayerSetFn>(GetProcAddress(hm, "Nioh3EngineFix_LayerSet"));
        g_st.hideFn = reinterpret_cast<LayerHideFn>(GetProcAddress(hm, "Nioh3EngineFix_LayerHide"));
    }
}

inline const char* ZoomName(int idx) {
    static const char* const kNames[] = {"Fit", "100%", "125%", "150%"};
    return kNames[std::clamp(idx, 0, 3)];
}

inline const char* PlaceName(int mode) {
    return mode == 1 ? "Center Large" : "Beside Menu";
}

inline void StepZoom(int dir) {
    g_st.zoomIdx = (g_st.zoomIdx + (dir < 0 ? 3 : 1)) % 4;
    if (g_st.zoomIdx == 0) g_st.scrollPct = 0;
}

inline void StepScroll(int dir) {
    const int delta = dir < 0 ? -10 : 10;
    g_st.scrollPct = std::clamp(g_st.scrollPct + delta, 0, 100);
}

inline void StepPlace(int dir) {
    (void)dir;
    g_st.placeMode = g_st.placeMode ? 0 : 1;
}

inline void Hide(bool releaseMemory) {
    ResolveApi();
    if (g_st.visible && g_st.hideFn) g_st.hideFn(kLayerSlot);
    g_st.visible = false;
    g_st.uploaded = false;
    if (releaseMemory) {
        g_st.path.clear();
        g_st.bgra.clear();
        g_st.bgra.shrink_to_fit();
        g_st.w = g_st.h = 0;
        g_st.failed = false;
    }
}

inline bool LoadPng(const std::wstring& path) {
    g_st.path = path;
    g_st.bgra.clear();
    g_st.w = g_st.h = 0;
    g_st.uploaded = false;
    g_st.failed = true;
    g_st.scrollPct = 0;
    if (path.empty()) return false;

    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || (size_t)sz.QuadPart > kMaxPngBytes) {
        CloseHandle(f);
        return false;
    }
    std::vector<uint8_t> raw((size_t)sz.QuadPart);
    DWORD got = 0;
    const BOOL ok = ReadFile(f, raw.data(), (DWORD)raw.size(), &got, nullptr);
    CloseHandle(f);
    if (!ok || got != raw.size()) return false;

    std::vector<uint8_t> rgba;
    int pw = 0, ph = 0;
    if (!padviz_png::Decode(raw.data(), raw.size(), rgba, pw, ph)) return false;
    if (pw <= 0 || ph <= 0 || pw + kBorderPx * 2 > kMaxDim || ph + kBorderPx * 2 > kMaxDim) return false;

    const int fw = pw + kBorderPx * 2;
    const int fh = ph + kBorderPx * 2;
    g_st.bgra.assign((size_t)fw * fh * 4, 0);
    // Warm Dark Graphite border (#34302B in premultiplied BGRA: B=0x2B, G=0x30, R=0x34, A=0xFF)
    for (int y = 0; y < fh; ++y) {
        uint8_t* dst = &g_st.bgra[(size_t)y * fw * 4];
        for (int x = 0; x < fw; ++x) {
            dst[x * 4 + 0] = 0x2B;
            dst[x * 4 + 1] = 0x30;
            dst[x * 4 + 2] = 0x34;
            dst[x * 4 + 3] = 0xFF;
        }
    }
    // Copy image inside border, compositing semi-transparent pixels onto clean warm paper (#F7F6F3)
    for (int y = 0; y < ph; ++y) {
        const uint8_t* src = &rgba[(size_t)y * pw * 4];
        uint8_t* dst = &g_st.bgra[((size_t)(y + kBorderPx) * fw + kBorderPx) * 4];
        for (int x = 0; x < pw; ++x) {
            const unsigned r = src[x * 4 + 0], g = src[x * 4 + 1], b = src[x * 4 + 2], a = src[x * 4 + 3];
            const unsigned inv = 255u - a;
            dst[x * 4 + 0] = (uint8_t)((b * a + 0xF3u * inv + 127u) / 255u);
            dst[x * 4 + 1] = (uint8_t)((g * a + 0xF6u * inv + 127u) / 255u);
            dst[x * 4 + 2] = (uint8_t)((r * a + 0xF7u * inv + 127u) / 255u);
            dst[x * 4 + 3] = 0xFF;
        }
    }
    g_st.w = fw;
    g_st.h = fh;
    g_st.failed = false;
    return true;
}

inline void TickPresent(const std::wstring& path, float menuX, float menuW, float screenW, float screenH, float alpha) {
    ResolveApi();
    if (!g_st.setFn || path.empty() || screenW < 100.f || screenH < 100.f) {
        Hide(false);
        return;
    }
    if (path != g_st.path) LoadPng(path);
    if (g_st.failed || g_st.bgra.empty() || g_st.w <= 0 || g_st.h <= 0) {
        Hide(false);
        return;
    }

    const float pad = 16.f;
    float boxX = pad, boxY = pad, boxW = screenW - pad * 2.f, boxH = screenH - pad * 2.f;
    if (g_st.placeMode == 0) {
        const float spaceRight = screenW - (menuX + menuW) - pad * 2.f;
        const float spaceLeft = menuX - pad * 2.f;
        if (spaceRight >= spaceLeft && spaceRight >= 260.f) {
            boxX = menuX + menuW + pad;
            boxW = spaceRight;
        } else if (spaceLeft >= 260.f) {
            boxX = pad;
            boxW = spaceLeft;
        } else {
            // Narrow screen fallback: align opposite the menu center
            boxW = std::max(260.f, screenW * 0.48f);
            boxX = (menuX + menuW * 0.5f < screenW * 0.5f) ? (screenW - boxW - pad) : pad;
        }
    } else {
        boxW = screenW * 0.92f;
        boxH = screenH * 0.94f;
        boxX = (screenW - boxW) * 0.5f;
        boxY = (screenH - boxH) * 0.5f;
    }

    const float fitScale = std::min(boxW / (float)g_st.w, boxH / (float)g_st.h);
    float scale = fitScale;
    if (g_st.zoomIdx == 1) scale = 1.0f;
    else if (g_st.zoomIdx == 2) scale = 1.25f;
    else if (g_st.zoomIdx == 3) scale = 1.50f;
    scale = std::clamp(scale, 0.20f, 3.0f);

    const float dstW = std::max(32.f, (float)g_st.w * scale);
    const float dstH = std::max(32.f, (float)g_st.h * scale);

    float dstX = boxX + (boxW - dstW) * 0.5f;
    if (dstX + dstW > screenW - 6.f) dstX = screenW - dstW - 6.f;
    if (dstX < 6.f) dstX = 6.f;

    float dstY = boxY + (boxH - dstH) * 0.5f;
    if (dstH > boxH) {
        const float overflow = dstH - boxH;
        dstY = boxY - overflow * ((float)g_st.scrollPct / 100.f);
    }

    const int refW = std::max(1, (int)std::lround(screenW * (float)g_st.w / dstW));
    const int refH = std::max(1, (int)std::lround(screenH * (float)g_st.h / dstH));
    const int lx = (int)std::lround(dstX * (float)refW / screenW);
    const int ly = (int)std::lround(dstY * (float)refH / screenH);

    const void* px = g_st.uploaded ? nullptr : g_st.bgra.data();
    if (g_st.setFn(kLayerSlot, lx, ly, g_st.w, g_st.h, refW, refH, px, g_st.w * 4, alpha)) {
        g_st.uploaded = true;
        g_st.visible = true;
    }
}

}  // namespace modcharts
