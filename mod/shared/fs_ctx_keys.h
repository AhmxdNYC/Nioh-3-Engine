// fs_ctx_keys.h - FpsShaders' ShaderHot live switches (Core v4 ctx_set / ctx_get, n3engine/src/core_api.h). 2.0.28 (audit #1):
// Nioh3FpsShaders.dll owns ShaderHot (its own ini, its twins through the Pso tool); EngineFix's LiveCtl transport ("Hot.<set> = 0/1"
// in the control file) only writes these keys. Data only, no exports: without FpsShaders a key is absent and LiveCtl says
// "no hot set" (user rules 3 / 13).
//   fs.hot.<set>   1 = the set is ON, 0 = OFF. FpsShaders writes each set's starting state when it indexes the sets and polls
//                  the key (100 ms) afterwards; absent = no such set.
// <set> is the set's sub-folder name, lower case, with every character Core does not accept in a key ('\0'..' ', 0x7F and up)
// as '_', cut to 31 characters (the key stays within Core's 47). Pure: no Windows calls (shared/tests/fs_ctx_test.c). C and C++.
#ifndef N3_FS_CTX_KEYS_H
#define N3_FS_CTX_KEYS_H
#include <stddef.h>
#include <stdint.h>

// 1 = [ShaderSwap] is swapping PSO bytecode this session (set at FpsShaders' start, before EngineFix loads; absent / 0 = not).
// EngineFix keeps its pipeline library off then (perf/psocfg.h PlConflict).
#define N3CTX_FS_SWAP "fs.swap"
#define N3CTX_FS_HOT_PREFIX "fs.hot."
#define N3CTX_FS_HOT_ABSENT (-1)  // the ctx_get default a reader passes: no such set
#define N3FS_HOT_NAME_MAX 31

// The set name as FpsShaders files it (lower case, odd characters '_', at most 31). Returns its length (0 = empty / NULL).
static inline int N3FsHotName(const char* in, char out[N3FS_HOT_NAME_MAX + 1]) {
    int k = 0;
    if (in)
        for (; in[k] && k < N3FS_HOT_NAME_MAX; ++k) {
            const unsigned char c = (unsigned char)in[k];
            out[k] = (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : (c <= ' ' || c >= 0x7F) ? '_' : c);
        }
    out[k] = 0;
    return k;
}

// "fs.hot.<name>" (name through N3FsHotName). Returns 0 for an empty name (no key).
static inline int N3FsHotKey(const char* set, char out[48]) {
    static const char p[] = N3CTX_FS_HOT_PREFIX;
    char nm[N3FS_HOT_NAME_MAX + 1];
    const int n = N3FsHotName(set, nm);
    if (!n) {
        out[0] = 0;
        return 0;
    }
    size_t o = 0;
    for (; p[o]; ++o) out[o] = p[o];
    for (int i = 0; i <= n; ++i) out[o + (size_t)i] = nm[i];
    return 1;
}
#endif
