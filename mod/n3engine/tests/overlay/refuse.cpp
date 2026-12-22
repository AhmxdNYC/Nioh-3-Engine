// a plugin that says no (refuse), or needs a DLL nobody has (needs_missing, linked against missing.dll which is then not shipped)
#include <windows.h>
#ifdef NEEDS
extern "C" __declspec(dllimport) int MissingFn();
extern "C" __declspec(dllexport) int Use() { return MissingFn(); }
#endif
#ifdef MISSING
extern "C" __declspec(dllexport) int MissingFn() { return 1; }
#endif
BOOL WINAPI DllMain(HINSTANCE, DWORD r, LPVOID) {
#if defined(NEEDS) || defined(MISSING)
    (void)r; return TRUE;
#else
    return r != DLL_PROCESS_ATTACH;
#endif
}
