// fs_swap_calc.h - the pure rules of ShaderSwap / ShaderHot (fs_swap.cpp, fs_hot.cpp). No Windows calls: tests/fs_swap_calc_test.cpp.
#pragma once
#include <cstddef>
#include <cwchar>
#include "../common/pso_key_calc.h"

namespace fscalc {

inline wchar_t Lower(wchar_t c) { return c >= L'A' && c <= L'Z' ? (wchar_t)(c - L'A' + L'a') : c; }
inline bool SameNoCase(const wchar_t* a, const wchar_t* b) {
    for (; *a && *b; ++a, ++b)
        if (Lower(*a) != Lower(*b)) return false;
    return *a == *b;
}

// "<key>.dxbc|.dxil|.cso|.bin" -> key (32 hex = a digest, f + 16 hex = FNV). hot: also "on_<key>.ext" (pol 1) and "off_<key>.ext"
// (pol 0); a plain name is an on_ file. false = not a shader file name.
inline bool FileKey(const wchar_t* name, bool hot, psokey::Key& k, int& pol) {
    pol = 1;
    const wchar_t* dot = std::wcsrchr(name, L'.');
    if (!dot || !(SameNoCase(dot, L".dxbc") || SameNoCase(dot, L".dxil") || SameNoCase(dot, L".cso") || SameNoCase(dot, L".bin")))
        return false;
    if (hot && Lower(name[0]) == L'o') {
        if (Lower(name[1]) == L'n' && name[2] == L'_') name += 3;
        else if (Lower(name[1]) == L'f' && Lower(name[2]) == L'f' && name[3] == L'_') name += 4, pol = 0;
    }
    return name < dot && psokey::ParseKeyName(name, (size_t)(dot - name), k);
}

// A set starts in the state of the installed files (ON when it only has off_ files): binding is unchanged until it is switched.
inline int HotStart(int onFiles, int offFiles) { return offFiles && !onFiles ? 1 : 0; }

// All stages of a PSO must end up as one container kind (DXBC and DXIL cannot be mixed).
struct Kinds {
    int dxbc = 0, dxil = 0;
    void Add(bool isDxil) { ++(isDxil ? dxil : dxbc); }
    bool Mixed() const { return dxbc && dxil; }
};

// One twin per PSO: the first hot file found decides the set and the state it is bound in; a file of another set (or the other
// state) in the same PSO is left stock.
struct TwinPick {
    int set = -1, pol = 1, conflicts = 0;
    bool Take(int s, int p) {
        if (set < 0) {
            set = s;
            pol = p;
            return true;
        }
        if (s == set && p == pol) return true;
        ++conflicts;
        return false;
    }
};

}  // namespace fscalc
