#pragma once
// #185936: few-cores gate for the #185491 wait fixes. On a CPU-starved process (4C/4T affinity) AX + LW2 + PD gave
// +13% fps and 55 s -> 12 s of stalls; on 6C/12T they cost -3% fps with no smoothness or CPU gain (#185921).
// FewCoresOnly (FC) = 0: keys apply as written. 1: AX and PD apply only when the process affinity has at most
// FewCores_MaxCpus CPUs. 2: as 1, and AW too (AX needs AW, so it goes with it).
// LW = 2 is no longer gated (#189733): isolated LW 2 vs 1 at 8 CPUs cut TrySync CPU 34% with fps flat (PC2 #189686);
// the 6C/12T -3% fps of #185921 was the AX + LW2 + PD bundle, not LW alone.
// Checked once at install: the patches are startup-only.
namespace fewcores {

inline int CountBits(unsigned long long m) {
    int n = 0;
    for (; m; m &= m - 1) ++n;
    return n;
}

struct Keys {
    int aw, ax, pd, lw;
};

struct Result {
    bool gated;   // FC on and cpus > cap: something was turned down
    Keys before;  // the ini values
};

inline Result Apply(int fc, int maxCpus, int cpus, Keys& k) {
    Result r{false, k};
    if (fc <= 0 || cpus <= maxCpus) return r;
    const Keys was = k;
    k.ax = 0;
    k.pd = 0;
    if (fc >= 2) k.aw = 0;
    r.gated = was.ax != k.ax || was.pd != k.pd || was.lw != k.lw || was.aw != k.aw;
    return r;
}

}  // namespace fewcores
