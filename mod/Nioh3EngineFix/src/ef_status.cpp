// ef_status.cpp - see ef_status.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <string>
#include "../../n3engine/src/core_api.h"  // before n3svc.h
#include "../../shared/abi/efstatus_abi.h"
#include "../../shared/abi/overlay_abi.h"
#include "ef_status.h"

namespace efstatus {
namespace {

SRWLOCK g_noteLock = SRWLOCK_INIT;
char g_note[N3EFST_NOTE_MAX];

int32_t GameNote(char* out, int32_t cap) {
    if (!out || cap <= 0) return 0;
    AcquireSRWLockShared(&g_noteLock);
    snprintf(out, static_cast<size_t>(cap), "%s", g_note);
    ReleaseSRWLockShared(&g_noteLock);
    return out[0] != 0;
}

}  // namespace

void SetGameNote(const char* text) {
    AcquireSRWLockExclusive(&g_noteLock);
    snprintf(g_note, sizeof g_note, "%s", text ? text : "");
    ReleaseSRWLockExclusive(&g_noteLock);
}

void Publish(const Info& in) {
    static std::string version, names;
    static N3EfStatus st = {N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)};
    if (st.mod_version) return;  // out already: readers hold the texts
    version = in.version ? in.version : "";
    names = in.skippedNames ? in.skippedNames : "";
    while (!names.empty() && names.back() == ' ') names.pop_back();
    st.mod_version = version.c_str();
    st.skipped_names = names.c_str();
    st.applied = in.applied;
    st.skipped = in.skipped;
    st.vrr = in.vrr ? 1 : 0;
    st.game_note = GameNote;
    const auto* ov = static_cast<const N3OverlayApi*>(N3SvcGet(in.core, N3_OVERLAY_SVC, 4));
    const bool ok = N3_SVC_HAS(ov, N3OverlayApi, ef_status) && ov->ef_status && ov->ef_status(&st);
    if (!ok && in.log) in.log("TOOLS: the Menu tool is missing or too old: no startup popup and no version note about Engine Fix");
}

}  // namespace efstatus
