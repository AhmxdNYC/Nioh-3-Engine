// The real resolver (bossrush/one/sites.cpp) on a game dump: older_build_sites.exe DUMP NAME... prints "NAME rva head" per site. +NAME = with another mod's jump over its start (14 bytes and a nop, as our hooks write it).
// Built and run by test_older_build_sites.py. The dump file is laid out as the image in memory (file offset = address).
#include "../one/sites.cpp"
#include <cstdarg>
namespace addon {
void Log(const char*, ...) {}
bool Copy(void* d, uint64_t s, size_t n) { if (s < g_img.base || s + n > g_img.end) return false; memcpy(d, (const void*)s, n); return true; }
}  // namespace addon
int main(int argc, char** argv) {
    using namespace addon;
    if (argc < 3) return 2;
    HANDLE f = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE m = f == INVALID_HANDLE_VALUE ? nullptr : CreateFileMappingA(f, nullptr, PAGE_WRITECOPY, 0, 0, nullptr);
    const uint8_t* b = m ? (const uint8_t*)MapViewOfFile(m, FILE_MAP_COPY, 0, 0, 0) : nullptr;
    if (!b) return 2;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    g_img.base = (uintptr_t)b;
    g_img.end = g_img.base + nt->OptionalHeader.SizeOfImage;
    g_img.timestamp = nt->FileHeader.TimeDateStamp;
    g_img.sizeOfImage = nt->OptionalHeader.SizeOfImage;
    g_img.knownBuild = g_img.timestamp == sites::kKnownTimestamp && g_img.sizeOfImage == sites::kKnownSizeOfImage;
    wchar_t none[MAX_PATH] = L"NUL";
    PSkip_SetPathForTest(none);  // a miss writes no report line anywhere
    Sections();
    for (int k = 2; k < argc; ++k) {
        const bool hooked = argv[k][0] == '+';
        const char* const name = argv[k] + hooked;
        const int i = SiteIndex(name);
        if (i < 0) return 2;
        ResolveOne(i);
        if (hooked && g_res[i].addr) {
            uint8_t jump[15] = {0xFF, 0x25, 0, 0, 0, 0, 0x10, 0x32, 0x54, 0x76, 0x98, 0x7F, 0, 0, 0x90};
            memcpy((void*)g_res[i].addr, jump, sizeof jump);
            g_res[i] = Res{};
            ResolveOne(i);
            if (!g_res[i].hookedByOther) g_res[i].addr = 0;
        }
        const char* pattern = nullptr;
        unsigned offset = 0;
        const unsigned head = SiteHead(i, &pattern, &offset);
        const uintptr_t a = Site(name);
        printf("%s %llX %u\n", argv[k], (unsigned long long)(a ? a - g_img.base : 0), head);
    }
    return 0;
}
