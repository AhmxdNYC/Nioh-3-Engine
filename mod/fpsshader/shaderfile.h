#pragma once
// ShaderFiles (#165259, pc DECISION #165251 / B2 #165284): this DLL carries same-picture rewrites of whole game shader files
// (shader_dx12\0x<hex>.file) and puts them in place at startup, before the game opens them. Rules:
//   - a game file is replaced only when it is exactly the game's own version (sha256 `base`); any other file is left alone
//     (a game patch changed it, or another tool did) and logged;
//   - the game's original is kept byte-exact in Nioh3Mod_shader_dx12\original\<name> before the swap (sha-checked);
//   - Nioh3Mod_shader_dx12\shaders.txt lists "name base ours" so Restore Vanilla Game (.cmd / .sh) can put the original back;
//   - every write goes to a temp file, is sha-checked, then renamed over the target (no half-written game file);
//   - after a Steam verify / patch puts the original back, the next launch swaps again (same rules);
//   - [Shaders] FileSwap = 0, or the mod turned off ([Mods] FpsShaders = 0), puts the game's original back at the next launch (only over our exact file).
// Runs in Nioh3Mod_Init, before the engine opens shader_dx12.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace shaderfile {

struct Item {
    const char* name;   // "0x29ee0902.file"
    const char* base;   // sha256 hex of the game's own file (Steam v2.02)
    const char* ours;   // sha256 hex of the mod's file
    const void* data;   // the mod's file (embedded)
    size_t size;
};

enum class Act { Swapped, AlreadyOurs, Restored, AlreadyGame, LeftUnknown, Missing, Failed, Info };

struct Outcome {
    Act act;
    std::string line;  // one log line
};

// gameDir ends without a slash. on = [Shaders] FileSwap != 0. keepDir: the folder that holds Nioh3Mod_shader_dx12\ (the engine
// root, common/engine_paths.h); empty = gameDir.
std::vector<Outcome> Apply(const std::wstring& gameDir, const Item* items, size_t n, bool on, const std::wstring& keepDir = std::wstring());

// Hex sha256 of a file ("" when unreadable). Exposed for the test.
std::string FileSha(const std::wstring& path);

// The shipped table (shaderfile.cpp) + the embedded data (RCDATA in this DLL). Fills from the module's resources.
size_t ShippedItems(void* module, Item* out, size_t cap);

// Swaps (on) or puts back (off) the shipped files in the running game's folder; one line per file + the time it ran.
std::vector<Outcome> Run(bool on);

}  // namespace shaderfile
