// ef_notices.cpp - see ef_notices.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_notices.h"
#include "ef_present.h"
#include "install_check_calc.h"
#include "install_notice.h"
#include "../../common/reports_client.h"
#include "../../common/menu_link.h"
#include "../../perf/rebar.h"

#include <string>

namespace efnotices {
namespace {

using efrt::Log;
using efrt::SelfPathWithExt;
using efstart::Ctx;
using efstart::Info;

// 1.7.56 RB: Resizable BAR / SAM check + one-time notice ([General] ReBarNotice = 1; rebar.cpp, notes\rebar-fix-v3.md)
void CheckRebar(const Ctx& c) {
    const std::wstring rbMarker = SelfPathWithExt(L".rebarnotice");
    auto ri = Info<rebar::StartInfo>(c);
    ri.markerPath = rbMarker.c_str();
    ri.wine = c.wine;
    ri.lastPresent = &efpresent::LastPresent;
    rebar::Start(ri);  // copies the strings; returns at once
}

// GH #298: a 2.0 EngineFix that runs as a root .asi with no Nioh3Engine.asi loader and no Mods\ folder (old 1.x updater
// install): log line, report "install:" line, and one in-game notice per launch (install_check_calc.h)
void CheckInstall() {
    wchar_t sp[MAX_PATH * 2] = {}, ep[MAX_PATH * 2] = {};
    const DWORD sn = GetModuleFileNameW(efrt::Self(), sp, MAX_PATH * 2), en = GetModuleFileNameW(nullptr, ep, MAX_PATH * 2);
    if (sn && sn < MAX_PATH * 2 && en && en < MAX_PATH * 2) {
        const installcheck::Facts f = installcheck::Gather(
            sp, ep, GetModuleHandleW(L"Nioh3Engine.asi") != nullptr,
            [](const std::wstring& p) {
                const DWORD a = GetFileAttributesW(p.c_str());
                return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
            },
            [](const std::wstring& p) {
                const DWORD a = GetFileAttributesW(p.c_str());
                return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
            });
        reports::SetState("install", installcheck::ReportValue(f));
        if (installcheck::Incomplete(f)) {
            Log("%s", installcheck::kLogLine);
            if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
                    // the toast needs the overlay's Present hook; wait for it (20 min max), then take the notice slot (the
                    // ReBAR notice may hold it: wait for that one to finish)
                    for (int i = 0; i < 1200 && efpresent::LastPresent() == 0; ++i) Sleep(1000);
                    if (efpresent::LastPresent() == 0) {
                        Log("INSTALL: overlay not hooked - the incomplete-install notice stays a log line");
                        return 0;
                    }
                    static const char* const kLines[2] = {installcheck::kNotice1, installcheck::kNotice2};
                    switch (installnotice::Queue(&menulink::NoticeBox, [](DWORD ms) { Sleep(ms); }, kLines, 2, 30.0f)) {
                    case installnotice::End::Queued: Log("INSTALL: incomplete-install notice queued (shows once the startup popup is gone, 30 s)"); break;
                    case installnotice::End::NoOverlay: Log("INSTALL: no overlay that can show notices - the incomplete-install notice stays a log line"); break;
                    case installnotice::End::Busy: break;
                    }
                    return 0;
                }, nullptr, 0, nullptr)) CloseHandle(h);
        }
    }
}

}  // namespace

void Start(const Ctx& c) {
    CheckRebar(c);
    CheckInstall();
}

}  // namespace efnotices
