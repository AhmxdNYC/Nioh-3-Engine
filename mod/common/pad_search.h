// pad_search.h - finds a controller in an EMPTY XInput slot without holding up the thread that wants to know.
// Why: Windows searches all devices for an empty slot, about once a second for 3-9 ms (more on a busy PC), and does it on the thread that
// asked. Here a thread of its own asks. Whoever reads the pads asks XInput only for slots with a pad and gets the rest from Found().
//   - no pad known: the empty slots are asked every kLook ms. That also finds pads that come without a device: Steam Remote Play, a
//     wireless receiver that was there all the time.
//   - a pad is there: asking could hold up the reads of that pad, so the empty slots are asked for kAfter ms after Windows reports a new or
//     a lost device (plugged in, unplugged, asleep, awake; Steam Input takes some seconds to give a new pad its slot), else every kRare ms.
//   - in doubt (Wine / Proton, where an empty slot costs nothing; no device reports from Windows; the thread hangs): state() is kNo and the
//     caller asks XInput itself, as it did before.
// One Search per reader. state, Found, Use and Lost belong to the reader's thread. Never unloaded: the thread lives as long as the game.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cfgmgr32.h>
#include <atomic>
#include <cstdint>

namespace padsearch {
using Read = DWORD(WINAPI*)(DWORD slot, void* state);  // XInputGetState; state = 16 bytes
// look: XInput itself searches at most once a second. A little more, and this thread is the one that waits for it, not a reader.
enum State { kNo, kWait, kKnown };  // ask XInput yourself / the first answer is on its way / Found() knows
struct Times { DWORD look = 1050, after = 15000, rare = 10000, idle = 3000, stale = 5000, apart = 250; };

class Search {
 public:
    Times times;                              // tests: shorter; set before Start
    bool (*watch)(Search*) = &WatchDevices;   // tests: their own device reports

    // Once. false = the caller goes on as before.
    bool Start(Read read) {
        if (started_) return beat_.load() != 0;
        started_ = true;
        read_ = read;
        if (!read || OnWine()) return false;
        wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!wake_ || !watch(this)) return false;
        const ULONGLONG now = GetTickCount64();
        asked_ = now;
        beat_ = now;
        const HANDLE t = CreateThread(nullptr, 64 * 1024, Main, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (!t) { beat_ = 0; return false; }
        SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(t);
        return true;
    }
    // Ask this before every reading: it also tells the thread that somebody still wants to know.
    State state() {
        const ULONGLONG beat = beat_.load();
        if (!beat) return kNo;
        const ULONGLONG now = GetTickCount64();
        if (now != asked_.load(std::memory_order_relaxed)) asked_ = now;
        if (asleep_.load() && asleep_.exchange(false)) {
            beat_ = now;
            SetEvent(wake_);
            return kWait;
        }
        if (now > beat && now - beat > times.stale) return kNo;
        return known_.load() ? kKnown : kWait;
    }
    bool Found(DWORD slot) const { return found_.load() >> slot & 1; }
    // Has the reader a pad in this slot, which it reads itself?
    void Use(DWORD slot, bool on) {
        const uint32_t bit = 1u << slot;
        if (((used_.load(std::memory_order_relaxed) & bit) != 0) == on) return;
        if (on) { used_ |= bit; found_ &= ~bit; }
        else used_ &= ~bit;
    }
    void Lost(DWORD slot) { found_ &= ~(1u << slot); }
    // Windows reported a device. Any thread.
    void DeviceChanged() {
        until_ = GetTickCount64() + times.after;
        SetEvent(wake_);
    }

 private:
    static bool OnWine() {
        const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        return nt && GetProcAddress(nt, "wine_get_version");
    }
    static DWORD CALLBACK OnDevice(HCMNOTIFICATION, PVOID self, CM_NOTIFY_ACTION a, PCM_NOTIFY_EVENT_DATA, DWORD) {
        if (a == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL || a == CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL) static_cast<Search*>(self)->DeviceChanged();
        return ERROR_SUCCESS;
    }
    static bool WatchDevices(Search* s) {
        const HMODULE cm = LoadLibraryW(L"cfgmgr32.dll");
        const auto reg = cm ? reinterpret_cast<decltype(&CM_Register_Notification)>(reinterpret_cast<void*>(GetProcAddress(cm, "CM_Register_Notification"))) : nullptr;
        if (!reg) return false;
        // every pad has at least one of the two: HID (also PlayStation and Bluetooth pads) and the Xbox pads' own driver
        static const GUID kinds[] = {{0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}},
                                     {0xEC87F1E3, 0xC13B, 0x4100, {0xB5, 0xF7, 0x8B, 0x84, 0xD5, 0x42, 0x60, 0xCB}}};
        for (const GUID& g : kinds) {
            CM_NOTIFY_FILTER f = {};
            f.cbSize = sizeof f;
            f.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
            f.u.DeviceInterface.ClassGuid = g;
            HCMNOTIFICATION h = nullptr;
            if (reg(&f, s, OnDevice, &h) != CR_SUCCESS) return false;
        }
        return true;
    }
    void Look() {
        const ULONGLONG now = GetTickCount64();
        const uint32_t used = used_.load();
        const bool all = !(used | found_.load()) || now < until_.load() || !lookedAll_ || now - lookedAll_ >= times.rare;
        for (DWORD i = 0; i < 4; ++i) {
            const uint32_t bit = 1u << i;
            if (used & bit) continue;
            if (!all && !(found_.load() & bit)) continue;  // a pad the reader has not taken yet: is it still there?
            uint8_t st[16] = {};
            if (read_(i, st) != ERROR_SUCCESS || (used_.load() & bit)) found_ &= ~bit;
            else found_ |= bit;
        }
        if (all) lookedAll_ = now;
        known_ = true;
    }
    static DWORD WINAPI Main(void* p) {
        Search& s = *static_cast<Search*>(p);
        for (;;) {
            const ULONGLONG now = GetTickCount64(), asked = s.asked_.load();
            if (now > asked && now - asked > s.times.idle) {  // nobody reads pads now: sleep until somebody does
                s.known_ = false;
                s.found_ = 0;
                s.lookedAll_ = 0;
                s.asleep_ = true;
                while (s.asleep_.load()) WaitForSingleObject(s.wake_, INFINITE);
                continue;
            }
            s.Look();
            s.beat_ = GetTickCount64();
            Sleep(s.times.apart);  // many device reports at once are one search
            WaitForSingleObject(s.wake_, s.times.look - s.times.apart);
        }
    }

    bool started_ = false;
    Read read_ = nullptr;
    HANDLE wake_ = nullptr;
    ULONGLONG lookedAll_ = 0;  // the thread's
    std::atomic<ULONGLONG> asked_{0}, beat_{0}, until_{0};
    std::atomic<uint32_t> used_{0}, found_{0};
    std::atomic<bool> known_{false}, asleep_{false};
};
}  // namespace padsearch
