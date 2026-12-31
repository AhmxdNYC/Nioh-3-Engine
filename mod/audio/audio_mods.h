// audio_mods.h - Scans and toggles loose Nioh 3 audio bank mods (<game>/mods/<Folder>/*.srsa|.srst)
// Interoperable 1:1 with Mod Forge (AudioMods.cs) and Nioh3AudioModManager (Shadow78).
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace audiomod {

struct AudioModEntry {
    std::wstring folder;      // directory name under <game>/mods/
    std::string displayName;
    std::string author;
    std::string version;
    std::string description;
    std::vector<std::string> banks;  // normalized lowercase 0x<8hex>.srsa / .srst
    bool enabled = false;
    std::string clashWith;
};

struct AudioModsState {
    std::wstring gameRoot;
    bool hasLooseLoader = false;
    std::vector<AudioModEntry> mods;
};

namespace detail {

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline bool EndsWithCI(const std::string& s, const char* suf) {
    size_t sl = std::strlen(suf);
    if (s.size() < sl) return false;
    return _stricmp(s.c_str() + (s.size() - sl), suf) == 0;
}

inline bool IsLink(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

inline bool FileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

inline bool DirExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

inline bool TryNormalizeBankName(const std::string& fileName, std::string& outNorm, bool& outDisabled) {
    outDisabled = false;
    std::string clean = fileName;
    if (EndsWithCI(clean, ".shrine-off")) {
        clean.resize(clean.size() - 11);
        outDisabled = true;
    }
    const char* ext = nullptr;
    if (EndsWithCI(clean, ".srsa")) {
        ext = ".srsa";
        clean.resize(clean.size() - 5);
    } else if (EndsWithCI(clean, ".srst")) {
        ext = ".srst";
        clean.resize(clean.size() - 5);
    } else {
        return false;
    }
    if (clean.size() == 10 && clean[0] == '0' && (clean[1] == 'x' || clean[1] == 'X')) {
        clean.erase(0, 2);
    }
    if (clean.size() != 8) return false;
    for (char& c : clean) {
        if (!std::isxdigit((unsigned char)c)) return false;
        c = (char)std::tolower((unsigned char)c);
    }
    outNorm = "0x" + clean + ext;
    return true;
}

inline std::string ReadSmallFile(const std::wstring& path, size_t maxBytes = 256 * 1024) {
    if (!FileExists(path) || IsLink(path)) return {};
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER sz{};
    std::string out;
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && (size_t)sz.QuadPart <= maxBytes) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        if (ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr)) out.resize(got);
        else out.clear();
    }
    CloseHandle(h);
    return out;
}

inline void ParseManifestIni(const std::wstring& path, AudioModEntry& e) {
    std::string text = ReadSmallFile(path);
    if (text.empty()) return;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        text.erase(0, 3);
    bool inMod = false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = Trim(nl == std::string::npos ? text.substr(pos) : text.substr(pos, nl - pos));
        pos = (nl == std::string::npos) ? text.size() : nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t end = line.find(']');
            inMod = end != std::string::npos && Lower(Trim(line.substr(1, end - 1))) == "mod";
            continue;
        }
        if (!inMod) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = Lower(Trim(line.substr(0, eq)));
        std::string v = Trim(line.substr(eq + 1));
        if (v.empty()) continue;
        if (k == "displayname" && e.displayName.empty()) e.displayName = v;
        else if (k == "name" && e.displayName.empty()) e.displayName = v;
        else if (k == "author" && e.author.empty()) e.author = v;
        else if (k == "version" && e.version.empty()) e.version = v;
        else if (k == "description" && e.description.empty()) e.description = v;
    }
}

// Lightweight top-level JSON string reader for mod.json / manifest.json / nioh3modmanifest.json
inline std::string ExtractJsonString(const std::string& json, const char* key) {
    std::string needle = std::string("\"") + key + "\"";
    size_t at = 0;
    while ((at = json.find(needle, at)) != std::string::npos) {
        size_t p = at + needle.size();
        while (p < json.size() && (unsigned char)json[p] <= ' ') ++p;
        if (p < json.size() && json[p] == ':') {
            ++p;
            while (p < json.size() && (unsigned char)json[p] <= ' ') ++p;
            if (p < json.size() && json[p] == '"') {
                ++p;
                std::string val;
                while (p < json.size() && json[p] != '"') {
                    if (json[p] == '\\' && p + 1 < json.size()) {
                        ++p;
                        if (json[p] == 'n' || json[p] == 'r' || json[p] == 't') val.push_back(' ');
                        else val.push_back(json[p]);
                    } else {
                        val.push_back(json[p]);
                    }
                    ++p;
                }
                val = Trim(val);
                if (!val.empty()) return val;
            }
        }
        at += needle.size();
    }
    return {};
}

inline void ParseMetadataJson(const std::wstring& path, AudioModEntry& e) {
    std::string json = ReadSmallFile(path);
    if (json.empty()) return;
    if (e.displayName.empty()) e.displayName = ExtractJsonString(json, "mod_name");
    if (e.displayName.empty()) e.displayName = ExtractJsonString(json, "name");
    if (e.author.empty()) e.author = ExtractJsonString(json, "author");
    if (e.version.empty()) e.version = ExtractJsonString(json, "version");
    if (e.description.empty()) e.description = ExtractJsonString(json, "description");
    if (e.description.empty()) e.description = ExtractJsonString(json, "summary");
}

}  // namespace detail

inline bool HasLooseFileLoader(const std::wstring& gameRoot) {
    if (gameRoot.empty()) return false;
    return detail::FileExists(gameRoot + L"\\plugins\\LooseFileLoader.dll")
        || detail::FileExists(gameRoot + L"\\LooseFileLoader.dll")
        || detail::FileExists(gameRoot + L"\\plugins\\LooseFileLoader\\LooseFileLoader.dll");
}

inline AudioModsState ScanAudioMods(const std::wstring& gameRoot) {
    AudioModsState st;
    st.gameRoot = gameRoot;
    while (!st.gameRoot.empty() && (st.gameRoot.back() == L'\\' || st.gameRoot.back() == L'/'))
        st.gameRoot.pop_back();
    st.hasLooseLoader = HasLooseFileLoader(st.gameRoot);
    std::wstring modsDir = st.gameRoot + L"\\mods";
    if (!detail::DirExists(modsDir) || detail::IsLink(modsDir)) return st;

    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW((modsDir + L"\\*").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return st;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (fd.cFileName[0] == L'.') continue;
        std::wstring subName = fd.cFileName;
        std::wstring subPath = modsDir + L"\\" + subName;

        std::set<std::string> active, parked;
        WIN32_FIND_DATAW ffd{};
        HANDLE hff = FindFirstFileW((subPath + L"\\*").c_str(), &ffd);
        if (hff != INVALID_HANDLE_VALUE) {
            do {
                if (ffd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
                std::string fn = detail::WideToUtf8(ffd.cFileName);
                std::string norm;
                bool isOff = false;
                if (detail::TryNormalizeBankName(fn, norm, isOff)) {
                    if (isOff) parked.insert(norm);
                    else active.insert(norm);
                }
            } while (FindNextFileW(hff, &ffd));
            FindClose(hff);
        }
        if (active.empty() && parked.empty()) continue;

        AudioModEntry entry;
        entry.folder = subName;
        entry.enabled = !active.empty();
        std::set<std::string> all = active;
        all.insert(parked.begin(), parked.end());
        entry.banks.assign(all.begin(), all.end());

        detail::ParseManifestIni(subPath + L"\\manifest.ini", entry);
        detail::ParseMetadataJson(subPath + L"\\mod.json", entry);
        detail::ParseMetadataJson(subPath + L"\\manifest.json", entry);
        detail::ParseMetadataJson(subPath + L"\\nioh3modmanifest.json", entry);
        if (entry.displayName.empty()) entry.displayName = detail::WideToUtf8(subName);
        st.mods.push_back(std::move(entry));
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);

    std::sort(st.mods.begin(), st.mods.end(), [](const AudioModEntry& a, const AudioModEntry& b) {
        return _stricmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
    });

    // Detect bank hash clashes across enabled audio mods
    for (size_t i = 0; i < st.mods.size(); ++i) {
        if (!st.mods[i].enabled) continue;
        for (size_t j = i + 1; j < st.mods.size(); ++j) {
            if (!st.mods[j].enabled) continue;
            for (const std::string& b : st.mods[i].banks) {
                if (std::binary_search(st.mods[j].banks.begin(), st.mods[j].banks.end(), b)) {
                    if (st.mods[i].clashWith.empty()) st.mods[i].clashWith = st.mods[j].displayName + " (" + b + ")";
                    if (st.mods[j].clashWith.empty()) st.mods[j].clashWith = st.mods[i].displayName + " (" + b + ")";
                    break;
                }
            }
        }
    }
    return st;
}

inline bool ToggleAudioModFolder(const std::wstring& gameRoot, const std::wstring& folder, bool& outNowEnabled) {
    outNowEnabled = false;
    if (gameRoot.empty() || folder.empty() || folder.find(L'\\') != std::wstring::npos || folder.find(L'/') != std::wstring::npos)
        return false;
    std::wstring cleanRoot = gameRoot;
    while (!cleanRoot.empty() && (cleanRoot.back() == L'\\' || cleanRoot.back() == L'/')) cleanRoot.pop_back();
    std::wstring dir = cleanRoot + L"\\mods\\" + folder;
    if (!detail::DirExists(dir) || detail::IsLink(dir)) return false;

    struct BankFile { std::wstring name; bool isOff; };
    std::vector<BankFile> files;
    bool anyOn = false;
    WIN32_FIND_DATAW fd{};
    HANDLE hf = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return false;
    do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        std::string norm;
        bool isOff = false;
        if (detail::TryNormalizeBankName(detail::WideToUtf8(fd.cFileName), norm, isOff)) {
            files.push_back({fd.cFileName, isOff});
            if (!isOff) anyOn = true;
        }
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
    if (files.empty()) return false;

    const bool targetOn = !anyOn;
    bool ok = true;
    for (const auto& f : files) {
        std::wstring src = dir + L"\\" + f.name;
        if (targetOn && f.isOff) {
            std::wstring dst = src.substr(0, src.size() - 11);
            if (!MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) ok = false;
        } else if (!targetOn && !f.isOff) {
            std::wstring dst = src + L".shrine-off";
            if (!MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) ok = false;
        }
    }
    outNowEnabled = targetOn;
    return ok;
}

}  // namespace audiomod
