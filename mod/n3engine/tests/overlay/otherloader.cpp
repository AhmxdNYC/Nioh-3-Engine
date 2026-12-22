// otherloader.cpp - a dinput8.dll of some other mod: loads the game folder's .asi files, has none of Ultimate ASI Loader's functions.
#include <windows.h>
#include <string>
extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN) { return E_FAIL; }
static DWORD WINAPI Load(LPVOID) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    LoadLibraryW((std::wstring(p).substr(0, std::wstring(p).rfind(L'\\') + 1) + L"Nioh3Engine.asi").c_str());
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) CloseHandle(CreateThread(nullptr, 0, Load, nullptr, 0, nullptr));
    return TRUE;
}
