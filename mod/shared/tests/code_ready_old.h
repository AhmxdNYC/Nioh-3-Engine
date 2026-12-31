// code_ready_old.h - GrCodeReady, the check the mods waited with before shared/code_ready.h. Only here, so that the code_ready tests can
// run a mod's older source too and show that it starts too early.
static int GrCodeReady(const uint32_t* rvas, int n) {
    for (int k = 0; k < n; ++k) {
        GrPat p;
        const uint8_t* hit = nullptr;
        if (!GrParse(k_grdefs[GrIndex(rvas[k])].pattern, &p) || GrScan(&p, &hit) != 1) return 0;
    }
    return 1;
}
