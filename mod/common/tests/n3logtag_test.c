// n3logtag_test.c - the "[mod][level][area] " log line tags (mod/common/n3logtag.h): format, the area / level rules for the
// streaming, loading, crash, meters, rush, menu and update lines, call-site markers, counters that are not problems, odd input.
// Builds as C (Training: zig cc) and C++ (EngineFix: cl /TP). "--classify <mod> [<manifest.ini>]" reads lines on stdin and prints
// "<level> <area>" per line (n3logtag_xcheck.py compares that with launcher/shrine/linux/report_index.py).
#include <stdio.h>
#include <string.h>
#include "../n3logtag.h"

static int g_fail = 0;

// what a mod's own manifest.ini gives it (the shipped ones: n3logtag_xcheck.py)
static int area_for(const char* m) {
    static const char* const t[][2] = {{"training", "training"}, {"jumpscare", "rush"}, {"carnage", "rush"}, {"bossrematch", "rush"},
        {"stylemeter", "meters"}, {"dpsmeter", "meters"}, {"colorfilters", "outfit"}, {"streaming", "stream"}, {"framepacing", "fps"}, {0, 0}};
    char s[96];
    int a = -1;
    for (int i = 0; t[i][0]; ++i)
        if (!strcmp(m, t[i][0])) a = n3lt_manifest_area(s, snprintf(s, sizeof s, "[Mod]\nName=X\nReportArea=%s\n", t[i][1]));
    return a >= 0 ? a : n3lt_mod_area(m);
}
static void manifest_is(const char* text, const char* want) {
    const int a = n3lt_manifest_area(text, (int)strlen(text));
    if (strcmp(a < 0 ? "" : n3lt_areas[a], want) != 0) { printf("FAIL manifest '%s': area %d, want '%s'\n", text, a, want); ++g_fail; }
}

static void tags(const char* mod, const char* const* extra, int level, const char* msg, char* out, const char** rest) {
    char m[32];
    n3lt_mod_name(mod, m, (int)sizeof m);
    *rest = msg;
    n3lt_prefix(out, 64, m, area_for(m), level, rest, extra);
}

static void expect(const char* mod, const char* const* extra, const char* msg, const char* want) {
    char out[64];
    const char* rest;
    tags(mod, extra, N3L_KEYWORD, msg, out, &rest);
    if (strcmp(out, want) != 0) {
        printf("FAIL %s | %s\n  got  '%s'\n  want '%s'\n", mod, msg, out, want);
        ++g_fail;
    }
}

// "[a-z0-9]+" "][" level "][" area "] " - the shape every parser relies on
static int well_formed(const char* s) {
    if (*s++ != '[') return 0;
    const char* a = s;
    while ((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_') ++s;
    if (s == a || *s++ != ']' || *s++ != '[') return 0;
    int lv = -1;
    for (int i = 0; i < 4; ++i) {
        const size_t k = strlen(n3lt_levels[i]);
        if (!strncmp(s, n3lt_levels[i], k) && s[k] == ']') { lv = i; s += k; break; }
    }
    if (lv < 0 || *s++ != ']' || *s++ != '[') return 0;
    int ar = -1;
    for (int i = 0; i < N3LT_NAREAS; ++i) {
        const size_t k = strlen(n3lt_areas[i]);
        if (!strncmp(s, n3lt_areas[i], k) && s[k] == ']') { ar = i; s += k; break; }
    }
    return ar >= 0 && s[0] == ']' && s[1] == ' ' && s[2] == 0;
}

// manifest: the mod's manifest.ini, or 0
static int classify_stdin(const char* mod, const char* manifest) {
    static char mf[16384];
    char ln[4096], m[32], out[64];
    int own = -1;
    FILE* f = manifest ? fopen(manifest, "rb") : 0;
    if (f) { own = n3lt_manifest_area(mf, (int)fread(mf, 1, sizeof mf, f)); fclose(f); }
    n3lt_mod_name(mod, m, (int)sizeof m);
    while (fgets(ln, sizeof ln, stdin)) {
        size_t n = strlen(ln);
        while (n && (ln[n - 1] == '\n' || ln[n - 1] == '\r')) ln[--n] = 0;
        const char* rest = ln;
        n3lt_prefix(out, 64, m, own >= 0 ? own : n3lt_mod_area(m), N3L_KEYWORD, &rest, 0);
        const char* lv = strchr(out + 1, '[') + 1;
        const char* ar = strchr(lv, '[') + 1;
        printf("%.*s %.*s\n", (int)(strchr(lv, ']') - lv), lv, (int)(strchr(ar, ']') - ar), ar);
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 3 && !strcmp(argv[1], "--classify")) return classify_stdin(argv[2], argc > 3 ? argv[3] : 0);
    const char* const* ef = n3lt_enginefix_words();

    // ---- ReportArea= in a manifest: a mod nobody here knows gets its own area; none, a wrong one or no manifest = core ----
    manifest_is("[Mod]\nName=NewMod\nReportArea=meters\n", "meters");
    manifest_is("\xEF\xBB\xBF[mod]\r\n; x\r\n  reportarea = Rush \r\n[Row]\r\nReportArea=fps\r\n", "rush");
    manifest_is("[Mod]\nReportArea=outfit", "outfit");  // no line end
    manifest_is("[Row]\nReportArea=fps\n", "");
    manifest_is("[Mod]\n;ReportArea=fps\nReportAreas=fps\nReportArea\n", "");
    manifest_is("[Mod]\nReportArea=thirdparty\n", "");
    manifest_is("[Mod]\nReportArea=\n", "");
    manifest_is("", "");
    expect("Nioh3NewMod", 0, "hello", "[newmod][info][core] ");

    // ---- mod names (area_rules.norm_mod) and the per-mod defaults (MOD_AREA) ----
    expect("Nioh3Training", 0, "hello", "[training][info][training] ");
    expect("Nioh3Jumpscare", 0, "hello", "[jumpscare][info][rush] ");
    expect("Nioh3Carnage", 0, "hello", "[carnage][info][rush] ");
    expect("Nioh3StyleMeter", 0, "hello", "[stylemeter][info][meters] ");
    expect("Nioh3DpsMeter", 0, "hello", "[dpsmeter][info][meters] ");
    expect("Nioh3ColorFilters", 0, "hello", "[colorfilters][info][outfit] ");
    expect("Nioh3Weather", 0, "hello", "[weather][info][core] ");
    expect("bossrematch", 0, "hello", "[bossrematch][info][rush] ");
    expect("Loader", 0, "Loader: EngineFix loaded (0)", "[loader][info][update] ");
    expect("Core", 0, "Core: live: [Mods] X=1 (watch)", "[core][info][core] ");
    expect("enginefix", ef, "hello", "[enginefix][info][core] ");

    // ---- streaming (FileLinger, P12, PFG, request / loader stats) ----
    expect("enginefix", ef, "FileLinger: on (keep up to 48 released archive handles)", "[enginefix][info][stream] ");
    expect("enginefix", ef, "FileLinger: not installed (game bytes differ)", "[enginefix][warn][stream] ");
    expect("enginefix", ef, "P12: VirtualProtect failed (5)", "[enginefix][warn][stream] ");
    expect("enginefix", ef, "PFG: 12 prefetches, 0 missed", "[enginefix][info][stream] ");
    expect("enginefix", ef, "stats/s TSQ: 120 items, peak 4", "[enginefix][info][stream] ");
    expect("enginefix", ef, "stats FPW: 3 waits", "[enginefix][info][stream] ");
    expect("enginefix", ef, "AS0: slot 0 forced on", "[enginefix][info][stream] ");
    expect("enginefix", ef, "ReadFix: window 30 s, 812 reads", "[enginefix][info][stream] ");
    expect("enginefix", ef, "ASSETS 30s: 120 creates (avg 0.4 ms)", "[enginefix][info][stream] ");
    expect("enginefix", ef, "pop-in seen after the warp", "[enginefix][info][stream] ");
    // ---- loading / STALL ----
    expect("enginefix", ef, "STALL: #1 no game frame for 30 s | pause 0 menu 0", "[enginefix][warn][load] ");
    expect("enginefix", ef, "STALL: frames back after 41 s without one (2 round(s) of STALL lines)", "[enginefix][warn][load] ");
    expect("enginefix", ef, "LoadStats #3 load 12.4 s: frames 300 (41.0 ms)", "[enginefix][info][load] ");
    expect("enginefix", ef, "LOADTIME #2: 9.1 s (set->ready)", "[enginefix][info][load] ");
    expect("enginefix", ef, "PJ: library loaded, 812 PSOs", "[enginefix][info][load] ");
    expect("enginefix", ef, "PTS: site write failed - skipped", "[enginefix][warn][load] ");
    expect("enginefix", ef, "TITLEGATE: title screen reached", "[enginefix][info][load] ");
    // ---- fps ----
    expect("enginefix", ef, "stats/s VRR: 120 fps", "[enginefix][info][fps] ");
    expect("enginefix", ef, "VRR: armed", "[enginefix][info][fps] ");
    expect("enginefix", ef, "WC: 8 logical CPUs <= WorkerCap 8 - nothing to cap", "[enginefix][info][fps] ");
    expect("enginefix", ef, "FgQueue: 2 frames", "[enginefix][info][fps] ");
    // ---- crash beats every other rule ----
    // report-ai 3dee1edcf: a CRASHREPORT: / CRASHUPLOAD: status line is info unless it says fail* or error
    expect("enginefix", ef, "CRASHREPORT: wrote Nioh3EngineFix-crash.txt", "[enginefix][info][crash] ");
    expect("enginefix", ef, "CRASHUPLOAD: armed (crash = upload)", "[enginefix][info][crash] ");
    expect("enginefix", ef, "CRASHUPLOAD: send failed (HTTP 400)", "[enginefix][warn][crash] ");
    expect("enginefix", ef, "CRASHREPORT: write error 5 (crash)", "[enginefix][err][crash] ");
    expect("enginefix", ef, "CRASHREPORT: errors 2", "[enginefix][info][crash] ");
    expect("enginefix", ef, "x CRASHREPORT: wrote crash.txt", "[enginefix][err][crash] ");
    expect("enginefix", ef, "CRASHREPORT: on", "[enginefix][info][crash] ");
    expect("enginefix", ef, "RESET: swapchain recreate result FAIL (1, failure 1)", "[enginefix][warn][crash] ");
    expect("enginefix", ef, "FileLinger: guard ACCESS_VIOLATION at 7FF6", "[enginefix][err][crash] ");
    expect("enginefix", ef, "ASSERTGUARD: skipped a game assert", "[enginefix][warn][crash] ");
    expect("training", 0, "STYLE the game crashed", "[training][err][crash] ");
    // ---- meters / rush / training / outfit / menu / update ----
    expect("Nioh3Training", 0, "STYLE ACT 12 rank B", "[training][info][meters] ");
    expect("Nioh3Training", 0, "DPS 1200 over 3.0 s", "[training][info][meters] ");
    expect("Nioh3Training", 0, "OSD: on", "[training][info][meters] ");
    expect("Nioh3Training", 0, "BossRush: stage 3 of 12", "[training][info][rush] ");
    expect("Nioh3Training", 0, "RUSHKI colour 2", "[training][info][rush] ");
    expect("bossrematch", 0, "FormKey seal spawn hit chr=1", "[bossrematch][info][rush] ");
    expect("bossrematch", 0, "Form x", "[bossrematch][info][rush] ");  // Form\w+ needs a suffix: mod default
    expect("Nioh3Training", 0, "TOKOYAMI enter boss=Yasha", "[training][info][training] ");
    expect("Nioh3Training", 0, "SKIN: body mask 31 set", "[training][info][outfit] ");
    expect("Nioh3Training", 0, "MENU: close requested", "[training][info][menu] ");
    expect("Nioh3Training", 0, "HOLDPRESS #7 TOKOYAMI", "[training][info][menu] ");
    expect("enginefix", ef, "LIVE tuning: RPF = 1", "[enginefix][info][menu] ");
    expect("enginefix", ef, "INSTALL: incomplete-install notice queued", "[enginefix][warn][update] ");
    expect("Loader", 0, "Loader: old Nioh3EngineFix.asi in the game folder could not be moved (error 5); delete it", "[loader][err][update] ");
    expect("Nioh3Training", 0, "x: delete it", "[training][info][update] ");
    expect("Nioh3Training", 0, "x old Nioh3Training.asi found", "[training][warn][update] ");
    // ---- levels: problem words, counters that are not problems ----
    expect("Nioh3Training", 0, "hooks: 12 found, failed 0, errors=0, skipped: 0", "[training][info][training] ");
    expect("Nioh3Training", 0, "done, 0 errors, no failures", "[training][info][training] ");
    expect("Nioh3Training", 0, "x: failed 0x12", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: 3 failed", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: error 5", "[training][err][training] ");
    expect("Loader", 0, "Loader: Weather load failed, error 126", "[loader][err][update] ");
    expect("Loader", 0, "Loader: Bad.dll: nioh3_plugin_initialize false, unloaded", "[loader][err][update] ");
    expect("Nioh3Training", 0, "x: pattern not found", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: can't open", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: timed out", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: not foundry", "[training][info][training] ");
    expect("Nioh3Training", 0, "x: failure", "[training][warn][training] ");
    // report-ai 42e154d61: more counters, counter tags and lower-case table headers are info
    expect("Nioh3Training", 0, "x: misses: 0.0, 0 lookup misses, 0 game error lines", "[training][info][training] ");
    expect("enginefix", ef, "ASSETS: game error lines 18/19", "[enginefix][info][stream] ");
    expect("Nioh3Training", 0, "x: key a or missing (missing = 3)", "[training][info][training] ");
    expect("enginefix", ef, "stats/s GF: 12 waits, skipped 2", "[enginefix][info][fps] ");
    expect("enginefix", ef, "VFX: error 3", "[enginefix][info][fps] ");
    expect("Nioh3Training", 0, "name / skipped / missing / failed", "[training][info][training] ");
    expect("Nioh3Training", 0, "Name / skipped / missing / failed", "[training][warn][training] ");
    expect("Nioh3Training", 0, "x: 0.5 error", "[training][err][training] ");  // "errors" is no error word; 0.5 is no zero

    // ---- call-site markers ----
    {
        char out[64];
        const char* rest;
        tags("enginefix", ef, N3L_KEYWORD, N3L_AREA("stream") "XYZ: hello", out, &rest);
        if (strcmp(out, "[enginefix][info][stream] ") || strcmp(rest, "XYZ: hello")) { printf("FAIL marker area '%s' '%s'\n", out, rest); ++g_fail; }
        tags("enginefix", ef, N3L_KEYWORD, N3L_TAG("crash", "err") "XYZ: fine", out, &rest);
        if (strcmp(out, "[enginefix][err][crash] ") || strcmp(rest, "XYZ: fine")) { printf("FAIL marker tag '%s'\n", out); ++g_fail; }
        tags("enginefix", ef, N3L_KEYWORD, N3L_LEVEL("dbg") "FileLinger: x failed", out, &rest);
        if (strcmp(out, "[enginefix][dbg][stream] ") || strcmp(rest, "FileLinger: x failed")) { printf("FAIL marker level '%s'\n", out); ++g_fail; }
        tags("enginefix", ef, N3L_KEYWORD, N3L_AREA("nope") "FileLinger: x", out, &rest);  // unknown area: rules decide
        if (strcmp(out, "[enginefix][info][stream] ") || strcmp(rest, "FileLinger: x")) { printf("FAIL marker unknown '%s'\n", out); ++g_fail; }
        tags("enginefix", ef, N3L_KEYWORD, "\x1f" "stream no end", out, &rest);  // no closing mark: left as text
        if (strcmp(out, "[enginefix][info][core] ") || rest[0] != '\x1f') { printf("FAIL marker open '%s'\n", out); ++g_fail; }
        // Core passes its own level; it wins over the words
        tags("Loader", 0, N3L_WARN, "Loader: Weather missing (x), skipped", out, &rest);
        if (strcmp(out, "[loader][warn][update] ")) { printf("FAIL core level '%s'\n", out); ++g_fail; }
        tags("Loader", 0, N3L_DBG, "Loader: x", out, &rest);
        if (strcmp(out, "[loader][dbg][update] ")) { printf("FAIL core dbg '%s'\n", out); ++g_fail; }
    }
    // ---- every output is well formed, whatever the input ----
    {
        static const char* const odd[] = {"", " ", "\x1f", "\x1f\x1f", "\x1f/\x1f", "[x] y", "::::", "stats", "stats/s", "stats/s T",
                                          "old", "old ", "old .asi", "not", "not ", "can'", "pop-", "frame g", "unhandled exc", "0", "no",
                                          "\xff\xfe binary \x01\x02", "FileLinger", "EXCEPTION_", "EXCEPTION_ACCESS"};
        const char* const mods[] = {"Nioh3Training", "", "Nioh3", "AVeryLongModNameThatGoesOnAndOnForeverAndEver", "enginefix"};
        for (size_t i = 0; i < sizeof odd / sizeof odd[0]; ++i)
            for (size_t k = 0; k < sizeof mods / sizeof mods[0]; ++k) {
                char out[64];
                const char* rest;
                tags(mods[k], k == 4 ? ef : 0, N3L_KEYWORD, odd[i], out, &rest);
                if (!well_formed(out)) { printf("FAIL shape '%s' for '%s'\n", out, odd[i]); ++g_fail; }
            }
        char big[4000];
        memset(big, 'A', sizeof big - 1);
        big[sizeof big - 1] = 0;
        char out[64];
        const char* rest;
        tags("Nioh3Training", 0, N3L_KEYWORD, big, out, &rest);
        if (!well_formed(out)) { printf("FAIL shape big '%s'\n", out); ++g_fail; }
        char m[32];
        n3lt_mod_name("Nioh3", m, (int)sizeof m);  // "Nioh3" alone keeps its name
        if (strcmp(m, "nioh3")) { printf("FAIL mod name '%s'\n", m); ++g_fail; }
        n3lt_mod_name("", m, (int)sizeof m);
        if (strcmp(m, "unknown")) { printf("FAIL empty mod name '%s'\n", m); ++g_fail; }
    }
    if (g_fail) { printf("n3logtag_test: %d failure(s)\n", g_fail); return 1; }
    printf("n3logtag_test: ok\n");
    return 0;
}
