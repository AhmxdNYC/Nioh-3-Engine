// ShaderFiles: see shaderfile.h (#165259).
#include "shaderfile.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace shaderfile {
namespace {

// ---- sha256 (self-contained: DllMain must not load bcrypt) ----------------------------------------------------
struct Sha {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t buf[64];
    size_t nb = 0;
    uint64_t bits = 0;
    static uint32_t R(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void Block(const uint8_t* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
            0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
            0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = hh + (R(e, 6) ^ R(e, 11) ^ R(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (R(a, 2) ^ R(a, 13) ^ R(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void Add(const uint8_t* p, size_t n) {
        bits += (uint64_t)n * 8;
        while (n--) {
            buf[nb++] = *p++;
            if (nb == 64) { Block(buf); nb = 0; }
        }
    }
    std::string Hex() {
        const uint64_t total = bits;
        const uint8_t one = 0x80, zero = 0;
        Add(&one, 1);
        while (nb != 56) Add(&zero, 1);
        uint8_t l[8];
        for (int i = 0; i < 8; ++i) l[i] = (uint8_t)(total >> (56 - 8 * i));
        Add(l, 8);
        char s[65];
        for (int i = 0; i < 8; ++i) sprintf_s(s + 8 * i, 9, "%08x", h[i]);
        return std::string(s, 64);
    }
};

std::string DataSha(const void* p, size_t n) {
    Sha s;
    s.Add((const uint8_t*)p, n);
    return s.Hex();
}

bool WriteAll(const std::wstring& path, const void* p, size_t n) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const uint8_t* b = (const uint8_t*)p;
    bool ok = true;
    while (n && ok) {
        const DWORD want = n > (1u << 20) ? (1u << 20) : (DWORD)n;
        DWORD put = 0;
        ok = WriteFile(f, b, want, &put, nullptr) && put == want;
        b += put;
        n -= put;
    }
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

// copy src -> tmp, check sha, rename over dst. Leaves dst untouched on any failure.
bool PlaceChecked(const std::wstring& tmp, const std::wstring& dst, const std::wstring& src, const void* data, size_t size,
                  const std::string& want) {
    DeleteFileW(tmp.c_str());
    const bool wrote = src.empty() ? WriteAll(tmp, data, size) : CopyFileW(src.c_str(), tmp.c_str(), FALSE) != 0;
    if (!wrote || FileSha(tmp) != want || !MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return FileSha(dst) == want;
}

bool NameOk(const char* n) {
    // 0x<hex>.file only: the table is read by Restore Vanilla too
    if (strncmp(n, "0x", 2) != 0) return false;
    const char* p = n + 2;
    size_t hex = 0;
    while (*p && *p != '.') {
        const char c = *p++;
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
        ++hex;
    }
    return hex && strcmp(p, ".file") == 0;
}

std::wstring W(const char* s) {
    std::wstring w;
    while (*s) w += (wchar_t)(unsigned char)*s++;
    return w;
}

Outcome Out(Act a, const char* fmt, const char* name, const std::string& extra = std::string()) {
    char b[400];
    _snprintf_s(b, sizeof b, _TRUNCATE, fmt, name, extra.c_str());
    return {a, b};
}

}  // namespace

std::string FileSha(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    Sha s;
    std::vector<uint8_t> b(1 << 16);
    DWORD got = 0;
    bool ok = true;
    for (;;) {
        if (!ReadFile(f, b.data(), (DWORD)b.size(), &got, nullptr)) { ok = false; break; }
        if (!got) break;
        s.Add(b.data(), got);
    }
    CloseHandle(f);
    return ok ? s.Hex() : std::string();
}

std::vector<Outcome> Apply(const std::wstring& gameDir, const Item* items, size_t n, bool on) {
    std::vector<Outcome> res;
    const std::wstring sd = gameDir + L"\\Nioh3Mod_shader_dx12";
    const std::wstring orig = sd + L"\\original";
    if (on) {
        // the table first: Restore Vanilla must know every file before one is swapped
        std::string t = "# Nioh3EngineFix ShaderFiles: name, sha256 of the game's file, sha256 of the mod's file. Restore Vanilla Game reads it.\r\n";
        for (size_t i = 0; i < n; ++i)
            if (NameOk(items[i].name)) t += std::string(items[i].name) + " " + items[i].base + " " + items[i].ours + "\r\n";
        CreateDirectoryW(sd.c_str(), nullptr);
        CreateDirectoryW(orig.c_str(), nullptr);
        const std::wstring tf = sd + L"\\shaders.txt";
        bool same = false;
        if (HANDLE f = CreateFileW(tf.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); f != INVALID_HANDLE_VALUE) {
            std::string cur(t.size() + 1, '\0');
            DWORD got = 0;
            same = ReadFile(f, &cur[0], (DWORD)cur.size(), &got, nullptr) && got == t.size() && cur.compare(0, got, t) == 0;
            CloseHandle(f);
        }
        if (!same && (!WriteAll(tf + L".tmp", t.data(), t.size()) ||
                      !MoveFileExW((tf + L".tmp").c_str(), tf.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))) {
            DeleteFileW((tf + L".tmp").c_str());
            res.push_back({Act::Failed, "ShaderFiles: could not write Nioh3Mod_shader_dx12\\shaders.txt - no shader file changed"});
            return res;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const Item& it = items[i];
        if (!NameOk(it.name)) { res.push_back(Out(Act::Failed, "ShaderFiles: %s refused (bad name)%s", it.name)); continue; }
        const std::wstring game = gameDir + L"\\shader_dx12\\" + W(it.name);
        const std::wstring bak = orig + L"\\" + W(it.name);
        const std::string now = FileSha(game);
        if (now.empty()) { res.push_back(Out(Act::Missing, "ShaderFiles: shader_dx12\\%s missing or unreadable - nothing changed%s", it.name)); continue; }
        if (on) {
            if (now == it.ours) { res.push_back(Out(Act::AlreadyOurs, "ShaderFiles: shader_dx12\\%s is the mod's file (%.8s)", it.name, it.ours)); continue; }
            if (now != it.base) {
                res.push_back(Out(Act::LeftUnknown, "ShaderFiles: shader_dx12\\%s left as it is: sha256 %s is not the game version this rewrite is for", it.name, now.substr(0, 8)));
                continue;
            }
            if (DataSha(it.data, it.size) != it.ours) { res.push_back(Out(Act::Failed, "ShaderFiles: %s embedded copy damaged - nothing changed%s", it.name)); continue; }
            if (FileSha(bak) != it.base && !PlaceChecked(bak + L".tmp", bak, game, nullptr, 0, it.base)) {
                res.push_back(Out(Act::Failed, "ShaderFiles: could not keep the original of %s - nothing changed%s", it.name));
                continue;
            }
            if (!PlaceChecked(game + L".nioh3-swap", game, std::wstring(), it.data, it.size, it.ours)) {
                // the rename either happened whole or not at all; report what is there now
                res.push_back(Out(Act::Failed, "ShaderFiles: could not swap shader_dx12\\%s (now %s)", it.name, FileSha(game).substr(0, 8)));
                continue;
            }
            res.push_back(Out(Act::Swapped, "ShaderFiles: shader_dx12\\%s swapped to the mod's file (%.8s), original kept", it.name, it.ours));
        } else {
            if (now == it.base) { DeleteFileW(bak.c_str()); res.push_back(Out(Act::AlreadyGame, "ShaderFiles off: shader_dx12\\%s is the game's file%s", it.name)); continue; }
            if (now != it.ours) { res.push_back(Out(Act::LeftUnknown, "ShaderFiles off: shader_dx12\\%s left as it is (sha256 %s, not the mod's file)", it.name, now.substr(0, 8))); continue; }
            if (FileSha(bak) != it.base) { res.push_back(Out(Act::Failed, "ShaderFiles off: no good original of %s - use Steam Verify integrity%s", it.name)); continue; }
            if (!PlaceChecked(game + L".nioh3-restore", game, bak, nullptr, 0, it.base)) {
                res.push_back(Out(Act::Failed, "ShaderFiles off: could not put shader_dx12\\%s back%s", it.name));
                continue;
            }
            DeleteFileW(bak.c_str());
            res.push_back(Out(Act::Restored, "ShaderFiles off: put the game's shader_dx12\\%s back%s", it.name));
        }
    }
    return res;
}

// ---- the shipped table ------------------------------------------------------------------------------------------
// mpc27 (#163558, regression #165155, merged 5000f10e): MeshletPreculling record 27 meshlet index via WaveReadLaneFirst.
// Main PC GPU busy 8.53 -> 8.31 ms/frame, Ally MPC#27 0.71 -> 0.33 ms, same picture. Built by
// gpu-shaders\meshcull\mpc27\build_mpc27.py; table gpu-shaders\meshcull\mpc27\mpc27_manifest.tsv.
// GHDM (#124558): fast Hi-Z shadow depth reduction, universal DXIL, 100% same picture (+2.6% move RX 9070 MAX,
// +6.4..8.7% Ally MAX, +0.5% Ally USER). Built by gpu-shaders\build_ghdm.py.
#define SHADERFILE_RES_MPC27 1650
#define SHADERFILE_RES_GHDM  1651
static const struct { const char* name; const char* base; const char* ours; int res; } kShipped[] = {
    {"0x29ee0902.file", "42f045c370e99b80626c64e9d8084a4a855bb3baad3b04b8f634114d34b97b16",
     "d68bc39fde19dffda32a1301645eb0165486c3d02905de6d16d29a2f9b6b4267", SHADERFILE_RES_MPC27},
    {"0x0104840c.file", "32151bd9d09f21dd995fa1ccfd23b8fd0bd7d5e02463740641b013db2675bb87",
     "129f03a0971e0a073b346224588e2ec0dbc41a4240e1a42efd285693e5742ce9", SHADERFILE_RES_GHDM},
};

size_t ShippedItems(void* module, Item* out, size_t cap) {
    size_t k = 0;
    for (const auto& s : kShipped) {
        if (k >= cap) break;
        HRSRC r = FindResourceW((HMODULE)module, MAKEINTRESOURCEW(s.res), MAKEINTRESOURCEW(10) /* RT_RCDATA */);
        HGLOBAL g = r ? LoadResource((HMODULE)module, r) : nullptr;
        const void* p = g ? LockResource(g) : nullptr;
        out[k++] = {s.name, s.base, s.ours, p, p ? (size_t)SizeofResource((HMODULE)module, r) : 0};
    }
    return k;
}

static std::vector<Outcome> s_results;

void RunAtStartup(void* module) {
    wchar_t exe[MAX_PATH * 2] = {}, self[MAX_PATH * 2] = {};
    // The ini stays beside the caller (EngineFix). The embedded shader bytes stay in this module.
    HMODULE resMod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(static_cast<void*>(&RunAtStartup)), &resMod);
    if (!resMod) resMod = (HMODULE)module;
    const DWORD l = GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
    const DWORD m = GetModuleFileNameW((HMODULE)module, self, (DWORD)(sizeof(self) / sizeof(self[0])));
    if (!l || l >= sizeof(exe) / sizeof(exe[0]) || !m || m >= sizeof(self) / sizeof(self[0])) {
        s_results.push_back({Act::Failed, "ShaderFiles: path unknown - nothing changed"});
        return;
    }
    std::wstring dir(exe, l);
    dir.resize(dir.find_last_of(L"\\/"));
    std::wstring ini(self, m);
    const size_t dot = ini.find_last_of(L'.');
    ini = (dot == std::wstring::npos ? ini : ini.substr(0, dot)) + L".ini";
    // [General] Enabled = 0 turns the whole mod off: the game's own files go back too
    const bool on = GetPrivateProfileIntW(L"General", L"Enabled", 1, ini.c_str()) != 0 &&
                    GetPrivateProfileIntW(L"Shaders", L"FileSwap", 1, ini.c_str()) != 0;
    Item items[sizeof(kShipped) / sizeof(kShipped[0])];
    const size_t n = ShippedItems(resMod, items, sizeof(items) / sizeof(items[0]));
    s_results = Apply(dir, items, n, on);
    // order proof (pc #165285): the swap's own time after process start. DllMain runs before Nioh3.exe's own code, so before
    // the game opens shader_dx12. The worker logs this line later; the time here is when the swap ran.
    FILETIME c{}, x{}, k{}, u{}, now{};
    GetSystemTimeAsFileTime(&now);
    long long ms = -1;
    if (GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u)) {
        const auto q = [](const FILETIME& f) { return ((long long)f.dwHighDateTime << 32) | f.dwLowDateTime; };
        ms = (q(now) - q(c)) / 10000;
    }
    char b[200];
    _snprintf_s(b, sizeof(b), _TRUNCATE, "ShaderFiles: ran in DllMain at +%lld ms after process start, before the game runs (FileSwap %s)",
                ms, on ? "on" : "off");
    s_results.push_back({Act::Info, b});
}

const std::vector<Outcome>& Results() { return s_results; }

}  // namespace shaderfile
