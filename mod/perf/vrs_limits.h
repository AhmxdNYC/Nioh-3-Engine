// vrs_limits.h - ranges of the [Perf] Vrs* values (M5 F6). Pure: no Windows, no D3D (vrs_menu.h and its test use it).
// One answer per key for an out-of-range value: gpuopt's boot read (vrs_config.h), the menu page (vrsmenu::Clamped) and
// vrs_selective.h all call these.
#pragma once

namespace vrscfg {

inline int Mode(int v) { return v >= 0 && v <= 3 ? v : 0; }                         // VrsCeiling: unknown = off
inline unsigned Layouts(int v) { return v >= 0 && v <= 7 ? (unsigned)v : 7u; }     // VrsLayouts: unknown = all surfaces
inline int Rate(int v) { return v >= 0 && v <= 2 ? v : 0; }                         // VrsRate: unknown = 2x2
inline int ShadowBlur(int v) { return v >= 0 && v <= 2 ? v : 0; }                   // VrsShadowBlur: unknown = off
// VrsWideExclude has two shipped answers (B6, kept): the menu page shows/saves 0 for a value outside 0-255, the boot read
// keeps the low 8 bits.
inline int WideMenu(int v) { return v >= 0 && v <= 255 ? v : 0; }
inline unsigned WideBoot(unsigned v) { return v & 0xFFu; }

}  // namespace vrscfg
