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

int ReadCfg(uint32_t rva) {
    int v = -1;
    if (g_info.known && g_info.base) Rd(g_info.base + Grva(rva), v);
    return v;
}

bool OnWine() {
    static const bool wine = [] {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        return nt && GetProcAddress(nt, "wine_get_version");
    }();
    return wine;
}

