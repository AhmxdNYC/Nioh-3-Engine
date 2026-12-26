// early_lookup_body.h - the same checks for both pattern lookups (early_lookup_c.c: common/gamerva.h, early_lookup_cpp.cpp:
// shared/gamerva_impl.h). A fake game image whose code section is noise ("encrypted"), then half real, then real.
// With OLDER_ROW / OLDER_PATTERN / OLDER_OFFSET (a row that also has the pattern of an older game version) step 8 runs, too.
// The including file defines: STEP (every how many table rows one is taken), LOOKUP(rva), VERIFY(), SCANS(), RESET(base), COUNT, IS_CODE(i), PATTERN(i), OFFSET(i), RVA(i).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { kImg = 0x400000, kText = 0x1000, kTextLen = 0x3FE000 };
static uint8_t *g_img, *g_plain;
static uint32_t g_at[8];  // where the patterns were planted (rva of the entry)
static int g_idx[8];      // [0..5] planted, [6] and [7] missing on this build
static int g_bad;
#define OK(c, what) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static void Headers(void) {
    IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)g_img;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(g_img + 0x80);
    IMAGE_SECTION_HEADER* s;
    d->e_magic = IMAGE_DOS_SIGNATURE;
    d->e_lfanew = 0x80;
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->FileHeader.TimeDateStamp = 0x7F000000;  // no build anyone knows
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = kImg;
    s = IMAGE_FIRST_SECTION(nt);
    memcpy(s->Name, ".text", 5);
    s->VirtualAddress = kText;
    s->Misc.VirtualSize = kTextLen;
    s->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ | IMAGE_SCN_CNT_CODE;
}
static uint32_t g_rnd = 12345;
static uint32_t Rnd(void) { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return g_rnd; }
static void Encrypt(void) { for (uint32_t i = 0; i < kTextLen; ++i) g_img[kText + i] = (uint8_t)(Rnd() >> 11); }
static void Decrypt(uint32_t from, uint32_t to) { memcpy(g_img + kText + from, g_plain + from, to - from); }
static void Plant(uint32_t at, const char* pat) {
    uint32_t n = 0;
    for (const char* c = pat; *c;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        g_plain[at + n++] = *c == '?' ? 0x11 : (uint8_t)strtoul(c, 0, 16);
        while (*c && *c != ' ') ++c;
    }
}
#ifdef OLDER_ROW
// 8. an older version's pattern counts only when the row's own one is nowhere, and only if it is there exactly once
static void Older(void) {
    static const struct { int own, old, want; const char* what; } k[] = {  // how often each is planted; want 1 = the own place, 2 = the older one's, 0 = none
        {0, 1, 2, "the older pattern alone"}, {1, 1, 1, "the own pattern goes first"}, {1, 0, 1, "the own pattern alone"},
        {2, 1, 0, "the own one is not unique: no other is tried"}, {0, 2, 0, "the older one is not unique"}, {0, 0, 0, "neither"}};
    uint8_t* const clean = (uint8_t*)malloc(kTextLen);
    memcpy(clean, g_plain, kTextLen);
    for (int t = 0; t < 6; ++t)
        for (int verify = 0; verify < 2; ++verify) {  // asked for alone, and with all the others in one pass
            const uint32_t own = 0x200123, old = 0x280123;
            memcpy(g_plain, clean, kTextLen);
            for (int i = 0; i < k[t].own; ++i) Plant(own + (uint32_t)i * 0x1000, PATTERN(OLDER_ROW));
            for (int i = 0; i < k[t].old; ++i) Plant(old + (uint32_t)i * 0x1000, OLDER_PATTERN);
            Decrypt(0, kTextLen);
            RESET((uintptr_t)g_img);
            if (verify) VERIFY();
            OK(LOOKUP(RVA(OLDER_ROW)) == (k[t].want == 1 ? kText + own + OFFSET(OLDER_ROW) : k[t].want == 2 ? kText + old + OLDER_OFFSET : 0u), k[t].what);
            if (verify) OK(LOOKUP(RVA(g_idx[2])) == g_at[2], "the other rows are found as before");
        }
    memcpy(g_plain, clean, kTextLen);
    free(clean);
}
#endif
static int Body(const char* name) {
    int n = 0;
    LONG s0;
    ULONGLONG t0;
    g_img = (uint8_t*)VirtualAlloc(0, kImg, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_plain = (uint8_t*)malloc(kTextLen);
    if (!g_img || !g_plain) { puts("FAIL: memory"); return 1; }
    // code-like filler: many zeros, the rest spread out; no pattern of the table can be in it (value 0x05 between all bytes)
    for (uint32_t i = 0; i < kTextLen; ++i) g_plain[i] = (i & 1) ? 0x05 : (Rnd() & 0x300) ? 0x00 : (uint8_t)(Rnd() >> 9);
    for (int i = COUNT - 1; i >= 0 && n < 8; i -= STEP)
        if (IS_CODE(i) && strlen(PATTERN(i)) > 60) g_idx[n++] = i;
    if (n != 8) { puts("FAIL: table"); return 1; }
    for (int k = 0; k < 6; ++k) {  // 0..3 in the first half, 4 and 5 in the second
        const uint32_t at = 0x40000 + (uint32_t)k * 0x90000 + 0x123;
        Plant(at, PATTERN(g_idx[k]));
        g_at[k] = kText + at + OFFSET(g_idx[k]);
    }
    Headers();

    // 1. encrypted: not found, no scan is spent on it, however often it is asked
    Encrypt();
    RESET((uintptr_t)g_img);
    s0 = SCANS();
    for (int i = 0; i < 20000; ++i) OK(LOOKUP(RVA(g_idx[0])) == 0, "found something in encrypted code");
    OK(SCANS() == s0, "a scan was made while the code is encrypted");

    // 2. half decrypted: the first half is found; the second half misses once per state of the code
    Decrypt(0, kTextLen / 2);
    OK(LOOKUP(RVA(g_idx[0])) == g_at[0], "miss first, then found: entry 0");
    s0 = SCANS();
    for (int i = 0; i < 15; ++i) { OK(LOOKUP(RVA(g_idx[4])) == 0, "entry 4 is still encrypted"); Sleep(10); }
    OK(SCANS() == s0 + 1, "polling a miss on unchanged code must scan once");

    // 3. all decrypted: the miss of step 2 is looked for again
    Decrypt(kTextLen / 2, kTextLen);
    OK(LOOKUP(RVA(g_idx[4])) == g_at[4], "miss first, then found: entry 4");
    s0 = SCANS();
    for (int i = 0; i < 1000; ++i) OK(LOOKUP(RVA(g_idx[4])) == g_at[4], "a hit is remembered");
    OK(SCANS() == s0, "a remembered hit scans nothing");

    // 4. a real miss, no Verify: one scan, then cheap (a few microseconds each at first, next to nothing once the code is stable)
    OK(LOOKUP(RVA(g_idx[6])) == 0, "entry 6 is not in this build");
    s0 = SCANS();
    t0 = GetTickCount64();
    for (int i = 0; i < 1000; ++i) OK(LOOKUP(RVA(g_idx[6])) == 0, "entry 6");
    printf("%s: 1000 lookups of a fresh miss: %llu ms\n", name, GetTickCount64() - t0);
    Sleep(N3CS_STABLE_MS + 100);
    LOOKUP(RVA(g_idx[6]));
    t0 = GetTickCount64();
    for (int i = 0; i < 1000000; ++i) if (LOOKUP(RVA(g_idx[6]))) { OK(0, "entry 6"); break; }
    t0 = GetTickCount64() - t0;
    OK(SCANS() == s0, "a real miss is scanned for once");
    OK(t0 < 2000, "one million lookups of a real miss took too long");

    // 5. Verify resolves the rest and makes misses final, also when the code changes later (our own patches do that)
    VERIFY();
    OK(LOOKUP(RVA(g_idx[5])) == g_at[5], "Verify found entry 5");
    s0 = SCANS();
    OK(LOOKUP(RVA(g_idx[6])) == 0 && LOOKUP(RVA(g_idx[7])) == 0, "missing entries read 0");
    g_img[kText] ^= 0xFF;
    OK(LOOKUP(RVA(g_idx[7])) == 0 && SCANS() == s0, "after Verify a miss is final");

    // 6. an early miss, then Verify with no lookup in between
    Encrypt();
    RESET((uintptr_t)g_img);
    OK(LOOKUP(RVA(g_idx[1])) == 0, "encrypted again");
    Decrypt(0, kTextLen / 2);
    OK(LOOKUP(RVA(g_idx[5])) == 0, "half encrypted");
    Decrypt(0, kTextLen);
    VERIFY();
    OK(LOOKUP(RVA(g_idx[1])) == g_at[1] && LOOKUP(RVA(g_idx[5])) == g_at[5], "Verify looks again for an early miss");

    // 7. Verify called although the code is still encrypted (a wait that gave up): nothing is final yet
    Encrypt();
    RESET((uintptr_t)g_img);
    VERIFY();
    Decrypt(0, kTextLen);
    OK(LOOKUP(RVA(g_idx[2])) == g_at[2], "found after a Verify on encrypted code");

#ifdef OLDER_ROW
    Older();
#endif

    printf("%s: %s (1M lookups of a real miss: %llu ms)\n", name, g_bad ? "FAILED" : "ALL PASSED", t0);
    return g_bad != 0;
}
