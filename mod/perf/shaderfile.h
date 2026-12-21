#pragma once
// ShaderFiles (#165259, pc DECISION #165251 / B2 #165284): Engine Fix carries same-picture rewrites of whole game shader files
// (shader_dx12\0x<hex>.file) and puts them in place at startup, before the game opens them. Rules:
//   - a game file is replaced only when it is exactly the game's own version (sha256 `base`); any other file is left alone
//     (a game patch changed it, or another tool did) and logged;
//   - the game's original is kept byte-exact in Nioh3Mod_shader_dx12\original\<name> before the swap (sha-checked);
//   - Nioh3Mod_shader_dx12\shaders.txt lists "name base ours" so Restore Vanilla Game (.cmd / .sh) can put the original back;
//   - every write goes to a temp file, is sha-checked, then renamed over the target (no half-written game file);
//   - after a Steam verify / patch puts the original back, the next launch swaps again (same rules);
//   - [Shaders] FileSwap = 0 puts the game's original back at the next launch (only over our exact file).
// Runs in DllMain (kernel32 only, no logging there); the result lines are logged later by the worker.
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

// gameDir ends without a slash. on = [Shaders] FileSwap != 0.
std::vector<Outcome> Apply(const std::wstring& gameDir, const Item* items, size_t n, bool on);

// Hex sha256 of a file ("" when unreadable). Exposed for the test.
std::string FileSha(const std::wstring& path);

// The shipped table (shaderfile.cpp) + the embedded data (RCDATA in the ASI). Fills from the module's resources.
size_t ShippedItems(void* module, Item* out, size_t cap);

// DllMain entry: game dir from the exe path, ShaderFiles from the ASI's ini; keeps the lines for Results().
void RunAtStartup(void* module);
const std::vector<Outcome>& Results();

}  // namespace shaderfile
