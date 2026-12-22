// ef_game.cpp - see ef_game.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ef_game.h"
#include "ef_patch.h"
#include "ef_runtime.h"
#include "ef_status.h"
#include "game_build_note.h"
#include "patcher.h"
#include "patches_gen.h"
#include "../../shared/gamerva.h"
#include "../../shared/known_build.h"
#include "../../shared/pattern_skip.h"

namespace efgame {
namespace {

using efrt::Log;

DWORD s_stamp = 0;  // the exe's TimeDateStamp

// #330: what the out-of-date note still names on another game build: the EngineFix features in <asi>.skipped.txt
// ("skipped, pattern not found: EngineFix <feature> (...)"), comma separated, "" = none
std::string SkippedFeatureList() {
    std::string out;
    if (!g_pskip.path[0]) return out;
    HANDLE h = CreateFileW(g_pskip.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    std::string text(64 * 1024, '\0');
    DWORD got = 0;
    const BOOL ok = ReadFile(h, text.data(), (DWORD)text.size(), &got, nullptr);
    CloseHandle(h);
    if (!ok) return out;
    text.resize(got);
    const std::string pre = PSKIP_PREFIX "EngineFix ";
    std::vector<std::string> seen;
    for (size_t at = text.find(pre); at != std::string::npos; at = text.find(pre, at + 1)) {
        const size_t s = at + pre.size(), e = text.find_first_of("(\r\n", s);
        std::string f = text.substr(s, (e == std::string::npos ? text.size() : e) - s);
        while (!f.empty() && f.back() == ' ') f.pop_back();
        if (f.empty() || f.find(PSKIP_ADDR_TAG) != std::string::npos) continue;
        if (std::find(seen.begin(), seen.end(), f) != seen.end()) continue;
        seen.push_back(f);
        out += out.empty() ? f : ", " + f;
    }
    return out;
}

}  // namespace

Game Identify() {
    auto base = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = patcher::Nt(base);
    s_stamp = nt->FileHeader.TimeDateStamp;
    const size_t imageSize = nt->OptionalHeader.SizeOfImage;
    // #77: shared check (mod/shared/known_build.h): the Steam exe, or the same v2.02 code without the Steam DRM wrapper
    const int buildKind = n3kb_classify((uintptr_t)base);
    const bool known = buildKind != N3KB_UNKNOWN;
    efpatch::SetImage(base, imageSize, known);
    static_assert(N3KB_STAMP == gen::kBuildTimestamp && N3KB_SIZE_STEAM == gen::kBuildSizeOfImage, "known_build.h vs patches.json");
    if (buildKind == N3KB_STRIPPED) Log("known-stripped: v2.02 code without the Steam DRM wrapper (SizeOfImage %zX, 7 sections at the Steam RVAs, .text sha matches)", (size_t)nt->OptionalHeader.SizeOfImage);
    Log("Nioh3.exe at %p: TimeDateStamp %08lX SizeOfImage %zX -> %s", base, nt->FileHeader.TimeDateStamp, imageSize,
        known ? "known build (3.00.02)" : nt->FileHeader.TimeDateStamp >= 0x6B1FC343ul ? "OTHER BUILD (DLC2 layout: game addresses by pattern)" : "UNKNOWN BUILD (older than 3.00.01)");
    // every fixed game address goes through Grva() (gamerva.h): identity here on v2.02, pattern lookup on another build
    gamerva::Init((uintptr_t)base, known, &Log);
    efstatus::SetGameNote(gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));  // #330: menu note when Nioh 3 is older/newer than the fixes target
    if (!known) Log("game version note: %s", gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));
    if (!known) {
        // #94070: say which kind of variant this is; the safe, byte-verified groups stay on either way
        Log("exe variant: TimeDateStamp %08lX / SizeOfImage %zu (%s); known is %08X / %u", nt->FileHeader.TimeDateStamp, imageSize,
            nt->OptionalHeader.SizeOfImage == gen::kBuildSizeOfImage ? "same image size, other build stamp (repack/patch)" : "other image size (new game build)",
            (unsigned)gen::kBuildTimestamp, (unsigned)gen::kBuildSizeOfImage);
        Log("other game build: each patch / feature is installed only when its addresses are found by byte pattern and its own "
            "bytes match%s", gamerva::IsDlc2() ? " (DLC2 layout: 3.00.01 or later)"
                                               : " - this exe is older than 3.00.01 (not the DLC2 layout): most features stay off");
    }
    return {base, known};
}

void NoteWhatIsMissing() {
    efstatus::SetGameNote(gamebuild::GameBuildNoticeMissing(s_stamp, N3KB_STAMP, false, SkippedFeatureList().c_str()).c_str());
    if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            Sleep(90000);
            const std::string note = gamebuild::GameBuildNoticeMissing(s_stamp, N3KB_STAMP, false, SkippedFeatureList().c_str());
            efstatus::SetGameNote(note.c_str());
            Log("game version note: %s", note.c_str());
            return 0;
        }, nullptr, 0, nullptr)) CloseHandle(h);
}

}  // namespace efgame
