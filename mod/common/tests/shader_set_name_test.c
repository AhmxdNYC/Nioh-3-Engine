/* shader_set_name_test.c - common/shader_set_name.h: the name of a switchable shader set, the same for whoever adds it and whoever sets it. */
#include <stdio.h>
#include <string.h>
#include "../shader_set_name.h"

static int g_fail = 0;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); ++g_fail; } } while (0)

int main(void) {
    char n[N3_SHADER_SET_NAME_MAX + 1];
    CHECK(N3ShaderSetName("GHDM", n) == 4 && !strcmp(n, "ghdm"), "upper case folder -> lower case");
    CHECK(N3ShaderSetName("my set", n) && !strcmp(n, "my_set"), "space -> '_'");
    CHECK(N3ShaderSetName("caf\xE9", n) && !strcmp(n, "caf_"), "non-ASCII -> '_'");
    CHECK(!N3ShaderSetName("", n) && !n[0], "empty name");
    CHECK(!N3ShaderSetName(NULL, n) && !n[0], "NULL name");
    CHECK(N3ShaderSetName("abcdefghijklmnopqrstuvwxyz0123456789", n) == N3_SHADER_SET_NAME_MAX, "name cut to 31");
    CHECK(N3ShaderSetName("Hot.GHDM", n) && !strcmp(n, "hot.ghdm"), "dots kept as given");
    if (g_fail) return 1;
    printf("shader_set_name_test: OK\n");
    return 0;
}
