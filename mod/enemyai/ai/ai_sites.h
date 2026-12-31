// ai_sites.h - where the AI overhaul's struct offsets come from. The game moves fields between versions, so no offset is written down
// here: each one is read out of game instructions that use it, found by byte pattern. Two instructions must
// name the same offset; one that is missing or disagrees leaves the offset 0 = every feature that needs it stays off (AiSitesOk, one log line).
// Addresses (functions, globals) are the usual Grva / GrFn entries of rvas.json. tests/ai_sites_test.py checks both against a game image.
#pragma once
#include <stdint.h>
#include <string.h>

enum { AO_ENEMYFLAG, AO_ROLE, AO_TIMER, AO_WANT, AO_WANT2, AO_CURSE, AO_SUPPRESS, AO_COUNTER, AO_DEMON, AO_CARNAGE, AO_BEHAV, AO_BSTEP, AO_AIM, AO_N };
typedef struct { uint8_t what, at; const char* pat; } AiSite;   // at = byte index of the 32-bit offset inside the match
static const char* const kAiOffName[AO_N] = {"character: enemy flag", "brain: attack role", "brain: attack countdown", "brain: wants to attack", "brain: want cancelled",
    "status: curse block", "status: effect suppress bits", "status: nullify counter", "game: Demon scroll", "game: Battlefield of Carnage", "brain: behaviour", "brain: step of the behaviour", "brain: archer's pause"};
static const AiSite kAiSite[] = {
    {AO_ENEMYFLAG, 7, "E8 ?? ?? ?? ?? 83 B8 ?? ?? ?? ?? FF 75 ?? E8 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 75 ?? 48 8B 4F 08"},
    {AO_ENEMYFLAG, 11, "83 3F 00 0F 85 ?? ?? ?? ?? 83 BD ?? ?? ?? ?? FF 0F 85 ?? ?? ?? ?? C7 07 A7"},
    {AO_ROLE, 2, "8B 87 ?? ?? ?? ?? FF C8 83 F8 01 77 ?? C6 87 ?? ?? ?? ?? 01 E9 ?? ?? ?? ?? 38 9F"},             // attack countdown 2757A8: role 1 or 2 attacks at once
    {AO_ROLE, 11, "E9 ?? ?? ?? ?? 41 8B 06 41 39 81 ?? ?? ?? ?? E9 ?? ?? ?? ?? 41 8B 4E 04 E8 ?? ?? ?? ?? 41 8B 16 44 8B C0"},     // a condition of the behaviour trees (3.1.1 rewrote the function used here before)
    {AO_TIMER, 2, "8B 81 ?? ?? ?? ?? 33 DB 48 8B F9 F3 0F 2C F1 85 C0 7F ?? C6 81 ?? ?? ?? ?? 01"},                 // attack countdown 2757A8
    {AO_TIMER, 8, "8B 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? 48 83 C4 28 C3 CC 48 8B 41 10 48 85 C0 74"},              // CancelCharacterWantToAttack 914424 puts the countdown back
    {AO_WANT, 15, "E9 ?? ?? ?? ?? 3B 81 ?? ?? ?? ?? 75 ?? C6 81 ?? ?? ?? ?? 01 8B 99 ?? ?? ?? ?? 8B 91 ?? ?? ?? ?? E9 ?? ?? ?? ?? BA 02 00 00 00"},
    {AO_WANT, 9, "FF C8 83 F8 01 77 ?? C6 87 ?? ?? ?? ?? 01 E9 ?? ?? ?? ?? 38 9F"},                             // the other branch of the countdown: role 1 or 2
    {AO_WANT2, 2, "C6 81 ?? ?? ?? ?? 01 8B 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? 48 83 C4 28 C3 CC 48 8B 41 10"},       // CancelCharacterWantToAttack 914424
    {AO_WANT2, 7, "48 8B 74 24 38 C6 87 ?? ?? ?? ?? 01 48 83 C4 20 5F C3 CC CC 81"},
    {AO_CURSE, 13, "44 38 78 19 0F 84 ?? ?? ?? ?? 4C 8D 8F ?? ?? ?? ?? BA 0F 00 00 00 49 8B C9"},                   // kind 0xF
    {AO_CURSE, 8, "B9 00 00 80 3F 49 89 85 ?? ?? ?? ?? 41 89 8D ?? ?? ?? ?? 49 8D 9D ?? ?? ?? ?? 41 89 8D ?? ?? ?? ??"},
    {AO_SUPPRESS, 9, "0F 85 ?? ?? ?? ?? 48 8D 8F ?? ?? ?? ?? E8 ?? ?? ?? ?? 44 8A F0 84 D2 0F 85 ?? ?? ?? ?? 48 8B 55 CF"},
    {AO_SUPPRESS, 2, "84 91 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 48 8B C8 EB ?? 48 8B C8 48 85 C0 74 ?? 38 98 ?? ?? ?? ??"},
    {AO_COUNTER, 12, "03 83 ?? ?? ?? ?? 41 89 46 74 8B 83 ?? ?? ?? ?? 41 89 46 78 8B 83"},
    {AO_COUNTER, 13, "48 85 C0 0F 85 ?? ?? ?? ?? 8B 02 89 81 ?? ?? ?? ?? 8B 42 04 89 81 ?? ?? ?? ?? 8B 42 08"},
    {AO_DEMON, 12, "48 8B 05 ?? ?? ?? ?? 48 8B 08 80 B9 ?? ?? ?? ?? 00 75 ?? E8 ?? ?? ?? ?? 84 C0 75 ?? E8 ?? ?? ?? ?? 84 C0"},
    {AO_DEMON, 6, "02 48 8B 00 80 B8 ?? ?? ?? ?? 00 74 ?? 48 8B 40 48 48 8B CF 8A 90"},
    {AO_CARNAGE, 22, "0F 85 ?? ?? ?? ?? 41 38 B5 ?? ?? ?? ?? 0F 85 ?? ?? ?? ?? 41 38 B5 ?? ?? ?? ?? 0F 85 ?? ?? ?? ?? 8B D1 45 33 C0"},
    {AO_CARNAGE, 19, "E8 ?? ?? ?? ?? 48 8B 0E E8 ?? ?? ?? ?? 48 8B 0E 44 38 A1 ?? ?? ?? ?? 74 ?? E8 ?? ?? ?? ?? 48 8B 0E E8 ?? ?? ?? ??"},
    {AO_BEHAV, 8, "41 BF 01 00 00 00 8B 89 ?? ?? ?? ?? 83 E9 6F"},                                                 // the bow behaviour 17F07C
    {AO_BEHAV, 2, "8B 8F ?? ?? ?? ?? 41 B8 90 00 00 00 8B 97 ?? ?? ?? ?? 3B CA 41 0F 95 C6"},
    {AO_BSTEP, 2, "C7 83 ?? ?? ?? ?? 02 00 00 00 83 BB ?? ?? ?? ?? 3C 0F 8C"},                                     // 17F07C: the bow is up
    {AO_BSTEP, 2, "83 BE ?? ?? ?? ?? 02 BB 03 00 00 00 77 30"},
    {AO_AIM, 2, "8B 83 ?? ?? ?? ?? 83 F8 3C 0F 8F"},                                                               // 17F07C has all uses of it: the one way to shoot ...
    {AO_AIM, 2, "83 BB ?? ?? ?? ?? 05 0F 8E"},                                                                     // ... and the other
};
#define AI_NSITE ((int)(sizeof kAiSite / sizeof kAiSite[0]))
static uint32_t g_ao[AO_N];
#define OFF_ENEMYFLAG g_ao[AO_ENEMYFLAG]   // chr: -1 = a regular enemy
#define OFF_ROLE g_ao[AO_ROLE]             // 1 = nearest, 2 = next, 3 = the rest
#define OFF_TIMER g_ao[AO_TIMER]
#define OFF_WANT g_ao[AO_WANT]
#define OFF_WANT2 g_ao[AO_WANT2]
#define OFF_CURSE g_ao[AO_CURSE]
#define OFF_SUPPRESS g_ao[AO_SUPPRESS]
#define OFF_COUNTER g_ao[AO_COUNTER]
#define OFF_DEMON g_ao[AO_DEMON]
#define OFF_CARNAGE g_ao[AO_CARNAGE]
#define OFF_BEHAV g_ao[AO_BEHAV]           // 6F / 70 = shoots
#define OFF_BSTEP g_ao[AO_BSTEP]
#define OFF_AIM g_ao[AO_AIM]

// vals[i] = what site i reads, 0 = not found exactly once. Fills out[AO_N]: both sites of an offset agree, else 0. Returns how many are known.
static int AiOffsets(const uint32_t* vals, uint32_t* out) {
    uint32_t v[AO_N] = {0}; int bad[AO_N] = {0}, n = 0;
    for (int i = 0; i < AI_NSITE; ++i) {
        const int w = kAiSite[i].what; const uint32_t x = vals[i];
        if (!x || x >= 0x100000u || (v[w] && v[w] != x)) bad[w] = 1; else v[w] = x;
    }
    for (int w = 0; w < AO_N; ++w) { out[w] = bad[w] ? 0 : v[w]; n += out[w] != 0; }
    return n;
}

#ifndef RX_PURE_ONLY
// ---- the search: every pattern in one pass over the game's code (common/gamerva.h does the matching) ----
typedef struct { const char* p; int hits; const uint8_t* at; } AiPat;   // hits stops at 2
static void AiFind(AiPat* P, int np) {
    enum { MAXP = 48 };
    GrPat* g = np > 0 && np <= MAXP ? (GrPat*)calloc((size_t)np, sizeof(GrPat)) : 0; int32_t* head = (int32_t*)malloc(65536 * sizeof(int32_t));
    int32_t next[MAXP]; uint16_t ao[MAXP]; int hits[MAXP] = {0}; const uint8_t* first[MAXP] = {0}; int ok = g && head;
    for (int i = 0; ok && i < 65536; ++i) head[i] = -1;
    for (int i = 0; ok && i < np; ++i) {
        size_t a = 0, len = 0; P[i].hits = 0; P[i].at = 0;
        if (!GrParse(P[i].p, &g[i])) { ok = 0; break; }
        GrAnchor(&g[i], &a, &len);   // the longest run without a wildcard; its last two bytes are the bucket (rarer than an opcode's first two)
        if (len < 2) { ok = 0; break; }
        a += len - 2; ao[i] = (uint16_t)a;
        const uint16_t key = (uint16_t)(g[i].b[a] | g[i].b[a + 1] << 8); next[i] = head[key]; head[key] = i;
    }
    for (int s = 0; ok && s < g_gr_nexec; ++s) ok = GrScanSectionBatch(g_gr_exec[s].p, g_gr_exec[s].p + g_gr_exec[s].n, head, next, g, ao, hits, first);
    for (int i = 0; ok && i < np; ++i) { P[i].hits = hits[i]; P[i].at = hits[i] == 1 ? first[i] : 0; }
    free(g); free(head);
}
static uint64_t AiRel(const uint8_t* e8) { return (uint64_t)(e8 + 5) + (int64_t)*(const int32_t*)(e8 + 1); }   // target of a call / jmp rel32
static int AiSitesOk(const char* feature, const int* need, int n) {   // 1 = every offset is known; else one log line and a Report line
    for (int i = 0; i < n; ++i) if (!g_ao[need[i]]) {
        Log("%s off: \"%s\" not found on this game version", feature, kAiOffName[need[i]]); PSkip_Off("EnemyAI", feature, NULL); return 0; }
    return 1;
}
#define AI_NEED(feature, ...) AiSitesOk(feature, (const int[]){__VA_ARGS__}, (int)(sizeof((const int[]){__VA_ARGS__}) / sizeof(int)))
static void AiSitesFind(void) {   // once, when the game code is decrypted
    AiPat P[AI_NSITE]; uint32_t v[AI_NSITE] = {0}; const DWORD t0 = GetTickCount(); char m[400]; int o = 0;
    for (int i = 0; i < AI_NSITE; ++i) P[i].p = kAiSite[i].pat;
    AiFind(P, AI_NSITE);
    for (int i = 0; i < AI_NSITE; ++i) if (P[i].hits == 1) memcpy(&v[i], P[i].at + kAiSite[i].at, 4);
    const int n = AiOffsets(v, g_ao);
    for (int w = 0; w < AO_N && o < (int)sizeof m; ++w) o += snprintf(m + o, sizeof m - (size_t)o, "%s%s +%X", w ? ", " : "", kAiOffName[w], g_ao[w]);
    Log("AI offsets: %d of %d read from the game code (%lu ms): %s", n, AO_N, GetTickCount() - t0, m);
}
#endif
