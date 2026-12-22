// ossprobe.h - Octree split / Stream-in pump / Save snapshot probe (#152382, #152387, #152396). MEASUREMENT ONLY, all off by default.
// Three E8 call sites retargeted to a near thunk that times the original callee (outermost call per thread):
//   [Debug] OctreeProbe = 1     call 0xED062 -> JobDispatchSplitWork 0xED08C (Octree element pass 0xECF24). Per call: n items
//       (octree+0x16C), join ms, and whether the 48-byte owner world matrix (arg6) changed vs the previous call for the same
//       octree. Summary "OSS oct:" every 600 game frames: calls/frame, n/frame, ms/frame, % calls with an unchanged matrix and the
//       ms/frame those unchanged calls cost (= skip ceiling; mode/id and flag+0x68 are not read, so it is an upper bound).
//   [Debug] StreamPumpProbe = 1 call 0x7251E5 -> stream-in slicer 0x37025C (pump 0x725194, one call per unit in pump+0x248).
//       Per game frame: total ms, units (calls), records activated (unit+0xF4 cursor delta). Line "OSS pump frame" for every
//       frame >= 0.5 ms; "OSS pump:" summary every 600 frames with the worst frame.
//   [Debug] SaveSnapProbe = 1   call 0x5B7857 -> 9 MB save snapshot 0x5B8AAC. Line "OSS save" per call (ms), summary per minute.
//   [Debug] BindFlushProbe = 1  call 0x31F87E -> stage-unit collision bind batch 0x1FC3BB8 (<= 160 gadgets per call). Line
//       "OSS bind call" per call (ms, gadgets), "OSS bind:" summary every 600 frames (#152446).
//   [Debug] DirtyCommitProbe = 1  vtable slot 0x3903248 (0x3903200 +0x48) -> dirty-set commit 0x4C2FB8, entry wrapper. "OSS commit:"
//       every 600 frames: entries/frame, dirty branch share (mask +0x56 & 0x3FF -> 0x4C30B0), ms/frame (#152416).
//   [Debug] PostPrepProbe = 1  vtable slot 0x40EC650 (0x40EC608 slot 9) -> post-effect node Prepare 0x346D49C: "OSS prep/min"
//       calls + ms per minute, "OSS prep caller" first 8 distinct return addresses (#152610).
// 3.00.02 or any DLC2 build whose sites are found by pattern (gamerva::SitesOk): each site's E8 target is byte-checked first; a mismatch leaves that site untouched.
#pragma once
#include <cstdint>

namespace ossprobe {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;
    bool knownBuild = false;
    int64_t (*gameFrames)() = nullptr;  // frames the game presented (the Present tool's count); 0 = use a 60 Hz QPC clock
};

bool Wanted(const wchar_t* iniPath);  // one of its keys is on
bool Start(const StartInfo& info);

}  // namespace ossprobe
