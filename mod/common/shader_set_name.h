// shader_set_name.h - the name of a switchable shader set (service "psoswitch", shared/abi/pso_abi.h) as everybody files it: lower case, every
// character up to a blank and from 0x7F on as '_', cut to 31 characters. Pure: no Windows calls (tests/shader_set_name_test.c). C and C++.
#ifndef N3_SHADER_SET_NAME_H
#define N3_SHADER_SET_NAME_H
#define N3_SHADER_SET_NAME_MAX 31  // = N3PSOSWITCH_NAME_MAX

// Returns its length (0 = empty / NULL).
static inline int N3ShaderSetName(const char* in, char out[N3_SHADER_SET_NAME_MAX + 1]) {
    int k = 0;
    if (in)
        for (; in[k] && k < N3_SHADER_SET_NAME_MAX; ++k) {
            const unsigned char c = (unsigned char)in[k];
            out[k] = (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : (c <= ' ' || c >= 0x7F) ? '_' : c);
        }
    out[k] = 0;
    return k;
}
#endif
