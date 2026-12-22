// Every forced move must go through RxForce (reactions.h): that is where the crash guards live. Run from mod/Nioh3Training.
#include <stdio.h>
#include <string.h>
#include <dirent.h>
int main(void) {
    DIR* d = opendir("src"); struct dirent* e; int calls = 0, bad = 0, files = 0;
    if (!d) { puts("FAIL no src"); return 1; }
    while ((e = readdir(d))) {
        const size_t n = strlen(e->d_name); if (n < 3 || (strcmp(e->d_name + n - 2, ".h") && strcmp(e->d_name + n - 2, ".c"))) continue;
        char p[600], line[8192]; snprintf(p, sizeof p, "src/%s", e->d_name); FILE* f = fopen(p, "r"); if (!f) continue; ++files;
        while (fgets(line, sizeof line, f)) {
            char* cm = strstr(line, "//"); if (cm) *cm = 0;
            if (!strstr(line, "MV_FORCE(")) continue;
            ++calls; if (strcmp(e->d_name, "reactions.h")) { printf("FAIL direct MV_FORCE in %s\n", e->d_name); ++bad; }
        }
        fclose(f);
    }
    closedir(d);
    if (files < 20 || calls != 1) { printf("FAIL files %d, MV_FORCE calls %d (want 1)\n", files, calls); return 1; }
    printf("ok force sites: 1 call in %d files\n", files); return bad != 0;
}
