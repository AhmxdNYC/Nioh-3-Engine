// savetree.h - file-tree layer of the native save library (savelib.h): safe paths (no links, no installed save roots),
// exclusive/atomic file writes, SHA-256, the minimal JSON reader/writer, and the verified tree inventory/copy used by
// manifests and backups (port of tools/saves/saveslot.py inventory / copy_verified). Errors throw Refuse.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace savetree {

struct Refuse : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void Fail(const std::string& why);
struct Held : Refuse { using Refuse::Refuse; };  // a rename Windows still denied (5, 32) after kHeldMs

// A virus scanner or an indexer that has a file open for a moment makes a rename fail with 5 (denied) or 32 (in use). Only these two are
// tried again, for kHeldMs after the first failure; `ready` runs before every try and throws when the rename must not happen any more.
// Returns 0 or the last error. It sleeps: only for the save worker (savelib's StartOp), never for a thread of the game.
constexpr ULONGLONG kHeldMs = 2000;
DWORD Patiently(const std::function<BOOL()>& rename, const std::function<void()>& ready = {}, ULONGLONG waitMs = kHeldMs);

// ---- strings / paths
std::string U8(const std::wstring& w);
std::wstring Wd(const std::string& s);
std::wstring Full(const std::wstring& p);
std::wstring Lower(std::wstring s);
bool IsDriveRoot(const std::wstring& p);
std::wstring Parent(const std::wstring& p);
std::wstring Leaf(const std::wstring& p);
bool Inside(const std::wstring& child, const std::wstring& parent);  // child strictly below parent (case-insensitive)
bool Same(const std::wstring& a, const std::wstring& b);
bool Disjoint(const std::wstring& a, const std::wstring& b);
DWORD Attr(const std::wstring& p);
bool Exists(const std::wstring& p);
bool IsDir(const std::wstring& p);
bool IsFile(const std::wstring& p);
std::wstring Plain(const std::wstring& p);     // full path; the path itself must not be a link / reparse point
std::wstring SafeRoot(const std::wstring& p);  // Plain + never an installed save/cloud path
std::string Hex(const unsigned char* d, size_t n);
std::wstring RandHex(size_t bytes = 16);
void MkdirP(const std::wstring& p);
void MkdirNew(const std::wstring& p);  // exclusive: never reuse an existing directory

// ---- files / hashing
struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~Handle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
std::string ReadAll(const std::wstring& p, size_t cap = 64u << 20);
std::string ReadHead(const std::wstring& p, size_t n);
void WriteNew(const std::wstring& p, const std::string& data);     // exclusive create + flush (open('xb') + fsync)
void WriteAtomic(const std::wstring& p, const std::string& data);  // saveslot.write(): temp file + os.replace
struct Sha {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    Sha() {
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 || BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) < 0)
            Fail("SHA-256 unavailable");
    }
    ~Sha() { if (h) BCryptDestroyHash(h); if (alg) BCryptCloseAlgorithmProvider(alg, 0); }
    void Add(const void* d, size_t n) { if (n && BCryptHashData(h, (PUCHAR)d, (ULONG)n, 0) < 0) Fail("SHA-256 failed"); }
    std::string Done() { unsigned char dig[32]; if (BCryptFinishHash(h, dig, 32, 0) < 0) Fail("SHA-256 failed"); return Hex(dig, 32); }
};
std::string ShaOf(const std::string& d);

// ---- minimal JSON (manifest / sandbox / receipts)
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    long long n = 0;
    std::string s;
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    const J* Get(const char* k) const { for (auto& kv : o) if (kv.first == k) return &kv.second; return nullptr; }
};
J ParseJson(const std::string& text);
J ReadJson(const std::wstring& p);
std::string Esc(const std::string& s);
struct Obj {  // ordered JSON object builder (raw values)
    std::vector<std::pair<std::string, std::string>> kv;
    Obj& S(const std::string& k, const std::string& v) { return Raw(k, Esc(v)); }
    Obj& N(const std::string& k, unsigned long long v) { return Raw(k, std::to_string(v)); }
    Obj& B(const std::string& k, bool v) { return Raw(k, v ? "true" : "false"); }
    Obj& Raw(const std::string& k, const std::string& v) {
        for (auto& x : kv) if (x.first == k) { x.second = v; return *this; }
        kv.emplace_back(k, v); return *this;
    }
    std::string Str() const {
        std::string o = "{";
        for (size_t i = 0; i < kv.size(); ++i) o += (i ? ", " : "") + Esc(kv[i].first) + ": " + kv[i].second;
        return o + "}";
    }
};

// ---- inventory (saveslot.inventory / copy_verified)
struct Entry { unsigned long long size = 0; std::string sha; bool operator==(const Entry& o) const { return size == o.size && sha == o.sha; } };
struct Tree {
    std::map<std::string, Entry> files;
    std::vector<std::string> dirs;  // sorted
    bool operator==(const Tree& o) const { return files == o.files && dirs == o.dirs; }
    bool operator!=(const Tree& o) const { return !(*this == o); }
    std::string Json() const {
        std::string f = "{";
        bool first = true;
        for (auto& kv : files) { f += (first ? "" : ", ") + Esc(kv.first) + ": {\"size\": " + std::to_string(kv.second.size) + ", \"sha256\": " + Esc(kv.second.sha) + "}"; first = false; }
        f += "}";
        std::string d = "[";
        for (size_t i = 0; i < dirs.size(); ++i) d += (i ? ", " : "") + Esc(dirs[i]);
        return "{\"files\": " + f + ", \"dirs\": " + d + "]}";
    }
};
Tree TreeFrom(const J* j);
std::string RelU8(const std::wstring& rel);
std::wstring RelW(const std::string& rel);
Tree Inventory(const std::wstring& root);
void ScanLinks(const std::wstring& root);
void CopyFileNew(const std::wstring& src, const std::wstring& dst);
void CopyTreeInto(const std::wstring& src, const std::wstring& dst, const Tree& t);
Tree CopyVerified(const std::wstring& src, const std::wstring& dst);
bool Digits17(const std::wstring& s);
std::vector<std::wstring> SubDirs(const std::wstring& dir);

}  // namespace savetree
