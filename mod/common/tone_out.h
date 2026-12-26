// tone_out.h - plays short sounds a mod made itself, through Windows' mixer (waveOut): it mixes with the game's sound and takes nothing from it, and it goes on
// while the game stands still. A new sound replaces the one before. One N3Tone belongs to one thread, never the game's: opening a device takes a moment.
// winmm is loaded from the system folder by its path, so a loader of that name in the game's folder does not matter. Used by Combo Trials.
#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <string.h>
#define N3_TONE_HZ 44100
#define N3_TONE_MAX (N3_TONE_HZ * 3 / 2)  // samples

struct N3Tone { HWAVEOUT dev; WAVEHDR hdr; int16_t px[N3_TONE_MAX]; };
struct N3ToneFns {
    MMRESULT(WINAPI* open)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD);
    MMRESULT(WINAPI* prepare)(HWAVEOUT, LPWAVEHDR, UINT);
    MMRESULT(WINAPI* unprepare)(HWAVEOUT, LPWAVEHDR, UINT);
    MMRESULT(WINAPI* write)(HWAVEOUT, LPWAVEHDR, UINT);
    MMRESULT(WINAPI* reset)(HWAVEOUT);
    MMRESULT(WINAPI* close)(HWAVEOUT);
};
static const N3ToneFns* N3ToneApi() {
    static N3ToneFns f; static int state;
    if (state) return state > 0 ? &f : nullptr;
    wchar_t p[MAX_PATH]; const UINT n = GetSystemDirectoryW(p, MAX_PATH - 12);
    state = -1;
    if (!n || n >= MAX_PATH - 12) return nullptr;
    wcscat(p, L"\\winmm.dll");
    const HMODULE h = LoadLibraryExW(p, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) return nullptr;
    *(FARPROC*)&f.open = GetProcAddress(h, "waveOutOpen"); *(FARPROC*)&f.prepare = GetProcAddress(h, "waveOutPrepareHeader"); *(FARPROC*)&f.unprepare = GetProcAddress(h, "waveOutUnprepareHeader");
    *(FARPROC*)&f.write = GetProcAddress(h, "waveOutWrite"); *(FARPROC*)&f.reset = GetProcAddress(h, "waveOutReset"); *(FARPROC*)&f.close = GetProcAddress(h, "waveOutClose");
    if (f.open && f.prepare && f.unprepare && f.write && f.reset && f.close) state = 1;
    return state > 0 ? &f : nullptr;
}
static void N3ToneClose(N3Tone* t) {
    const N3ToneFns* f = t->dev ? N3ToneApi() : nullptr;
    if (!f) return;
    f->reset(t->dev);
    if (t->hdr.dwFlags & WHDR_PREPARED) f->unprepare(t->dev, &t->hdr, sizeof t->hdr);
    f->close(t->dev);
    t->dev = nullptr; memset(&t->hdr, 0, sizeof t->hdr);
}
static bool N3ToneOpen(N3Tone* t) {
    if (t->dev) return true;
    const N3ToneFns* f = N3ToneApi();
    WAVEFORMATEX w = {WAVE_FORMAT_PCM, 1, N3_TONE_HZ, N3_TONE_HZ * 2, 2, 16, 0};
    if (f && f->open(&t->dev, WAVE_MAPPER, &w, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) return true;
    t->dev = nullptr;
    return false;
}
static bool N3TonePlay(N3Tone* t, const int16_t* px, int n) {  // opens the device when it is not open (or was unplugged)
    if (n < 1 || n > N3_TONE_MAX) return false;
    for (int again = 0; again < 2; ++again) {
        if (!N3ToneOpen(t)) return false;
        const N3ToneFns* f = N3ToneApi();
        f->reset(t->dev);
        if (t->hdr.dwFlags & WHDR_PREPARED) f->unprepare(t->dev, &t->hdr, sizeof t->hdr);
        memset(&t->hdr, 0, sizeof t->hdr);
        memcpy(t->px, px, (size_t)n * 2);
        t->hdr.lpData = (LPSTR)t->px; t->hdr.dwBufferLength = (DWORD)n * 2;
        if (f->prepare(t->dev, &t->hdr, sizeof t->hdr) == MMSYSERR_NOERROR && f->write(t->dev, &t->hdr, sizeof t->hdr) == MMSYSERR_NOERROR) return true;
        N3ToneClose(t);
    }
    return false;
}
