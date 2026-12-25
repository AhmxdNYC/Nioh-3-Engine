// n3logtag.h - "[mod][level][area] " tags for every mod log line (C and C++, header only, no allocation, no locks).
// Line format (tools/triage/schema.md): "[HH:MM:SS.mmm] [mod][level][area] TAG: message"
//   mod   = lower-case short name, "Nioh3" dropped (training, enginefix, bossrematch, jumpscare, loader, core ...)
//   level = err | warn | info | dbg
//   area  = stream | fps | load | crash | meters | rush | training | outfit | menu | update | core
// The ids and the default rules mirror launcher/shrine/linux/area_rules.py (AREA_IDS, LEVEL_IDS, OTHER_MOD_AREA, TAG_RULES) and
// report_index.keyword_level, so a tagged line gets the same area/level the report parser gives the same untagged text.
//
// A call site can pin its tags in the format string (compile-time string pasting, zero runtime cost):
//   Log(N3L_AREA("stream") "FileLinger: ...", ...);        area only, level from the keywords
//   Log(N3L_TAG("crash", "err") "CRASHREPORT: ...", ...);  area and level
//   Log(N3L_LEVEL("warn") "...", ...);                     level only, area from the rules
// The marker is "\x1f<area>[/<level>]\x1f" at the start of the message; n3lt_prefix strips it from the line.
// Cost: one pass over the formatted message words with a first-letter switch (well under a microsecond per line).
#ifndef N3LOGTAG_H
#define N3LOGTAG_H
#include <stdio.h>
#include <string.h>

#define N3L_MARK '\x1f'
#define N3L_AREA(a) "\x1f" a "\x1f"
#define N3L_TAG(a, lvl) "\x1f" a "/" lvl "\x1f"
#define N3L_LEVEL(lvl) "\x1f/" lvl "\x1f"

enum { N3L_ERR = 0, N3L_WARN = 1, N3L_INFO = 2, N3L_DBG = 3, N3L_KEYWORD = -1 };  // N3L_KEYWORD: level from the words

static const char* const n3lt_areas[] = {"stream", "fps", "load", "crash", "meters", "rush", "training", "outfit", "menu", "update", "core"};
static const char* const n3lt_levels[] = {"err", "warn", "info", "dbg"};
#define N3LT_NAREAS ((int)(sizeof n3lt_areas / sizeof n3lt_areas[0]))

static inline int n3lt_lc(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }
static inline int n3lt_w(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
// a == the n bytes at s (case-sensitive / insensitive)
static inline int n3lt_eq(const char* s, int n, const char* a) { return (int)strlen(a) == n && !memcmp(s, a, (size_t)n); }
static inline int n3lt_eqi(const char* s, int n, const char* a) {
    int i = 0;
    for (; i < n && a[i]; ++i) if (n3lt_lc((unsigned char)s[i]) != a[i]) return 0;
    return i == n && !a[i];
}
static inline int n3lt_area_id(const char* s, int n) {
    for (int i = 0; i < N3LT_NAREAS; ++i) if (n3lt_eq(s, n, n3lt_areas[i])) return i;
    return -1;
}
static inline int n3lt_level_id(const char* s, int n) {
    for (int i = 0; i < 4; ++i) if (n3lt_eq(s, n, n3lt_levels[i])) return i;
    return -1;
}

// "Nioh3Jumpscare" / "Jumpscare" / "StyleMeter" -> "jumpscare" / "stylemeter" (area_rules norm_mod). out >= 2 bytes.
static inline void n3lt_mod_name(const char* name, char* out, int cap) {
    int o = 0;
    if (!name) name = "";
    if (strlen(name) > 5 && n3lt_eqi(name, 5, "nioh3")) name += 5;
    for (; *name && o < cap - 1; ++name)
        if (n3lt_w((unsigned char)*name)) out[o++] = (char)n3lt_lc((unsigned char)*name);
    out[o] = 0;
    if (!o) snprintf(out, (size_t)cap, "unknown");
}

// A module's default area is ReportArea= in its own manifest.ini (n3manifest.h); text = that file, n bytes. Returns the area index, or -1
// when the text has none or one that is no log area. Same reading as n3m::Parse: [Mod] block only, any case, the last one counts.
static inline int n3lt_manifest_area(const char* text, int n) {
    static const char key[] = "reportarea";
    int i = 0, in_mod = 0, area = -1;
    if (!text) return -1;
    if (n >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) i = 3;
    while (i < n) {
        int a = i, e, k;
        while (i < n && text[i] != '\n') ++i;
        e = i++;
        while (a < e && (unsigned char)text[a] <= ' ') ++a;
        while (e > a && (unsigned char)text[e - 1] <= ' ') --e;
        if (a < e && text[a] == '[') { in_mod = n3lt_eqi(text + a, e - a, "[mod]"); continue; }
        k = (int)sizeof key - 1;
        if (!in_mod || e - a <= k || !n3lt_eqi(text + a, k, key)) continue;
        a += k;
        while (a < e && (unsigned char)text[a] <= ' ') ++a;
        if (a == e || text[a] != '=') continue;
        ++a;
        while (a < e && (unsigned char)text[a] <= ' ') ++a;
        area = -1;
        for (k = 0; k < N3LT_NAREAS; ++k) if (n3lt_eqi(text + a, e - a, n3lt_areas[k])) area = k;
    }
    return area;
}

// Names that are no module with a manifest (old names, parts of a module, the loader, Mod Forge itself) = area_rules.OTHER_MOD_AREA;
// every other name is core here. No module is listed: see n3lt_manifest_area.
static inline int n3lt_mod_area(const char* mod) {
    static const char* const t[] = {
        "loading", "load", "fpsshader", "fps", "fps120", "fps", "meterhost", "meters", "negkimeter", "meters", "darkrealm", "rush", "bossrematch", "rush",
        "practice", "training", "outfits", "outfit", "skins", "outfit", "bodypartmask", "outfit",
        "loader", "update", "modforge", "update", "updater", "update"};
    for (int i = 0; i + 1 < (int)(sizeof t / sizeof t[0]); i += 2)
        if (!strcmp(mod, t[i])) return n3lt_area_id(t[i + 1], (int)strlen(t[i + 1]));
    return 10;  // core
}

// First-word rules (TAG_RULES "^(...)\b", case-sensitive). "X*" = X\w*, "X+" = X\w+. Order = the rule order.
static inline int n3lt_word_in(const char* s, int n, const char* const* list) {
    for (; *list; ++list) {
        const char* p = *list;
        int k = (int)strlen(p);
        if (p[k - 1] == '*' || p[k - 1] == '+') {
            const int min = p[k - 1] == '+' ? k : k - 1;
            if (n >= min && !memcmp(s, p, (size_t)(k - 1))) return 1;
        } else if (n == k && !memcmp(s, p, (size_t)k)) return 1;
    }
    return 0;
}
static inline int n3lt_first_word_area(const char* w, int n, const char* after) {
    static const char* const load[] = {"STALL", "LOADTIME", "LOAD", "BOOT", "TITLEGATE", "SaveFilesGate", "AutoContinueLoad", "loading",
                                       "PL", "PJ", "PSO*", 0};
    static const char* const stream[] = {"FileLinger", "StreamAhead", "P12", "PFG", "ASSETS", "ASSETLOG", "Inflate", "zinflate", "POOLOPT",
                                         "ResRequest", "TSQ", "TSM", "UTM", "MLM", "FPW", "OBJN", "LRL", "OPF", 0};
    static const char* const fps[] = {"FPS", "CLOCK", "FULLRATE120", "AITIMER120", "AICLOCK120", "AISTEPREAL", "GROUPTIMER120",
                                      "GROUPTHINK120", "GPUOPT", "GPUUP", "DXB", "VRS", "VRR", "HITCH", "HITCHWHO", "FRAMEPROBE", "DS", "F1", "TG",
                                      "WG", "GF", "NS", "stats", "VFX", "EXTRA", "PCM", "CBU", 0};
    static const char* const rush[] = {"BossRush", "RUSH*", "Rematch", "REMATCH", "BOSS*", "SOULCORE", "SoulCore*", "Form+", "SealCover",
                                       "ARENA*", "JUMPSCARE", "DARKREALM", "FIGHT", "KeepGear", "FastSummon", 0};
    static const char* const training[] = {"TRAIN*", "Practice", "PRACTICE", "KISTART", "KIBRK", "KIBREAK", "KiBreak*", "TOKOYAMI*",
                                           "AGGR*", "DEATHBLOW", "GOLDKI", "ACTLOG", "MOVE", "MOVES", "ActionLog", "ACTIONRECORD", "STONE",
                                           "ARTS", "PLAYERLOG", 0};
    static const char* const meters[] = {"STYLE", "DPS", "FRAMEMETER", "METER*", "OSD", 0};
    static const char* const outfit[] = {"SKIN*", "OUTFIT*", "BODYMASK", "BodyPartMask", "RDB", "LOOK", "Look", 0};
    static const char* const menu[] = {"MENU", "Menu", "OVERLAY", "Overlay", "HOTKEY", "PAD*", "INPUT", "HOLDKEYGAP", "HOLDPRESS", "InvLog",
                                       "TAB", "TABS", 0};
    static const char* const update[] = {"INSTALL", "UPDATE*", "Loader", "manifest", 0};
    if (n3lt_word_in(w, n, load)) return 2;
    // "stats/s TSQ|TSM|UTM|MLM" and "stats FPW" are stream counters, every other "stats" line is fps
    if (n3lt_eq(w, n, "stats") && after) {
        if (after[0] == '/' && after[1] == 's' && after[2] == ' ' &&
            (!strncmp(after + 3, "TSQ", 3) || !strncmp(after + 3, "TSM", 3) || !strncmp(after + 3, "UTM", 3) || !strncmp(after + 3, "MLM", 3)) &&
            !n3lt_w((unsigned char)after[6]))
            return 0;
        if (after[0] == ' ' && !strncmp(after + 1, "FPW", 3) && !n3lt_w((unsigned char)after[4])) return 0;
    }
    if (n3lt_word_in(w, n, stream)) return 0;
    if (n3lt_word_in(w, n, fps)) return 1;
    if (n3lt_word_in(w, n, rush)) return 5;
    if (n3lt_word_in(w, n, training)) return 6;
    if (n3lt_word_in(w, n, meters)) return 4;
    if (n3lt_word_in(w, n, outfit)) return 7;
    if (n3lt_word_in(w, n, menu)) return 8;
    if (n3lt_word_in(w, n, update)) return 9;
    return -1;
}

// report_index._ZERO (report-ai 42e154d61): counters and table words are not problems.
//   "<..err|fail|fault|miss|drop|skip..>[ =:]+0[.0+]"                      e.g. "failed 0", "errors=0", "misses: 0.0"
//   "0|no[.0+] [up to 3 words ]<errors|failures|failed|faults|misses|missing|crash|dropped|skipped|timeouts>"
//   "error line(s)", "or missing", "missing =", "missing key"
static inline int n3lt_zero_after(const char* e) {
    const char* q = e;
    while (*q == ' ' || *q == '=' || *q == ':') ++q;
    if (q == e || *q != '0') return 0;
    ++q;
    if (q[0] == '.' && q[1] == '0') { ++q; while (*q == '0') ++q; }
    return !n3lt_w((unsigned char)*q) && *q != '.';
}
// w (a level word) is preceded by "0 " / "no " / "0.0 " and at most 3 more single-space separated words
static inline int n3lt_zero_before(const char* text, const char* w) {
    const char* p = w;
    for (int k = 0; k <= 3; ++k) {
        if (p <= text || p[-1] != ' ') return 0;
        const char* e = p - 1;  // the space
        const char* b = e;
        while (b > text && n3lt_w((unsigned char)b[-1])) --b;
        if (b == e) return 0;
        const int n = (int)(e - b);
        if (n3lt_eqi(b, n, "no") || n3lt_eq(b, n, "0")) return 1;  // a maximal \w run: \b before it holds
        int zeros = 1;
        for (int i = 0; i < n; ++i) if (b[i] != '0') zeros = 0;
        if (zeros && b - text >= 2 && b[-1] == '.' && (b[-2] == '0' || b[-2] == 'o' || b[-2] == 'O')) {  // "0.0" / "no.0"
            const char* t = b - 2;
            if (*t == '0' && (t == text || !n3lt_w((unsigned char)t[-1]))) return 1;
            if (t > text && n3lt_eqi(t - 1, 2, "no") && (t - 1 == text || !n3lt_w((unsigned char)t[-2]))) return 1;
        }
        p = b;
    }
    return 0;
}
static inline int n3lt_has_stem(const char* s, int n) {
    static const char* const st[] = {"err", "fail", "fault", "miss", "drop", "skip"};
    for (int i = 0; i < 6; ++i) {
        const int k = (int)strlen(st[i]);
        for (int j = 0; j + k <= n; ++j) if (n3lt_eqi(s + j, k, st[i])) return 1;
    }
    return 0;
}

struct n3lt_scan {
    int level;      // 0 err, 1 warn, 2 info (keyword_level)
    int area;       // TAG_RULES result, -1 = none (use the mod default)
};

// One pass over the message words: keyword level + TAG_RULES area.
static inline struct n3lt_scan n3lt_classify(const char* m) {
    struct n3lt_scan r = {2, -1};
    int crash = 0, stall = 0, streamw = 0, fpsw = 0, updw = 0, first = -1;
    const char* p = m;
    while (*p == ' ' || *p == '\t') ++p;
    const char* start = p;
    const char* prev = 0;  // previous word, for "0 errors" / "load failed" / "not found"
    int prevn = 0;
    while (*p) {
        if (!n3lt_w((unsigned char)*p)) { ++p; continue; }
        const char* w = p;
        while (n3lt_w((unsigned char)*p)) ++p;
        const int n = (int)(p - w);
        const char* e = p;  // first char after the word
        if (w == start) first = n3lt_first_word_area(w, n, e);
        const int c = n3lt_lc((unsigned char)w[0]);
        // ---- area words anywhere (case-sensitive like TAG_RULES) ----
        switch (w[0]) {
        case 'C': if (n3lt_eq(w, n, "CRASHREPORT") || n3lt_eq(w, n, "CRASHUPLOAD")) crash = 1; break;
        case 'A': if (n3lt_eq(w, n, "ACCESS_VIOLATION")) crash = 1; break;
        case 'E': if (n > 10 && !memcmp(w, "EXCEPTION_", 10)) crash = 1; break;
        case '0': if (n3lt_eq(w, n, "0xC0000005")) crash = 1; break;
        case 'c': if (n3lt_eq(w, n, "crash") || n3lt_eq(w, n, "crashed")) crash = 1; break;
        case 'u': if (n3lt_eq(w, n, "unhandled") && !strncmp(e, " exception", 10) && !n3lt_w((unsigned char)e[10])) crash = 1; break;
        case 'S': if (n3lt_eq(w, n, "STALL")) stall = 1; break;
        case 's': if (n3lt_eq(w, n, "streaming")) streamw = 1; break;
        case 'p':
            if ((n3lt_eq(w, n, "pop") && !strncmp(e, "-in", 3) && !n3lt_w((unsigned char)e[3])) || n3lt_eq(w, n, "popin")) streamw = 1;
            break;
        case 'f':
            if (n3lt_eq(w, n, "fps") || n3lt_eq(w, n, "framegen") ||
                (n3lt_eq(w, n, "frame") && !strncmp(e, " gen", 4) && !n3lt_w((unsigned char)e[4])))
                fpsw = 1;
            break;
        case 'd': if (n3lt_eq(w, n, "delete") && !strncmp(e, " it", 3) && !n3lt_w((unsigned char)e[3])) updw = 1; break;
        case 'N': if (n3lt_eq(w, n, "Nioh3") && !strncmp(e, "-old-asi-backup", 15)) updw = 1; break;
        default: break;
        }
        // ---- level words (case-insensitive, keyword_level) ----
        int lv = 2;
        switch (c) {
        case 'e':
            if (n3lt_eqi(w, n, "error") || n3lt_eqi(w, n, "exception")) lv = 0;
            break;
        case 'f':
            if (n3lt_eqi(w, n, "faulted") || n3lt_eqi(w, n, "fatal")) lv = 0;
            else if (n3lt_eqi(w, n, "fail") || n3lt_eqi(w, n, "failed") || n3lt_eqi(w, n, "fails") || n3lt_eqi(w, n, "failure"))
                lv = (prev && n3lt_eqi(prev, prevn, "load") && n3lt_eqi(w, n, "failed") && prev + prevn + 1 == w && w[-1] == ' ') ? 0 : 1;
            else if (n3lt_eqi(w, n, "false") && prev && n3lt_eqi(prev, prevn, "nioh3_plugin_initialize") && prev + prevn + 1 == w && w[-1] == ' ')
                lv = 0;
            break;
        case 'a': if (n3lt_eqi(w, n, "access_violation")) lv = 0; break;
        case 'c':
            if (n3lt_eqi(w, n, "crash") || n3lt_eqi(w, n, "crashed")) lv = 0;
            else if (n3lt_eqi(w, n, "cannot")) lv = 1;
            else if ((n3lt_eqi(w, n, "can") || n3lt_eqi(w, n, "couldn")) && e[0] == '\'' && (e[1] == 't' || e[1] == 'T') &&
                     !n3lt_w((unsigned char)e[2]))
                lv = 1;
            break;
        case 'n':
            if (n3lt_eqi(w, n, "not") && e[0] == ' ' &&
                ((n3lt_eqi(e + 1, 9, "installed") && !n3lt_w((unsigned char)e[10])) || (n3lt_eqi(e + 1, 5, "found") && !n3lt_w((unsigned char)e[6]))))
                lv = 1;
            break;
        case 's':
            if (n3lt_eqi(w, n, "skipped") || n3lt_eqi(w, n, "stall") || n3lt_eqi(w, n, "stale")) lv = 1;
            break;
        case 'm': if (n3lt_eqi(w, n, "missing") || n3lt_eqi(w, n, "mismatch")) lv = 1; break;
        case 'r': if (n3lt_eqi(w, n, "refused")) lv = 1; break;
        case 't':
            if (n3lt_eqi(w, n, "timeout") || (n3lt_eqi(w, n, "timed") && n3lt_eqi(e, 4, " out") && !n3lt_w((unsigned char)e[4]))) lv = 1;
            break;
        case 'd': if (n3lt_eqi(w, n, "dropped")) lv = 1; break;
        case 'u': if (n3lt_eqi(w, n, "unresolved") || n3lt_eqi(w, n, "unsupported")) lv = 1; break;
        case 'i': if (n3lt_eqi(w, n, "incomplete")) lv = 1; break;
        case 'o':
            if (n3lt_eqi(w, n, "old") && e[0] == ' ' && e[1] && e[1] != ' ') {  // "old \S+\.asi\b"
                const char* q = e + 1;
                const char* end = q;
                while (*end && *end != ' ' && *end != '\t') ++end;
                for (const char* d = q + 1; d + 4 <= end; ++d)
                    if (n3lt_eqi(d, 4, ".asi") && !n3lt_w((unsigned char)d[4])) { lv = 1; if (!memcmp(d, ".asi", 4)) updw = 1; break; }
            }
            break;
        default: break;
        }
        if (lv < 2) {
            // counters are not problems: "failed 0", "errors=0", "0 errors", "no failures", "0 lookup misses", "error lines 18"
            int zero = n3lt_has_stem(w, n) && n3lt_zero_after(e);
            if (!zero && (n3lt_eqi(w, n, "error") || n3lt_eqi(w, n, "errors") || n3lt_eqi(w, n, "failure") || n3lt_eqi(w, n, "failures") ||
                          n3lt_eqi(w, n, "failed") || n3lt_eqi(w, n, "fault") || n3lt_eqi(w, n, "faults") || n3lt_eqi(w, n, "misses") ||
                          n3lt_eqi(w, n, "missing") || n3lt_eqi(w, n, "crash") || n3lt_eqi(w, n, "dropped") || n3lt_eqi(w, n, "skipped") ||
                          n3lt_eqi(w, n, "timeout") || n3lt_eqi(w, n, "timeouts")) &&
                n3lt_zero_before(m, w))
                zero = 1;
            if (!zero && n3lt_eqi(w, n, "error") && n3lt_eqi(e, 5, " line") && (!n3lt_w((unsigned char)e[5]) || ((e[5] == 's' || e[5] == 'S') && !n3lt_w((unsigned char)e[6]))))
                zero = 1;
            if (!zero && n3lt_eqi(w, n, "missing") &&
                ((prev && prev + prevn + 1 == w && w[-1] == ' ' && n3lt_eqi(prev, prevn, "or")) || !strncmp(e, " =", 2) || n3lt_eqi(e, 4, " key")))
                zero = 1;
            if (!zero && lv < r.level) r.level = lv;
        }
        prev = w;
        prevn = n;
    }
    // counter / table lines are info (report_index._COUNTER_TAG / _HEADER): a "stats*", CLOCK, VFX, DXB, PCM or heartbeat tag,
    // or an all-lower-case header line ([a-z][a-z /%>-]*) of 4+ words
    if (r.level < 2) {
        int counter = 0;
        if (!strncmp(start, "stats", 5)) counter = 1;
        else {
            int n = 0;
            while (n3lt_w((unsigned char)start[n])) ++n;
            counter = n3lt_eq(start, n, "CLOCK") || n3lt_eq(start, n, "VFX") || n3lt_eq(start, n, "DXB") || n3lt_eq(start, n, "PCM") ||
                      n3lt_eq(start, n, "heartbeat");
        }
        if (!counter && *start >= 'a' && *start <= 'z') {
            const char* q = start;
            int words = 0, inw = 0;
            while (*q && ((*q >= 'a' && *q <= 'z') || *q == ' ' || *q == '/' || *q == '%' || *q == '>' || *q == '-')) {
                if (*q != ' ' && !inw) ++words;
                inw = *q != ' ';
                ++q;
            }
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') ++q;  // strip(): trailing white space
            if (!*q && words >= 4) counter = 1;
        }
        // report_index._CRASH_NOTE (3dee1edcf): "CRASHREPORT:" / "CRASHUPLOAD:" status lines ("wrote", "armed") are info unless
        // they say fail* or error (case-sensitive, whole word)
        if (!counter && (!strncmp(start, "CRASHREPORT:", 12) || !strncmp(start, "CRASHUPLOAD:", 12))) {
            counter = 1;
            for (const char* q = start + 12; *q && counter; ++q) {
                if (n3lt_w((unsigned char)*q) && n3lt_w((unsigned char)q[-1])) continue;  // not a word start
                if (!strncmp(q, "fail", 4) || (!strncmp(q, "error", 5) && !n3lt_w((unsigned char)q[5]))) counter = 0;
            }
        }
        if (counter) r.level = 2;
    }
    // TAG_RULES order: crash, load, stream, fps, rush, training, meters, outfit, menu, update
    if (crash) r.area = 3;
    else if (first == 2 || stall) r.area = 2;
    else if (first == 0 || streamw) r.area = 0;
    else if (first == 1 || fpsw) r.area = 1;
    else if (first >= 0) r.area = first;
    else if (updw) r.area = 9;
    return r;
}

// EngineFix module regions: the TAG words its features (and the Streaming / FramePacing / Diagnostics DLLs it hosts) start
// their lines with, beyond TAG_RULES. Pairs {word, area}, 0-terminated; "X*" / "X+" as above. Used only when TAG_RULES has no
// match, before the mod default (core). Most EngineFix patches cut CPU/GPU time per frame, so their tags are fps.
static inline const char* const* n3lt_enginefix_words(void) {
    static const char* const t[] = {
        // streaming: async slots, resource-request loops, loader cap, read path, prefetch, file handles
        "AS0", "stream", "AS", "stream", "ASYNC", "stream", "AW", "stream", "AX", "stream", "LC", "stream", "ReadFix", "stream",
        "ReadProbe", "stream", "Prefetch", "stream", "SR", "stream", "SH", "stream", "EP", "stream", "FLP", "stream", "RPF", "stream",
        // loading: load stats/sequence/gates, boot, title, heartbeat
        "LoadStats", "load", "LoadSeq", "load", "LoadGates", "load", "LoadMem", "load", "LoadOnlyCpuFixes", "load", "LO", "load",
        "AutoContinue", "load", "FnProbe", "load", "PTS", "load", "TSY", "load", "BootNotice", "load", "HEARTBEAT", "load",
        "boot", "load", "prewarm", "load", "journal", "load",
        // crash guards / device reset / reports
        "PADGUARD", "crash", "DEVRESETGUARD", "crash", "BANNERGUARD", "crash", "ASSERTGUARD", "crash", "MOTIONGUARD", "crash",
        "RESINFOGUARD", "crash", "DXGI", "crash", "RESET", "crash", "RS", "crash", "REPORT", "crash",
        // menu / input / live toggles
        "LIVE", "menu", "live", "menu", "Tour", "menu", "HidPoll*", "menu", "SonyPad", "menu", "HKG*", "menu", "IK", "menu", "X1", "menu",
        // fps: per-frame CPU/GPU patches, frame gen, pacing, render cost
        "WC", "fps", "LW", "fps", "W1", "fps", "W1B", "fps", "W2", "fps", "W3", "fps", "W6", "fps", "WS", "fps", "WL", "fps", "WF", "fps",
        "RD", "fps", "PD", "fps", "MPCS", "fps", "MPCK", "fps", "HV", "fps", "GL1", "fps", "TS", "fps", "PT1", "fps", "MW", "fps",
        "MQ", "fps", "M2S", "fps", "L1", "fps", "SPR", "fps", "SPF", "fps", "SFA", "fps", "SFB", "fps", "J2", "fps", "IATS", "fps",
        "IAT", "fps", "ED", "fps", "DL", "fps", "AABB", "fps", "AWK", "fps", "BPO", "fps", "GOV", "fps", "KC", "fps", "RCO", "fps",
        "Fg*", "fps", "FGS*", "fps", "FGVO", "fps", "FGC", "fps", "FPC", "fps", "FWP", "fps", "FrameWarp", "fps", "PresentMode", "fps",
        "X*", "fps", "RPA", "fps", "DQ", "fps", "JT", "fps", "GQ", "fps", "GP", "fps", "GP2", "fps", "SRT", "fps", "RTP", "fps",
        "ShaderHot", "fps", "SkipFx", "fps", "RenderDistance", "fps", "RDD", "fps", "RDP", "fps", "RDC", "fps", "RDF", "fps",
        "GIMERGE", "fps", "GIProbe", "fps", "MLPC", "fps", "TSTATE", "fps", "OSS", "fps", "HitchLog", "fps", "PERFSNAP", "fps",
        "BKS", "fps", "UQ", "fps", "PTCL", "fps", "RNT", "fps", "PollFix", "fps", "VSMA", "fps", "PCM", "fps",
        "ResourceBarrier", "fps", "Barriers", "fps", "COMPUTE", "fps", "FewCoresOnly", "fps", "WG", "fps",
        0};
    return t;
}

// Writes "[mod][level][area] " into out (cap >= 48) and returns its length. *msg is advanced past a leading N3L_* marker.
// level: N3L_ERR..N3L_DBG = explicit (Core's api->log), N3L_KEYWORD = from the message words. def_area: the mod's default
// area index (n3lt_manifest_area, n3lt_mod_area), used when no rule matches. extra: optional module-region words ({word, area} pairs, 0-ended)
// tried on the first word after TAG_RULES (n3lt_enginefix_words), 0 = none.
static inline int n3lt_prefix(char* out, int cap, const char* mod, int def_area, int level, const char** msg, const char* const* extra) {
    const char* m = *msg ? *msg : "";
    int area = -1;
    if (m[0] == N3L_MARK) {
        const char* z = strchr(m + 1, N3L_MARK);
        if (z) {
            const char* sl = (const char*)memchr(m + 1, '/', (size_t)(z - m - 1));
            const char* ae = sl ? sl : z;
            if (ae > m + 1) area = n3lt_area_id(m + 1, (int)(ae - m - 1));
            if (sl) {
                const int lv = n3lt_level_id(sl + 1, (int)(z - sl - 1));
                if (lv >= 0) level = lv;
            }
            m = z + 1;
            *msg = m;
        }
    }
    if (area < 0 || level < 0) {
        const struct n3lt_scan s = n3lt_classify(m);
        if (level < 0) level = s.level;
        if (area < 0) area = s.area;
    }
    if (area < 0 && extra) {
        const char* w = m;
        while (*w == ' ' || *w == '\t') ++w;
        int n = 0;
        while (n3lt_w((unsigned char)w[n])) ++n;
        for (const char* const* e = extra; n && e[0] && e[1]; e += 2) {
            const char* one[2] = {e[0], 0};
            if (n3lt_word_in(w, n, one)) { area = n3lt_area_id(e[1], (int)strlen(e[1])); break; }
        }
    }
    if (area < 0) area = (def_area >= 0 && def_area < N3LT_NAREAS) ? def_area : 10;
    if (level < 0 || level > 3) level = 2;
    // "[" mod "][" level "][" area "] " by hand (no snprintf on the hot path)
    int o = 0;
    const char* parts[3] = {mod && *mod ? mod : "unknown", n3lt_levels[level], n3lt_areas[area]};
    for (int i = 0; i < 3; ++i) {
        if (o < cap - 1) out[o++] = '[';
        for (const char* q = parts[i]; *q && o < cap - 3; ++q) out[o++] = *q;
        if (o < cap - 1) out[o++] = ']';
    }
    if (o < cap - 1) out[o++] = ' ';
    out[o] = 0;
    return o;
}
#endif
