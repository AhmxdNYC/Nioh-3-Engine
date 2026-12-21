// zinflate.h - Inflate: libdeflate in place of the game's zlib 1.1.4 for its 16 KiB archive chunks ([Patches] Inflate = 0
// by default; #108787, notes\stream-workers-decision-108385.md step 3, notes\loading.md 3.1). Same bytes out.
//
// Proven wrapper contract (v2.02 disassembly, re\Nioh3.dump.exe; notes\loading.md 3.1):
//   bool W(void* dst, u32 cap, u64* outLen, const void* src, u32 csize)   (only al is meaningful)
//   ZlibInflateChunk16K 420654 (sites 258A5A 4201F5 420605):
//     z_stream{next_in = src, avail_in = csize, next_out = 16 KiB stack buffer, avail_out = cap}; inflateInit_ B34C60
//     ("1.1.4": zlib header, 15-bit window, adler32 checked) with a 46 KiB stack bump arena; inflate(Z_FINISH) B34670;
//     result != Z_STREAM_END (1) -> inflateEnd, return 0 (dst / *outLen untouched). Else *outLen = total_out (u32,
//     zero-extended), inflateEnd, memcpy(dst, stack buffer, total_out), return 1.
//   ZlibInflateChunk16K_C A09A40 (sites A099DD 324C372 324C4A1): src = {u64 sum; payload[csize - 8]}; return 0 unless
//     A347D8(payload, csize - 8) == sum, then exactly as 420654 on (payload, csize - 8).
//   NOT replaced: ZlibInflateChunk16K_B 324D064 (sites 324BD61 324C409). It NOTs the caller's source bytes in place and
//     gives zlib only a 16 KiB arena, which cannot hold zlib 1.1.4's 32 KiB window (the arena allocator 46F65C returns
//     NULL, then zalloc 46F4D8 memsets it): its live behaviour is unproven, so it stays the game's.
// Replacement: libdeflate_zlib_decompress into a 16 KiB per-thread scratch, then memcpy to dst (as the game), output limit
// min(cap, 16 KiB) (the game's stack buffer). Success -> *outLen = size, return 1. Any libdeflate error -> the game's own
// function with the same arguments (its result is returned). One decompressor per thread, never freed.
// Same bytes: on every stream zlib 1.1.4 accepts, libdeflate gives the same output (both are exact RFC 1951/1950 decoders,
// both check the adler32; libdeflate refuses distances beyond the output start where 1.1.4 would read its zeroed window
// -> fallback). libdeflate is more lenient than 1.1.4 only on streams no encoder writes (an incomplete one-codeword code,
// litlen symbols 286/287 decoded as length 258): the game refuses those, libdeflate returns data when the adler32 still
// matches. Offline: 2 of 1985 corrupted chunks (tests/zinflate_test.cpp), both gave the original bytes.
// Inflate = 2 (verify): the first 2000 chunks run both (libdeflate into scratch, then the game's into dst = the result
// used) and compare result, length and bytes; one summary line, then libdeflate only.
// Call sites (M3 I-F1 part 2, #160698): zinflate patches the sites of the wrappers it replaces itself, one E8 -> jmp thunk per
// site on its own thunk page (hookpatch.h). With LoadStats on, StartInfo::timer gives the thunk target instead: LoadStats'
// timing hook for that wrapper, which then calls the replacement (one hook per site, as before). LoadStats patches only the
// sites zinflate does not own (324D064, and all of them with Inflate off) and counts zinflate's result in its own line.
#pragma once
#include <cstdint>

#include "ioctx.h"

namespace zinfl {

using InflFn = uint64_t (*)(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize);

// The three 16 KiB chunk wrappers and their 8 E8 call sites (v2.02). LoadStats' inflate rows are built from this table.
constexpr uint32_t kWrapRva[3] = {0x420654, 0x324D064, 0xA09A40};
struct Site {
    uint32_t rva;
    uint8_t w;  // wrapper 0..2 (kWrapRva)
};
constexpr int kNSites = 7;
constexpr Site kSites[kNSites] = {{0x258A5A, 0}, {0x4201F5, 0}, {0x324BD61, 1},
                                  {0x324C409, 1}, {0xA099DD, 2}, {0x324C372, 2}, {0x324C4A1, 2}};

// Reads [Patches] Inflate (0 off / 1 on / 2 verify first 2000 chunks, then on), checks the wrapper bytes (v2.02 or 3.00.01
// FNV, or the DLC2 bodies with only their displacements free: 3.00.01 and 3.00.02, also when the build is not the known one)
// and patches the call sites of every replaced wrapper, then logs one line ("Inflate: ON (libdeflate) N sites"). While on it
// logs "Inflate: N s since the last line: ... thread-s" (decode cost) at most every 10 s; verify mode also times the game's
// zlib on the same 2000 chunks. Call before loadstats::Start (LoadStats leaves these sites alone).
//   timer: LoadStats on (loadstats::InflateTimer): the hook a replaced wrapper's sites jump to, which calls `inner` (the
//   replacement) and times it. nullptr: the sites jump straight to the replacement.
bool Start(const ioctx::Ctx& ctx, const void* (*timer)(int w, InflFn inner));
int Mode();
// Replacement for wrapper w (0 = 420654, 1 = 324D064, 2 = A09A40), nullptr when that wrapper stays the game's.
InflFn Replacement(int w);
// Start's result for the call site at `rva`: -1 = not zinflate's (its wrapper is not replaced, or Inflate is off),
// 0 patched, 1 bytes differ, 2 no room / not atomic (hookpatch.h codes).
int SiteResult(uint32_t rva);

// ---- core, no game code (tests/zinflate_test.cpp) ----
// libdeflate zlib decode with the 420654 contract. 1 = ok (dst and *outLen written), 0 = libdeflate refused (the caller
// falls back; dst and *outLen are untouched, as with the game's wrapper).
int Decode(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize);

}  // namespace zinfl
