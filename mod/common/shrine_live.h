// shrine_live.h - Race-free mid-game live settings reload bridge for Shrine launcher.
//
// Transport (works on native Windows AND Linux/Proton):
//   1. Windows: named auto-reset Win32 Event ("Local\\Nioh3Engine_ShrineReload").
//      Shrine.exe atomically writes Nioh3EngineFix.ini and signals the event (<1 ms wake, 0% idle CPU).
//   2. Cross-platform / Proton fallback: companion trigger file "<ini-dir>\\.shrine-reload"
//      polled every 500 ms on the background watcher thread (WaitForMultipleObjects timeout).
//      The same trigger beside a second ini (Nioh3Menu.ini) counts too: Mod Forge writes it beside the ini it changed.
//      A stale trigger file already present at startup is recorded and ignored until it changes.
//
// Thread safety:
//   * Watcher thread does ALL disk I/O (reading the INI off the Present thread -> zero frame hitch).
//   * Watcher stages a snapshot under an SRWLOCK and sets an atomic pending flag.
//   * Present thread does a single InterlockedCompareExchange check per frame (~1 ns when idle)
//     and TryAcquireSRWLockExclusive when pending, so Present never blocks on disk or locks.
//   * Diff-only apply: only live-applicable keys whose value actually changed from the last
//     baseline are applied; NextLaunch-only keys are never mutated live; g_dirty is NOT set
//     (changes already live on disk), preventing any feedback loop with SaveThread.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <string>

namespace shrine_live {

inline constexpr const wchar_t* kDefaultEventName = L"Local\\Nioh3Engine_ShrineReload";
inline constexpr const wchar_t* kTriggerFileName = L".shrine-reload";

inline std::wstring DirOf(const std::wstring& path) {
    const size_t sep = path.find_last_of(L"\\/");
    return sep == std::wstring::npos ? L"." : path.substr(0, sep);
}

inline std::wstring TriggerPathForIni(const std::wstring& iniPath) {
    return DirOf(iniPath) + L"\\" + kTriggerFileName;
}

struct FileStamp {
    bool exists = false;
    FILETIME mtime = {};
    uint64_t size = 0;

    bool operator==(const FileStamp& o) const {
        return exists == o.exists && size == o.size &&
               mtime.dwLowDateTime == o.mtime.dwLowDateTime &&
               mtime.dwHighDateTime == o.mtime.dwHighDateTime;
    }
    bool operator!=(const FileStamp& o) const { return !(*this == o); }
};

inline FileStamp StatFile(const std::wstring& path) {
    FileStamp s;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) &&
        !(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        s.exists = true;
        s.mtime = fa.ftLastWriteTime;
        s.size = ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    }
    return s;
}

class Watcher {
public:
    using Callback = void (*)(const std::wstring& iniPath, void* ctx);

    bool Start(const std::wstring& iniPath, Callback cb, void* ctx,
               const wchar_t* eventName = kDefaultEventName, DWORD pollMs = 500,
               const std::wstring& secondIni = std::wstring()) {
        if (m_thread || iniPath.empty() || !cb) return false;
        m_ini = iniPath;
        m_trigger = TriggerPathForIni(iniPath);
        m_trigger2 = secondIni.empty() ? std::wstring() : TriggerPathForIni(secondIni);
        m_cb = cb;
        m_ctx = ctx;
        m_pollMs = pollMs ? pollMs : 500;
        SyncStamps();
        m_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!m_stop) return false;
        m_reload = CreateEventW(nullptr, FALSE, FALSE, eventName ? eventName : kDefaultEventName);
        if (!m_reload) {
            CloseHandle(m_stop);
            m_stop = nullptr;
            return false;
        }
        m_thread = CreateThread(nullptr, 0, &Watcher::ThreadProc, this, 0, nullptr);
        if (!m_thread) {
            CloseHandle(m_reload);
            CloseHandle(m_stop);
            m_reload = nullptr;
            m_stop = nullptr;
            return false;
        }
        return true;
    }

    void Stop() {
        if (m_stop) SetEvent(m_stop);
        if (m_thread) {
            WaitForSingleObject(m_thread, 2000);
            CloseHandle(m_thread);
            m_thread = nullptr;
        }
        if (m_reload) {
            CloseHandle(m_reload);
            m_reload = nullptr;
        }
        if (m_stop) {
            CloseHandle(m_stop);
            m_stop = nullptr;
        }
    }

    bool Running() const { return m_thread != nullptr; }
    const std::wstring& TriggerPath() const { return m_trigger; }

private:
    FileStamp Stat2() const { return m_trigger2.empty() ? FileStamp() : StatFile(m_trigger2); }
    void SyncStamps() { m_lastStamp = StatFile(m_trigger); m_lastStamp2 = Stat2(); }
    static DWORD WINAPI ThreadProc(LPVOID param) {
        static_cast<Watcher*>(param)->Run();
        return 0;
    }

    void Run() {
        HANDLE handles[2] = {m_stop, m_reload};
        for (;;) {
            const DWORD w = WaitForMultipleObjects(2, handles, FALSE, m_pollMs);
            if (w == WAIT_OBJECT_0) break;  // stop requested
            if (w == WAIT_OBJECT_0 + 1) {
                // Named event signaled by Shrine.exe: sync trigger stamp so we do not fire twice.
                SyncStamps();
                m_cb(m_ini, m_ctx);
                continue;
            }
            if (w == WAIT_TIMEOUT) {
                const FileStamp now = StatFile(m_trigger), now2 = Stat2();
                if ((now.exists && now != m_lastStamp) || (now2.exists && now2 != m_lastStamp2)) {
                    Sleep(15);  // safety margin if a non-atomic writer is mid-flush
                    SyncStamps();
                    m_cb(m_ini, m_ctx);
                } else {  // unchanged, or removed since
                    m_lastStamp = now;
                    m_lastStamp2 = now2;
                }
                continue;
            }
            break;  // wait error
        }
    }

    std::wstring m_ini;
    std::wstring m_trigger, m_trigger2;  // m_trigger2 empty = one ini only
    Callback m_cb = nullptr;
    void* m_ctx = nullptr;
    DWORD m_pollMs = 500;
    FileStamp m_lastStamp, m_lastStamp2;
    HANDLE m_stop = nullptr;
    HANDLE m_reload = nullptr;
    HANDLE m_thread = nullptr;
};

}  // namespace shrine_live
