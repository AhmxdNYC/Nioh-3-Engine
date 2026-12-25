// savetree.cpp - see savetree.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "savetree.h"
#pragma comment(lib, "bcrypt.lib")

namespace savetree {
namespace {

struct Parser {
    const char* p; const char* e;
    void Ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
    [[noreturn]] void Bad() { Fail("Malformed JSON"); }
    static void Put(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
        else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 63)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
    }
    unsigned Hex4() {
        if (e - p < 4) Bad();
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++; v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else Bad();
        }
        return v;
    }
    std::string Str() {
        if (p >= e || *p != '"') Bad();
        ++p;
        std::string out;
        while (p < e && *p != '"') {
            char c = *p++;
            if (c != '\\') { out += c; continue; }
            if (p >= e) Bad();
            char x = *p++;
            switch (x) {
                case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
                case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break;
                case 'r': out += '\r'; break; case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = Hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        p += 2; unsigned lo = Hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    Put(out, cp); break;
                }
                default: Bad();
            }
        }
        if (p >= e) Bad();
        ++p;
        return out;
    }
    J Val(int depth = 0) {
        if (depth > 32) Bad();
        Ws();
        if (p >= e) Bad();
        J v;
        if (*p == '{') {
            v.t = J::Obj; ++p; Ws();
            if (p < e && *p == '}') { ++p; return v; }
            for (;;) {
                Ws(); std::string k = Str(); Ws();
                if (p >= e || *p != ':') Bad();
                ++p;
                v.o.emplace_back(std::move(k), Val(depth + 1));
                Ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == '}') { ++p; return v; }
                Bad();
            }
        }
        if (*p == '[') {
            v.t = J::Arr; ++p; Ws();
            if (p < e && *p == ']') { ++p; return v; }
            for (;;) {
                v.a.push_back(Val(depth + 1)); Ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == ']') { ++p; return v; }
                Bad();
            }
        }
        if (*p == '"') { v.t = J::Str; v.s = Str(); return v; }
        if (e - p >= 4 && !strncmp(p, "true", 4)) { p += 4; v.t = J::Bool; v.b = true; return v; }
        if (e - p >= 5 && !strncmp(p, "false", 5)) { p += 5; v.t = J::Bool; return v; }
        if (e - p >= 4 && !strncmp(p, "null", 4)) { p += 4; return v; }
        if (*p == '-' || (*p >= '0' && *p <= '9')) {
            v.t = J::Num; bool neg = *p == '-'; if (neg) ++p;
            if (p >= e || *p < '0' || *p > '9') Bad();
            while (p < e && *p >= '0' && *p <= '9') v.n = v.n * 10 + (*p++ - '0');
            while (p < e && (*p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-' || (*p >= '0' && *p <= '9'))) ++p;
            if (neg) v.n = -v.n;
            return v;
        }
        Bad();
    }
};
void Walk(const std::wstring& root, const std::wstring& rel, Tree* t, int depth) {
    if (depth > 64) Fail("Directory tree too deep");
    const std::wstring dir = rel.empty() ? root : root + L"\\" + rel;
    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return;  // empty directory
        Fail("Cannot list " + U8(dir));
    }
    struct Closer { HANDLE h; ~Closer() { FindClose(h); } } closer{h};
    std::vector<std::pair<std::wstring, bool>> kids;
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        const std::wstring childRel = rel.empty() ? std::wstring(d.cFileName) : rel + L"\\" + d.cFileName;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) Fail("Links/reparse points forbidden: " + U8(root + L"\\" + childRel));
        kids.emplace_back(childRel, (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
    } while (FindNextFileW(h, &d));
    if (GetLastError() != ERROR_NO_MORE_FILES) Fail("Directory read error: " + U8(dir));
    for (auto& k : kids) {
        if (k.second) {
            if (t) t->dirs.push_back(RelU8(k.first));
            Walk(root, k.first, t, depth + 1);
            continue;
        }
        if (!t) continue;
        const std::wstring path = root + L"\\" + k.first;
        Handle f;
        f.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (f.h == INVALID_HANDLE_VALUE) Fail("Cannot open " + U8(path));
        BY_HANDLE_FILE_INFORMATION bi{};
        if (!GetFileInformationByHandle(f.h, &bi) || bi.nNumberOfLinks != 1) Fail("Only ordinary single-link files allowed");
        Sha s;
        static thread_local std::unique_ptr<char[]> buf(new char[1 << 20]);
        unsigned long long total = 0;
        for (;;) {
            DWORD n = 0;
            if (!ReadFile(f.h, buf.get(), 1 << 20, &n, nullptr)) Fail("Read failed: " + U8(path));
            if (!n) break;
            s.Add(buf.get(), n);
            total += n;
        }
        t->files[RelU8(k.first)] = Entry{total, s.Done()};
    }
}

}  // namespace

void Fail(const std::string& why) { throw Refuse(why); }

// ---------------------------------------------------------------- strings / paths
std::string U8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring Wd(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::wstring Full(const std::wstring& p) {
    wchar_t b[32768];
    DWORD n = GetFullPathNameW(p.c_str(), 32768, b, nullptr);
    std::wstring r = n && n < 32768 ? std::wstring(b, n) : p;
    for (auto& c : r) if (c == L'/') c = L'\\';
    while (r.size() > 3 && r.back() == L'\\') r.pop_back();
    return r;
}
std::wstring Lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
bool IsDriveRoot(const std::wstring& p) {
    std::wstring s = p;
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    return s.empty() || s.find(L'\\') == std::wstring::npos || (s.size() >= 2 && s.rfind(L'\\') == 1 && s[0] == L'\\');
}
std::wstring Parent(const std::wstring& p) { auto i = p.find_last_of(L'\\'); return i == std::wstring::npos ? p : p.substr(0, i); }
std::wstring Leaf(const std::wstring& p) { auto i = p.find_last_of(L'\\'); return i == std::wstring::npos ? p : p.substr(i + 1); }
bool Inside(const std::wstring& child, const std::wstring& parent) {  // child strictly below parent (case-insensitive)
    const std::wstring c = Lower(child), p = Lower(parent);
    return c.size() > p.size() && c.compare(0, p.size(), p) == 0 && c[p.size()] == L'\\';
}
bool Same(const std::wstring& a, const std::wstring& b) { return Lower(a) == Lower(b); }
DWORD Attr(const std::wstring& p) { return GetFileAttributesW(p.c_str()); }
bool Exists(const std::wstring& p) { return Attr(p) != INVALID_FILE_ATTRIBUTES; }
bool IsDir(const std::wstring& p) { DWORD a = Attr(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
bool IsFile(const std::wstring& p) { DWORD a = Attr(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
// saveslot.plain(): the path itself must not be a link / reparse point. (Ancestors are not walked: Proton prefixes may keep
// the user's folders behind host symlinks; every tree we read or write is still walked link-free below.)
std::wstring Plain(const std::wstring& p) {
    std::wstring f = Full(p);
    DWORD a = Attr(f);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT)) Fail("Links/reparse points forbidden: " + U8(f));
    return f;
}
std::wstring SafeRoot(const std::wstring& p) {
    std::wstring f = Plain(p), n = Lower(f);
    for (auto& c : n) if (c == L'\\') c = L'/';
    const std::wstring k = L"/koeitecmo";
    if (n.find(k + L"/") != std::wstring::npos || (n.size() >= k.size() && n.compare(n.size() - k.size(), k.size(), k) == 0) ||
        n.find(L"/userdata/") != std::wstring::npos)
        Fail("Installed save/cloud paths forbidden; use a new disposable sandbox");
    return f;
}
std::string Hex(const unsigned char* d, size_t n) {
    static const char* x = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) { s += x[d[i] >> 4]; s += x[d[i] & 15]; }
    return s;
}
std::wstring RandHex(size_t bytes) {
    unsigned char b[32] = {};
    if (bytes > sizeof b) bytes = sizeof b;
    if (BCryptGenRandom(nullptr, b, (ULONG)bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        LARGE_INTEGER q; QueryPerformanceCounter(&q);
        for (size_t i = 0; i < bytes; ++i) b[i] = (unsigned char)((q.QuadPart >> ((i % 8) * 8)) ^ (GetCurrentThreadId() * 131 + i * 17));
    }
    return Wd(Hex(b, bytes));
}
void MkdirP(const std::wstring& p) {
    if (IsDir(p)) return;
    std::wstring par = Parent(p);
    if (par != p && !par.empty() && !IsDriveRoot(p)) MkdirP(par);
    if (!CreateDirectoryW(p.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) Fail("Cannot create directory " + U8(p));
}
void MkdirNew(const std::wstring& p) {  // exclusive: never reuse an existing directory
    if (!CreateDirectoryW(p.c_str(), nullptr)) Fail("Directory exists or cannot be created: " + U8(p));
}

// ---------------------------------------------------------------- files / hashing
std::string ReadAll(const std::wstring& p, size_t cap) {
    Handle f;
    f.h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f.h == INVALID_HANDLE_VALUE) Fail("Cannot read " + U8(p));
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f.h, &sz) || (uint64_t)sz.QuadPart > cap) Fail("Unexpected file size: " + U8(p));
    std::string d((size_t)sz.QuadPart, 0);
    size_t got = 0;
    while (got < d.size()) {
        DWORD n = 0, want = (DWORD)std::min<size_t>(d.size() - got, 1u << 20);
        if (!ReadFile(f.h, d.data() + got, want, &n, nullptr) || !n) Fail("Read failed: " + U8(p));
        got += n;
    }
    return d;
}
std::string ReadHead(const std::wstring& p, size_t n) {
    Handle f;
    f.h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f.h == INVALID_HANDLE_VALUE) return {};
    std::string d(n, 0);
    DWORD got = 0;
    if (!ReadFile(f.h, d.data(), (DWORD)n, &got, nullptr)) return {};
    d.resize(got);
    return d;
}
void WriteNew(const std::wstring& p, const std::string& data) {  // exclusive create + flush (open('xb') + fsync)
    Handle f;
    f.h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f.h == INVALID_HANDLE_VALUE) Fail("Cannot create " + U8(p));
    size_t put = 0;
    while (put < data.size()) {
        DWORD n = 0, want = (DWORD)std::min<size_t>(data.size() - put, 1u << 20);
        if (!WriteFile(f.h, data.data() + put, want, &n, nullptr) || n != want) Fail("Write failed: " + U8(p));
        put += n;
    }
    if (!FlushFileBuffers(f.h)) Fail("Flush failed: " + U8(p));
}
DWORD Patiently(const std::function<BOOL()>& rename, const std::function<void()>& ready, ULONGLONG waitMs) {
    for (ULONGLONG first = 0;;) {
        if (ready) ready();
        if (rename()) return 0;
        const DWORD e = GetLastError();
        const ULONGLONG now = GetTickCount64();
        if (!first) first = now;
        if ((e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION) || now - first >= waitMs) return e;
        Sleep(100);
    }
}
void WriteAtomic(const std::wstring& p, const std::string& data) {  // saveslot.write(): temp file + os.replace
    const std::wstring tmp = p + L"." + RandHex() + L".tmp";
    WriteNew(tmp, data);
    if (const DWORD e = Patiently([&] { return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH); })) {
        DeleteFileW(tmp.c_str());
        const std::string why = "Cannot replace " + U8(p) + " (" + std::to_string(e) + ")";
        if (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION) throw Held(why);
        Fail(why);
    }
}
std::string ShaOf(const std::string& d) { Sha s; s.Add(d.data(), d.size()); return s.Done(); }

// ---------------------------------------------------------------- minimal JSON (manifest / sandbox / receipts)
J ParseJson(const std::string& text) {
    size_t off = text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF ? 3 : 0;
    Parser ps{text.data() + off, text.data() + text.size()};
    J v = ps.Val();
    ps.Ws();
    if (ps.p != ps.e) Fail("Malformed JSON (trailing data)");
    return v;
}
J ReadJson(const std::wstring& p) { Plain(p); return ParseJson(ReadAll(p, 256u << 20)); }
std::string Esc(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

// ---------------------------------------------------------------- inventory (saveslot.inventory / copy_verified / identity)
Tree TreeFrom(const J* j) {
    Tree t;
    const J* f = j ? j->Get("files") : nullptr;
    const J* d = j ? j->Get("dirs") : nullptr;
    if (!f || f->t != J::Obj || !d || d->t != J::Arr) Fail("Manifest tree malformed");
    for (auto& kv : f->o) {
        const J* sz = kv.second.Get("size"); const J* sh = kv.second.Get("sha256");
        if (!sz || sz->t != J::Num || !sh || sh->t != J::Str) Fail("Manifest entry malformed");
        t.files[kv.first] = Entry{(unsigned long long)sz->n, sh->s};
    }
    for (auto& x : d->a) { if (x.t != J::Str) Fail("Manifest dir malformed"); t.dirs.push_back(x.s); }
    std::sort(t.dirs.begin(), t.dirs.end());
    return t;
}
std::string RelU8(const std::wstring& rel) { std::string s = U8(rel); for (auto& c : s) if (c == '\\') c = '/'; return s; }
std::wstring RelW(const std::string& rel) { std::wstring w = Wd(rel); for (auto& c : w) if (c == L'/') c = L'\\'; return w; }

Tree Inventory(const std::wstring& root) {
    Plain(root);
    if (!IsDir(root)) Fail("Missing directory: " + U8(root));
    Tree t;
    Walk(root, L"", &t, 0);
    std::sort(t.dirs.begin(), t.dirs.end());
    return t;
}
void ScanLinks(const std::wstring& root) { Plain(root); if (IsDir(root)) Walk(root, L"", nullptr, 0); }

void CopyFileNew(const std::wstring& src, const std::wstring& dst) {
    Handle a, b;
    a.h = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (a.h == INVALID_HANDLE_VALUE) Fail("Cannot open " + U8(src));
    b.h = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (b.h == INVALID_HANDLE_VALUE) Fail("Cannot create " + U8(dst));
    static thread_local std::unique_ptr<char[]> buf(new char[1 << 20]);
    for (;;) {
        DWORD n = 0, w = 0;
        if (!ReadFile(a.h, buf.get(), 1 << 20, &n, nullptr)) Fail("Read failed: " + U8(src));
        if (!n) break;
        if (!WriteFile(b.h, buf.get(), n, &w, nullptr) || w != n) Fail("Write failed: " + U8(dst));
    }
    if (!FlushFileBuffers(b.h)) Fail("Flush failed: " + U8(dst));
}
void CopyTreeInto(const std::wstring& src, const std::wstring& dst, const Tree& t) {
    for (auto& d : t.dirs) MkdirP(dst + L"\\" + RelW(d));
    for (auto& f : t.files) {
        const std::wstring out = dst + L"\\" + RelW(f.first);
        MkdirP(Parent(out));
        CopyFileNew(src + L"\\" + RelW(f.first), out);
    }
}
Tree CopyVerified(const std::wstring& src, const std::wstring& dst) {
    Tree expected = Inventory(src);
    if (expected.files.empty()) Fail("Empty save copy");
    MkdirNew(dst);  // exclusive destination, never overwrite
    CopyTreeInto(src, dst, expected);
    if (Inventory(src) != expected || Inventory(dst) != expected) Fail("Copy changed during transfer");
    return expected;
}
bool Digits17(const std::wstring& s) { if (s.size() != 17) return false; for (wchar_t c : s) if (c < L'0' || c > L'9') return false; return true; }
std::vector<std::wstring> SubDirs(const std::wstring& dir) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { FindClose(h); Fail("Links/reparse points forbidden: " + U8(dir + L"\\" + d.cFileName)); }
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) out.push_back(d.cFileName);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}
bool Disjoint(const std::wstring& a, const std::wstring& b) { return !Same(a, b) && !Inside(a, b) && !Inside(b, a); }

}  // namespace savetree
