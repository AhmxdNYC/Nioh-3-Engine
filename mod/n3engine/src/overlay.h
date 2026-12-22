// overlay.h - file overlays for any mod (list format: shared/overlay_list_calc.h). The ASI loader calls our InitializeASI on the
// game's main thread before the game's own main, so everything is in place before the game opens its first data file. We hand the
// loader one virtual path per file, then look at every file the way a game does. A group is served whole or not at all; the
// real game files are only read. Needs an ASI loader whose FindFirstFile also shows files that exist only in the overlay
// (Ultimate ASI Loader 10+); with an older one the check fails, the group is taken back and the report says so.
#pragma once
#include <windows.h>
#include <winternl.h>
#include <psapi.h>
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "liveflag_calc.h"
#include "../../common/engine_paths.h"
#include "../../shared/n3manifest.h"
#include "../../shared/overlay_list_calc.h"

namespace n3ovl {

struct Report {
    std::vector<std::pair<int, std::string>> lines;  // N3_LOG_INFO / WARN / ERROR, text
    int wanted = 0, served = 0;                      // groups with files
    void add(int lvl, const std::string& s) { lines.push_back({lvl, s}); }
};
struct ModOverlay { std::string mod; std::wstring dir; int order; bool list; };  // list: it has an overlay.txt

inline std::string Utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), 0);
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
inline std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // ASCII only (SafeRel)
inline bool ReadAll(const std::wstring& path, size_t cap, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(f, &sz) && sz.QuadPart >= 0 && (uint64_t)sz.QuadPart <= cap;
    DWORD got = 0;
    if (ok) {
        out.assign((size_t)sz.QuadPart, 0);
        ok = out.empty() || (ReadFile(f, &out[0], (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(f);
    return ok;
}

// The real game file, past every redirection: the ASI loader's hooks sit in kernelbase, these calls go to ntdll below them.
class RealFile {
    using ToNt = BOOLEAN(NTAPI*)(PCWSTR, PUNICODE_STRING, PWSTR*, PVOID);
    using FreeStr = VOID(NTAPI*)(PUNICODE_STRING);
    using Create = NTSTATUS(NTAPI*)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
    HANDLE h_ = INVALID_HANDLE_VALUE;

public:
    explicit RealFile(const std::wstring& path) {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        auto toNt = (ToNt)(void*)GetProcAddress(nt, "RtlDosPathNameToNtPathName_U");
        auto freeStr = (FreeStr)(void*)GetProcAddress(nt, "RtlFreeUnicodeString");
        auto create = (Create)(void*)GetProcAddress(nt, "NtCreateFile");
        UNICODE_STRING u{};
        if (!toNt || !freeStr || !create || !toNt(path.c_str(), &u, nullptr, nullptr)) return;
        OBJECT_ATTRIBUTES oa;
        InitializeObjectAttributes(&oa, &u, OBJ_CASE_INSENSITIVE, nullptr, nullptr);
        IO_STATUS_BLOCK io{};
        HANDLE h = nullptr;
        const ULONG kOpen = 1, kSync = 0x20, kFile = 0x40;  // FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, FILE_NON_DIRECTORY_FILE
        if (create(&h, FILE_GENERIC_READ, &oa, &io, nullptr, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, kOpen, kSync | kFile, nullptr, 0) >= 0) h_ = h;
        freeStr(&u);
    }
    ~RealFile() { if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_); }
    RealFile(const RealFile&) = delete;
    RealFile& operator=(const RealFile&) = delete;
    bool Info(uint64_t& size, uint64_t& time) const {
        BY_HANDLE_FILE_INFORMATION i;
        if (h_ == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(h_, &i)) return false;
        size = ((uint64_t)i.nFileSizeHigh << 32) | i.nFileSizeLow;
        time = ((uint64_t)i.ftLastWriteTime.dwHighDateTime << 32) | i.ftLastWriteTime.dwLowDateTime;
        return true;
    }
    bool Crc(uint32_t& crc) const {
        std::vector<char> buf(1 << 20);
        crc = 0;
        for (DWORD got = 0;;) {
            if (!ReadFile(h_, buf.data(), (DWORD)buf.size(), &got, nullptr)) return false;
            if (!got) return true;
            crc = Crc32(crc, buf.data(), got);
        }
    }
};

using AddPath_t = bool(WINAPI*)(const wchar_t*, const wchar_t*, int);
using RemovePath_t = void(WINAPI*)(const wchar_t*);
using GetPath_t = bool(WINAPI*)(const wchar_t*, wchar_t*, size_t);
struct Provider { HMODULE mod = nullptr; AddPath_t add = nullptr; RemovePath_t remove = nullptr; GetPath_t get = nullptr; std::string text; };

// "10.1.4" from the file's version block. version.dll is not loaded for this: the fixed block is found by its signature.
inline std::string FileVersion(HMODULE m) {
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));  // VS_VERSION_INFO, RT_VERSION
    HGLOBAL g = r ? LoadResource(m, r) : nullptr;
    const BYTE* p = g ? (const BYTE*)LockResource(g) : nullptr;
    const DWORD n = p ? SizeofResource(m, r) : 0;
    for (DWORD i = 0; i + 16 <= n; i += 4)
        if (*(const DWORD*)(p + i) == 0xFEEF04BD) {
            const DWORD ms = *(const DWORD*)(p + i + 8), ls = *(const DWORD*)(p + i + 12);
            return std::to_string(HIWORD(ms)) + "." + std::to_string(LOWORD(ms)) + "." + std::to_string(HIWORD(ls));
        }
    return "of unknown version";
}
// Every loaded ASI loader with the functions (two can be there, e.g. dinput8.dll and winmm.dll).
inline std::vector<Provider> Providers(std::string& others) {
    std::vector<Provider> out;
    std::vector<HMODULE> mods(1024);
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods.data(), (DWORD)(mods.size() * sizeof(HMODULE)), &need)) return out;
    mods.resize((std::min)(mods.size(), (size_t)need / sizeof(HMODULE)));
    for (HMODULE m : mods) {
        const bool ual = GetProcAddress(m, "IsUltimateASILoader") != nullptr;
        Provider p;
        p.mod = m;
        p.add = (AddPath_t)(void*)GetProcAddress(m, "AddVirtualPathForOverloadW");
        p.remove = (RemovePath_t)(void*)GetProcAddress(m, "RemoveVirtualPathFromOverloadW");
        p.get = (GetPath_t)(void*)GetProcAddress(m, "GetOverloadedFilePathW");
        if (!ual && !p.add) continue;
        wchar_t path[MAX_PATH] = L"";
        GetModuleFileNameW(m, path, MAX_PATH);
        const wchar_t* s = wcsrchr(path, L'\\');
        p.text = Utf8(s ? s + 1 : path) + " " + FileVersion(m);
        if (p.add && p.remove) out.push_back(p);
        else others += (others.empty() ? "" : ", ") + p.text;
    }
    return out;
}

// Names and sizes FindFirstFile / FindNextFile give for a pattern. A lookup costs the loader one look at every overlaid file, so
// a folder is listed once instead of asking for each of its files.
inline std::map<std::string, uint64_t> Listing(const std::wstring& pattern) {
    std::map<std::string, uint64_t> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do out[LowerAscii(Utf8(fd.cFileName))] = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}
// The file as a game sees it, compared with ours: listed with the right size (Nioh 3 asks FindFirstFile first and takes the
// size from it), and the open handle is our file.
inline bool Seen(const std::map<std::string, uint64_t>& list, const std::string& name, const std::wstring& game, const std::wstring& target, uint64_t size, std::string& why) {
    const auto it = list.find(LowerAscii(name));
    if (it == list.end()) { why = "is not listed"; return false; }
    if (it->second != size) { why = "is listed with another size"; return false; }
    BY_HANDLE_FILE_INFORMATION i[2];
    for (int k = 0; k < 2; ++k) {
        HANDLE f = CreateFileW((k ? target : game).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        const BOOL ok = f != INVALID_HANDLE_VALUE && GetFileInformationByHandle(f, &i[k]);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (!ok) { why = "cannot be opened"; return false; }
    }
    if (i[0].dwVolumeSerialNumber != i[1].dwVolumeSerialNumber || i[0].nFileIndexHigh != i[1].nFileIndexHigh || i[0].nFileIndexLow != i[1].nFileIndexLow ||
        i[0].nFileSizeLow != i[1].nFileSizeLow || i[0].nFileSizeHigh != i[1].nFileSizeHigh) { why = "opens another file"; return false; }
    return true;
}

// Is the group's own data complete, and are the real files still those it was built from? "" = yes.
inline std::string Stale(const std::wstring& game, const std::wstring& dir, const Group& g) {
    for (const Base& b : g.bases) {
        RealFile f(game + Wide(b.rel));
        uint64_t size = 0, time = 0;
        const bool there = f.Info(size, time);
        int same = SameBase(b, there, size, time);
        if (same < 0) { uint32_t c = 0; same = f.Crc(c) && c == b.crc; }
        if (!same) return "the game's " + b.rel + (there ? " changed" : " is missing");
    }
    for (const Count& c : g.counts) {
        uint32_t n = 0;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((game + Wide(c.pattern)).c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do n += !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        if (n != c.n) return "the game now has " + std::to_string(n) + " files " + c.pattern + ", not " + std::to_string(c.n);
    }
    for (const File& x : g.files) {
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (!GetFileAttributesExW((dir + Wide(x.rel)).c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            return "its file " + x.rel + " is missing";
        if ((((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow) != x.size) return "its file " + x.rel + " is damaged";
    }
    return "";
}

// Mods with Overlay=1 that are installed and switched on, in load order. A later one wins a file two of them bring.
inline std::vector<ModOverlay> Mods(const N3P_Roots& r) {
    std::vector<ModOverlay> out;
    const std::wstring mods = r.mods, ini = std::wstring(r.engine) + L"Nioh3Engine.ini";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((mods + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        const std::wstring dir = mods + fd.cFileName + L"\\";
        std::string text, err;
        n3m::Manifest m;
        if (!ReadAll(dir + L"manifest.ini", n3m::kMaxText, text) || !n3m::Parse(text, m, err) || !m.overlay || m.tool) continue;
        if (!N3P_IsFile((dir + Wide(m.dll)).c_str())) continue;
        wchar_t val[32] = L"";
        GetPrivateProfileStringW(L"Mods", Wide(m.name).c_str(), L"", val, 32, ini.c_str());
        if (!ModOnFromIni(val, m.defaultOn)) continue;
        out.push_back({m.name, dir + L"overlay\\", m.order >= 0 ? m.order : n3m::kNoOrder, N3P_IsFile((dir + L"overlay\\overlay.txt").c_str()) != 0});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const ModOverlay& a, const ModOverlay& b) { return a.order != b.order ? a.order < b.order : n3m::Lower(a.mod) < n3m::Lower(b.mod); });
    return out;
}

inline bool Serve(const Provider& p, const std::wstring& game, const std::wstring& dir, const Group& g, int prio, std::string& why) {
    size_t n = 0;
    for (; n < g.files.size(); ++n) {
        const std::wstring rel = Wide(g.files[n].rel);
        if (!p.add((game + rel).c_str(), (dir + rel).c_str(), prio)) { why = g.files[n].rel + " was refused"; break; }
    }
    if (n == g.files.size()) {
        size_t k = 0;
        std::map<std::string, std::map<std::string, uint64_t>> lists;
        for (; k < n; ++k) {
            const std::string& r = g.files[k].rel;
            const std::string sub = LowerAscii(r.substr(0, r.rfind('\\') + 1)), name = r.substr(r.rfind('\\') + 1);
            const std::wstring rel = Wide(r);
            const bool first = !lists.count(sub);
            if (first) lists[sub] = Listing(game + Wide(sub) + L"*");
            if (!Seen(lists[sub], name, game + rel, dir + rel, g.files[k].size, why) ||
                (first && !Seen(Listing(game + rel), name, game + rel, dir + rel, g.files[k].size, why))) { why = r + " " + why; break; }
        }
        if (k == n) return true;
    }
    while (n) p.remove((game + Wide(g.files[--n].rel)).c_str());
    return false;
}

// Mod Forge and the in-game Outfits tab read this file to tell the player what the last game start did.
inline void WriteStatus(const std::wstring& dir, const std::string& text) {
    HANDLE f = CreateFileW((dir + L"overlay-status.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, text.data(), (DWORD)text.size(), &w, nullptr);
    CloseHandle(f);
}

inline void Run(const wchar_t* gameDir, Report& rep) {
    static N3P_Roots roots;
    if (!N3P_Resolve(gameDir, &roots)) return;
    const std::vector<ModOverlay> mods = Mods(roots);
    if (mods.empty()) return;
    const std::wstring game = gameDir;
    for (const ModOverlay& m : mods)  // everything off in Mod Forge, or a new install where nothing was built yet
        if (!m.list) rep.add(N3_LOG_INFO, "overlay of " + m.mod + ": none, the game uses its own files. If something is on in Mod Forge, open Mod Forge once");
    if (std::none_of(mods.begin(), mods.end(), [](const ModOverlay& m) { return m.list; })) return;
    std::string others;
    const std::vector<Provider> prov = Providers(others);
    int prio = 1000;
    for (const ModOverlay& m : mods) {
        ++prio;
        if (!m.list) continue;
        std::string text, err, status;
        std::vector<Group> groups;
        const std::string who = "overlay of " + m.mod;
        DeleteFileW((m.dir + L"overlay-status.txt").c_str());  // the last start's answer must not outlive a start that breaks off
        if (!ReadAll(m.dir + L"overlay.txt", kMaxText, text) || !Parse(text, groups, err)) {
            rep.add(N3_LOG_WARN, who + " off: overlay.txt cannot be used" + (err.empty() ? "" : " (" + err + ")"));
            WriteStatus(m.dir, "off\t*\tlist\t" + err + "\n");
            ++rep.wanted;
            continue;
        }
        for (const Group& g : groups) {
            if (g.files.empty()) continue;
            ++rep.wanted;
            LARGE_INTEGER t0, t1, fq;
            QueryPerformanceFrequency(&fq);
            QueryPerformanceCounter(&t0);
            std::string why = Stale(game, m.dir, g), kind = "stale", via;
            bool ok = false;
            if (!why.empty()) why += ". Open Mod Forge once, it builds the files again";
            else {
                kind = "loader";
                why = prov.empty() ? "no ASI loader with virtual files" + (others.empty() ? std::string() : " (found " + others + ")") : "";
                for (size_t i = 0; i < prov.size() && !ok; ++i) {
                    std::string w;
                    for (const File& x : g.files) {  // somebody else's redirection of the same file: we win, say so
                        wchar_t cur[1024] = L"";
                        if (prov[i].get && prov[i].get((game + Wide(x.rel)).c_str(), cur, 1024) && cur[0])
                            rep.add(N3_LOG_WARN, who + ": " + x.rel + " was already replaced by " + Utf8(cur) + "; that copy is not used this launch");
                    }
                    ok = Serve(prov[i], game, m.dir, g, prio, w);
                    via = prov[i].text;
                    if (!ok) why += (why.empty() ? "" : "; ") + via + ": " + w;
                }
            }
            QueryPerformanceCounter(&t1);
            if (ok) {
                ++rep.served;
                rep.add(N3_LOG_INFO, who + " active: " + g.name + ", " + std::to_string(g.files.size()) + " files through " + via + " in " + std::to_string((t1.QuadPart - t0.QuadPart) * 1000 / fq.QuadPart) + " ms");
                status += "active\t" + g.name + "\t" + std::to_string(g.files.size()) + "\t" + via + "\n";
            } else {
                rep.add(N3_LOG_WARN, who + " off: " + g.name + ": " + why + "; the game uses its own files");
                status += "off\t" + g.name + "\t" + kind + "\t" + why + "\n";
            }
        }
        WriteStatus(m.dir, status.empty() ? "empty\n" : status);
    }
}
}  // namespace n3ovl
