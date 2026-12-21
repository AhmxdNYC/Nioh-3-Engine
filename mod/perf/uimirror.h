// uimirror.h - UQ: the UI quad builder works on a cached copy of its vertex buffer (#170805, human #170798).
// Default OFF ([Debug] UiQuadMirror = 0). 3.00.02 or any DLC2 build whose sites are found by pattern.
//
// UiQuadBuild 0x1CD690 maps the UI vertex buffer write-only (Map 0x4FD84, mode 3 = write-combined upload memory), lets the
// UI producers write every quad into it, then (when [[0x4BD0AC0]+0x368] is set) walks the quads again and multiplies each
// vertex alpha byte by the element opacity IN PLACE: four `movzx` reads per quad from write-combined memory
// (1CD8BC..1CD914). Each is an uncached read; on PC2 (ReBAR: UPLOAD heap in VRAM, reads over PCIe) 1CD690 cost 2.0 ms
// of the 25.9 ms main-thread frame (notes/cpu-bound-midrange.md, candidate E in notes/mainthread-drawprep.md).
//
// UiQuadMirror = 1: the Map call at 1CD74A hands the builder a cached scratch buffer of the same size instead of the
// mapping; the Unmap calls (1CD949 and failure path 19602E3; 19602CF cannot be patched atomically, see .cpp) first copy the whole scratch buffer
// into the real mapping (sequential writes, which write-combined memory is made for), then unmap. Same bytes reach the
// GPU; the alpha read-modify-write hits the cache. Only while the opacity pass will run (flag above), only on the calling
// thread, only for buffers up to 64 MB; anything else = the original mapping untouched.
// Log: "UQ:" line every 30 s with builds, mirrored builds, MB copied and the copy time.
#pragma once
#include <cstdint>

namespace uimirror {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;
    bool knownBuild = false;
};

bool Start(const StartInfo& info);

}  // namespace uimirror
