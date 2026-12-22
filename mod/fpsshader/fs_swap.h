// fs_swap.h - ShaderSwap and ShaderHot on the Pso tool (shared/abi/pso_abi.h). Both are off by default; while both are off nothing is
// registered with the tool and the game's boot path is stock. Notes: notes\gpu-post-exe.md, notes\fast-testing.md.
//
// ShaderSwap ([ShaderSwap] Enabled = 1, fs_swap.cpp): about a third of Nioh 3's post / copy shaders are not in shader_dx12\*.file but
// embedded in Nioh3.exe, and some are built at run time, so a file swap cannot reach them. Every shader the engine builds a PSO from is
// keyed by its container digest (the 16 bytes after "DXBC", what RGP shows for FXC shaders), a DXIL one also by its HASH-part digest,
// an unsigned one by "f" + FNV-1a-64. When <Folder>\<key>.dxbc|.dxil|.cso|.bin exists the PSO is created with that bytecode instead;
// when the runtime refuses it, the tool creates it again from the game's own desc and the key is off for the session. Every shader
// inside Nioh3.exe is logged once; DumpMode = 1 writes those to <Folder>\dump, 2 = every blob seen; LogAll = 1 logs the others too.
//
// ShaderHot ([ShaderHot] Enabled = 1, fs_hot.cpp; DIAGNOSTIC, never play with it on): shader A/B in one launch. <Folder>\<set>\ (at most
// 16 sets) holds on_<key>.<ext> (bound while the set is ON; the game runs the stock file), off_<key>.<ext> (bound while OFF; the
// replacement file is installed) or <key>.<ext> (= on_). For every PSO built from such a shader a twin is made with that bytecode, and
// the tool's bind map binds the twin while the set's switch says so. The game only ever sees its own PSOs. The switch is the Core
// value fs.hot.<set> (shared/fs_ctx_keys.h): written at start, read every 100 ms, so EngineFix's LiveCtl ("Hot.<set> = 0/1") or any
// other writer flips a set live. A set starts in the state of the installed files, so nothing changes until the first switch.
#pragma once
#include <string>
#include "fs_plan.h"

struct N3PsoApi;
struct Nioh3CoreApi;

namespace fsswap {

struct StartInfo {
    const Nioh3CoreApi* core = nullptr;
    volatile long* flag = nullptr;  // [Mods] FpsShaders, live (null = on): 0 = no swap, no twin bound
    fsplan::LogFn log = nullptr;
    std::wstring ini;
};
// Call from Nioh3Mod_Init: PSOs made before the registration are not seen.
void Start(const StartInfo& info);
void StatusLine(char* buf, size_t n);  // "" = both off

}  // namespace fsswap

namespace fshot {

// Indexes the sets and registers with the tool. false = no set (nothing registered).
bool Start(const fsswap::StartInfo& info, const N3PsoApi* pso);
void StatusLine(char* buf, size_t n);  // "ghdm=ON (1 twin(s), 0 failed, 1 file(s), 1234 twin binds)" per set

}  // namespace fshot
