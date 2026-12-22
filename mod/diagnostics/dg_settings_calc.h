// dg_settings_calc.h - one key of a settings section text "Key=Value\0...\0\0" (pure, tests/dg_settings_calc_test.cpp).
#pragma once
#include <cwchar>

namespace dgset {

// The value of key as written (leading blanks skipped), nullptr = the section does not hold it. Names compare without case.
inline const wchar_t* Find(const wchar_t* text, const wchar_t* key) {
    const auto blank = [](wchar_t c) { return c == L' ' || c == L'\t'; };
    const size_t n = wcslen(key);
    for (const wchar_t* p = text; p && *p; p += wcslen(p) + 1) {
        const wchar_t* k = p;
        while (blank(*k)) ++k;
        if (_wcsnicmp(k, key, n)) continue;
        for (k += n; blank(*k);) ++k;
        if (*k != L'=') continue;
        for (++k; blank(*k);) ++k;
        return k;
    }
    return nullptr;
}

}  // namespace dgset
