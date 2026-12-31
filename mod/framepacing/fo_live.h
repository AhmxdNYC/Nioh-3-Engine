// fo_live.h - frame overlap's live switches: [Tuning] FO, FO_Test, FO_PPWait and FO_ReplayDelayUs of Nioh3FramePacing.ini.
//
// They have no menu row (FO_Pct has one). The mod's worker looks at the file once a second; a value that changed since the last look
// goes to frameoverlap::SetTuning. What the file holds at launch is not a change: [GpuOpt] FrameOverlap decides the start, and
// FO_PPWait / FO_ReplayDelayUs are read there by frameoverlap::Start.
#pragma once
#include <windows.h>
#include <cstdio>
#include <string>

namespace folive {

constexpr int kKeys = 4;
inline const char* const kName[kKeys] = {"FO_PPWait", "FO_ReplayDelayUs", "FO", "FO_Test"};  // waits first, then the switch

class Watcher {
  public:
    void Begin(const wchar_t* ini) {
        ini_ = ini ? ini : L"";
        time_ = WriteTime();
        Read(last_);
        start_ = (int)GetPrivateProfileIntW(L"GpuOpt", L"FrameOverlap", 0, ini_.c_str()) == 1;
    }
    // set(key, value text) for every value changed since the last look
    template <class Set>
    void Poll(Set&& set) {
        const ULONGLONG t = WriteTime();
        if (!t || t == time_) return;
        time_ = t;
        int now[kKeys];
        Read(now);
        for (int i = 0; i < kKeys; ++i) {
            if (now[i] == last_[i]) continue;
            last_[i] = now[i];
            int v = now[i];
            if (i == 2 && v < 0) v = start_ ? 1 : 0;  // FO = -1: back to what FrameOverlap started with
            char text[16];
            snprintf(text, sizeof text, "%d", v);
            set(kName[i], text);
        }
    }

  private:
    void Read(int (&v)[kKeys]) const {
        v[0] = (int)GetPrivateProfileIntW(L"Tuning", L"FO_PPWait", 2, ini_.c_str());
        v[1] = (int)GetPrivateProfileIntW(L"Tuning", L"FO_ReplayDelayUs", 0, ini_.c_str());
        v[2] = (int)GetPrivateProfileIntW(L"Tuning", L"FO", -1, ini_.c_str());
        v[3] = (int)GetPrivateProfileIntW(L"Tuning", L"FO_Test", 0, ini_.c_str());
    }
    ULONGLONG WriteTime() const {
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (ini_.empty() || !GetFileAttributesExW(ini_.c_str(), GetFileExInfoStandard, &a)) return 0;
        return ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
    }
    std::wstring ini_;
    ULONGLONG time_ = 0;
    int last_[kKeys] = {};
    bool start_ = false;
};

}  // namespace folive
