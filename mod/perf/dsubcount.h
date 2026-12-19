// dsubcount.h - DSC ([Profiler] DrawSubmitCount = 0 by default, #169579): MEASUREMENT ONLY, never changes what the game draws.
// Counts what DrawSubmit 1D2F60 (only caller DrawEmit 1E80B0, call site 1EAA5C) does per frame, to size a "skip the same-material
// re-apply" fix before anyone builds it (notes\drawemit-state-audit-169539.md, notes\dsubcount-169579.md).
// DrawEmit passes the material (r8 = param_3) only when a state changed since the last draw, the material reports dirty
// (vtbl +F0h) or stencil mode is on; DrawSubmit then re-applies the whole material (vtbl +C8h) before the draw token.
// Per DrawSubmit call the hook sorts the draw into one class:
//   NOAPP   material null: no re-apply (only the draw)
//   NEW     re-apply of a different material than the last re-applied one on this KTGL ctx
//   VBONLY  re-apply of the SAME material, and the only command-stream tokens written since the previous DrawSubmit on this ctx
//           are 0x3C bind-slot (vertex buffer) tokens (16 bytes each, 1D44F8)
//   NOTOK   re-apply of the same material with no token written in between (local_428 set by a descriptor-cache pointer
//           change or the material's dirty flag only)
//   OTHER   re-apply of the same material with other tokens in between (blend/depth/root table/stencil ... changed)
//   UNK     same material, but the stream was flushed / restarted in between (cannot classify)
//   SPEC    stencil modes (param_4 1/2) or the multi-pass path (param_2+38h != 0): never a skip candidate
// Every call is timed with QPC around the original call. Skip ceiling per frame = (avg VBONLY - avg NOAPP) x VBONLY calls (and the
// same for NOTOK), i.e. what passing null instead of the same material would save. Material data bound outside the command
// stream (DrawBindMaterialParams 1E6664 CB writes) is NOT seen by this classifier; the ceiling is an upper bound for that reason.
// Log: "DSC:" line every 30 s. Install: E8 at 1EAA5C retargeted to a relay to the hook (patches.json group DSC, bytes checked).
#pragma once
#include <cstdint>

namespace dsubcount {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;       // Nioh3.exe image base
    bool knownBuild = false;  // 3.00.02; other DLC2 builds: gamerva::SitesOk (addresses by pattern)
};

enum Cls : int { kNoApp = 0, kNew, kVbOnly, kNoTok, kOther, kUnk, kSpec, kNumCls };

// Reads [Profiler] DrawSubmitCount. When 1 and gamerva::SitesOk (3.00.02, or any DLC2 build whose addresses are found by pattern): retargets the call site. Returns true when installed.
bool Start(const StartInfo& info);
bool Active();
// Present thread, once per presented frame (osd.cpp): frame clock of the per-frame numbers.
void OnFrame();
// stats thread, every 30 s ("DSC:" line; no-op when not installed)
void LogLine();
void StatusLine(char* buf, unsigned n);

// ---- game-independent core (tests\dsubcount_harness.cpp) ----
// Classifies the command-stream bytes [from, to) written between two DrawSubmit calls on one ctx:
//   0 = nothing written, 1 = only whole 0x3C tokens, 2 = anything else. Reads only inside [from, to).
int StreamClass(const uint8_t* from, const uint8_t* to);

}  // namespace dsubcount
