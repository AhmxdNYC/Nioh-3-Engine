// n3svc.h - the common part of every tool service ABI (tools plan 3.2 / 4.1, spec: tools/README-tools.md). C and C++.
// A tool publishes a const table through Core v4 (n3engine/src/core_api.h svc_publish); a user binds it with svc_get and
// falls back when it is absent. Every table begins with N3SvcHeader. Fields are only ever appended; a new field bumps version.
// A breaking change takes a new service name ("summon.2"). Field order and types are locked in tools/abi_lock.json
// (tools/abi_lock.py; test: tools/fastrel/tests/test_abi_lock.py).
// No code that runs at load; nothing here hooks anything.
#ifndef N3_SVC_H
#define N3_SVC_H
#include <stddef.h>
#include <stdint.h>

typedef struct N3SvcHeader {
    uint32_t size;     // sizeof(the provider's table) when it was built
    uint32_t version;  // the provider's <TOOL>_VERSION
} N3SvcHeader;

// 1 when table t (a pointer to struct T, first member `N3SvcHeader hdr`) is long enough to carry `field`. Check this before
// calling any field that is newer than version 1 of the table: an older provider has a shorter table.
#define N3_SVC_HAS(t, T, field) ((t) && (t)->hdr.size >= (uint32_t)(offsetof(T, field) + sizeof(((T*)0)->field)))

// The standard header initialiser for a provider's static table.
#define N3_SVC_HDR(T, version) {(uint32_t)sizeof(T), (uint32_t)(version)}

// Static checks that a table starts with its header (use once per ABI header, after the struct).
#ifdef __cplusplus
#define N3_SVC_ASSERT_HDR(T) static_assert(offsetof(T, hdr) == 0, #T " must begin with N3SvcHeader hdr")
#else
#define N3_SVC_ASSERT_HDR(T) _Static_assert(offsetof(T, hdr) == 0, #T " must begin with N3SvcHeader hdr")
#endif

// Typed bind with fallback (needs n3engine/src/core_api.h included first; core = the v4 Core table or NULL).
// Returns the table or NULL (absent, older than min_version, or a table shorter than its header). NULL is normal.
#ifdef NIOH3_CORE_HAS_V4
static inline const void* N3SvcGet(const Nioh3CoreApi* core, const char* name, uint32_t min_version) {
    uint32_t sz = 0;
    const void* t;
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_get || !name) return NULL;
    t = core->svc_get(name, min_version, &sz);
    if (!t || sz < sizeof(N3SvcHeader) || ((const N3SvcHeader*)t)->size != sz) return NULL;
    return t;
}
#endif

#endif
