// codes_abi.h - share codes, service "codes" v1. C and C++. No code that runs.
// The Menu tool (Mods\Tools\Menu) publishes it: something of a mod (a combo trial, a run of bosses, a look) as a short text to copy into a chat and paste again.
// The tool does the format (N3<two letters><version>-<how long><letters and digits>), the packing, the checksum, the cleaning of what a chat program did to it, the limits,
// the clipboard, and says what is wrong ("This is a Boss Rush code. Paste it under ..."). A mod adds its kind once and only describes its own data, in one function for both
// ways (N3CodeWalk). No service (tool missing or older): the mod shows no code rows and says so once in its log (common/codes_client.h).
// A PASTED CODE IS UNTRUSTED. The tool checks lengths and the checksum, nobody checks the meaning: the walk sets bad for a value it does not allow, and nothing in a
// code is a path, a command or an account. Reading changes nothing: show what it is, save it when the player says so.
// copy() puts a readable message on the clipboard: "Nioh 3 <name>", how to use it (<where>), then the code. When the FIRST value of a walk is a text, it is the name of the
// thing and is shown there too (plain signs, 40 at most); no mod has to do anything for it. Nothing else of the code is shown, and never who made it.
// Codes are out there: a walk or a prime that packs differently makes old codes unreadable. Then the kind's version goes up, and the walk still reads the old ones.
// Any thread; one call at a time (a second one waits a few ms).
#ifndef N3_CODES_ABI_H
#define N3_CODES_ABI_H
#include <stdint.h>
#include <wchar.h>
#include "n3svc.h"

#define N3_CODES_SVC "codes"
#define N3_CODES_VERSION 1
#define N3CODE_TEXT 3860      // room for the longest code with its end
#define N3CODE_PASTE 16384    // so many characters of a pasted text are looked at
#define N3CODE_MESSAGE 2000   // longer than this does not fit into one Discord message

typedef struct N3Coder {
    uint32_t size;
    int32_t reading;          // 0 = the values go into a code, 1 = they come out of it
    int32_t version;          // the version of this code (writing: the kind's)
    int32_t bad;              // set it for a value that is not allowed; the tool sets it too
    void* own;                // the tool's
    // Each returns the value (reading: the one that was in the code). field: a number of the mod's own per kind of value; a, b: what helps to guess it (values seen before)
    int32_t (*num)(struct N3Coder* c, uint32_t field, int32_t v, int32_t bits, uint32_t a, uint32_t b);      // 0 .. 2^bits - 1, bits 1 .. 16
    uint32_t (*word)(struct N3Coder* c, uint32_t field, uint32_t v, uint32_t like, uint32_t a);              // 16 bits; like: a value it may resemble. Uses field and field + 32
    uint32_t (*text)(struct N3Coder* c, char* s, int32_t cap);  // plain signs (0x20 - 0x7E), at most cap - 1 of them; returns a number for the text, to guess by
} N3Coder;
typedef int32_t (*N3CodeWalk)(N3Coder* c, void* data);  // 0 = not allowed (as bad). Reading: data starts as the mod made it

typedef struct N3CodeKind {   // copied by add(); the texts too
    uint32_t size;
    int32_t version;          // 1 .. 999, of the codes it writes
    const char* id;           // two capital letters: N3BR1-
    const char* name;         // "Boss Rush"
    const char* where;        // where to paste it: "Bosses > Boss Rush > Saved runs and codes"
    const char* prime;        // texts (each with its 0, an empty one ends them) read before every code, so that short ones stay short; NULL = none
    int32_t (*own)(const wchar_t* text);  // a kind with a format of its own (Enemy AI's world codes): 1 = this text is one. Else NULL
} N3CodeKind;

typedef struct N3CodesApi {
    N3SvcHeader hdr;          // N3_SVC_HDR(N3CodesApi, N3_CODES_VERSION)
    int32_t (*add)(const N3CodeKind* kind);  // the kind's number (> 0), 0 = refused. The same id again: replaces it
    int32_t (*write)(int32_t kind, N3CodeWalk walk, void* data, char* out, int32_t cap);                      // its length, 0 = too long, or a value is not allowed
    int32_t (*read)(int32_t kind, const wchar_t* text, N3CodeWalk walk, void* data, char* why, int32_t whyN); // 1 = data is filled. 0 = not: why is what to tell the player
    // the same with the clipboard; say = what to tell the player (after a paste only when it failed)
    int32_t (*copy)(int32_t kind, N3CodeWalk walk, void* data, char* say, int32_t sayN);                      // the code's length, 0 = nothing was copied
    int32_t (*paste)(int32_t kind, N3CodeWalk walk, void* data, char* say, int32_t sayN);
    // for a kind with a format of its own
    int32_t (*clip_get)(wchar_t* out, int32_t cap);  // 1 = there is text
    int32_t (*clip_put)(const char* text);           // ASCII. 1 = copied. A bare code that a kind's own() knows gets the same words
    int32_t (*explain)(int32_t kind, const wchar_t* text, char* why, int32_t whyN);  // why this text is no code of that kind; 1 = it is one of another kind
    // ---- append below, bump N3_CODES_VERSION ----
} N3CodesApi;
N3_SVC_ASSERT_HDR(N3CodesApi);

#endif
