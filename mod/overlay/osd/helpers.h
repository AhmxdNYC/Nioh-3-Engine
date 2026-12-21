// ---- small helpers --------------------------------------------------------------------------------------------------
int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Secs(int64_t ticks) { return (double)ticks / (double)g_freq.QuadPart; }

template <class T>
bool Rd(const void* p, T& out) {
    if (!p) return false;
    __try {
        out = *static_cast<const volatile T*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t* EngineG() {
    if (!g_info.known || !g_info.base) return nullptr;
    uint64_t g = 0;
    if (!Rd(g_info.base + Grva(kRvaFrameMgrPtr), g) || g < 0x10000) return nullptr;
    return reinterpret_cast<uint8_t*>((uintptr_t)g);
}

int ReadCfg(uint32_t rva) {
    int v = -1;
    if (g_info.known && g_info.base) Rd(g_info.base + Grva(rva), v);
    return v;
}

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)p, &m))
        return "?";
    wchar_t w[MAX_PATH] = {};
    GetModuleFileNameW(m, w, MAX_PATH);
    char a[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, w, -1, a, (int)sizeof(a), nullptr, nullptr);
    char buf[MAX_PATH * 2 + 32];
    snprintf(buf, sizeof(buf), "%s+%llX", a, (unsigned long long)((const uint8_t*)p - (const uint8_t*)m));
    return buf;
}

std::string ThreadName() {
    using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static GetDescFn fn = []() -> GetDescFn {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");
        if (!k) k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<GetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
    }();
    std::string out;
    PWSTR w = nullptr;
    if (fn && SUCCEEDED(fn(GetCurrentThread(), &w)) && w) {
        char a[256] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, a, (int)sizeof(a), nullptr, nullptr);
        out = a;
        LocalFree(w);
    }
    return out;
}

const char* StateStr(State s) {
    switch (s) {
        case State::On: return "on";
        case State::WineSkipped: return "off (Wine)";
        case State::Failed: return "failed";
        default: return "off";
    }
}
