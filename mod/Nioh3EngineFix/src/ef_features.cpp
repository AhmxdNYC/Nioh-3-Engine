// ef_features.cpp - see ef_features.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

#include "ef_features.h"
#include "../../shared/ef/row_host.h"

namespace effeatures {
namespace {

// Install order. It matters where one fix's checked bytes contain another fix's site, or one fix asks whether another is in:
// VRR first and VRRStart after TG, W3 R1 L1 F1 WK in this order, L1 before DS, AW before AX, W6 before the CPU fixes, LW before
// MLM / TSQ / TSM / UTM, IK before TS, WS / WK / LK before WF / J2 / NS. Later in dllmain: DQ after DS, LoadOnly after W6 and GF.
const ef::Feature* const kOrder[] = {
    &wcmem::kW1, &wcmem::kW2, &vrr::kVRR, &framewaits::kW3, &framewaits::kR1, &framewaits::kW3Wine, &framewaits::kL1, &framewaits::kF1, &jobwakes::kWK, &kidswaits::kRD,
    &kidswaits::kMW, &kidswaits::kAW, &kidswaits::kAX, &kidswaits::kPD, &haptics::kHV, &kidswaits::kFWP, &fgopts::kFGC,
    &presentwaits::kW6, &presentwaits::kDPW, &cpucaves::kB, &cpucaves::kPP, &cpucaves::kFPC, &cpucaves::kAABB, &cpucaves::kM1, &cpucaves::kM2,
    &cpucaves::kM2S, &cpucaves::kJ1, &cpucaves::kX1, &cpucaves::kPGR, &cpucaves::kVST, &cpucaves::kMPT, &stagewait::kSJW, &clothsolve::kCLS, &cpucaves::kE1, &cpucaves::kS1, &fgopts::kFGQ, &fgopts::kFGA,
    &fgopts::kFGU, &jobwakes::kRWb, &cpucaves::kESM1, &cpucaves::kGL1, &loaderwaits::kLC, &loaderwaits::kLW,
    &loaderwaits::kMLM, &loaderwaits::kTSQ, &loaderwaits::kTSM, &loaderwaits::kUTM, &objopt::kSFA, &objopt::kSFB,
    &objopt::kLRL, &replaycuts::kGCV, &objopt::kOBJN, &objopt::kOPF, &dxbinstall::kDXB, &sprtiming::kSPR, &latency::kIK, &latency::kTS, &jobwakes::kWS, &jobwakes::kWG,
    &jobwakes::kED, &presentwaits::kGF, &presentwaits::kWL, &framewaits::kDS, &objopt::kLK, &objopt::kMA, &jobwakes::kWF,
    &jobwakes::kJ2, &jobwakes::kNS, &jobwakes::kPFG, &objopt::kBPO, &cpucaves::kCP, &cpucaves::kDL, &cpucaves::kSPF,
    &cpucaves::kMQ, &cpucaves::kMPCS, &samelookinstall::kVSMA, &samelookinstall::kRCO, &samelookinstall::kXPERF, &cpucaves::kPT1,
    &vrr::kTG, &resetlog::kRS, &vrr::kVRRStart,
};
constexpr int kCount = (int)(sizeof kOrder / sizeof kOrder[0]);
int g_next = 0;  // the install worker is the only caller of InstallTo

struct MenuRow { const char* key; int exp; };
const MenuRow kMenuRows[] = {
    {"W6", efrows::kExpW6}, {"B", efrows::kExpB}, {"PP", efrows::kExpPP}, {"FPC", efrows::kExpFPC}, {"AABB", efrows::kExpAABB}, {"M1", efrows::kExpM1},
    {"X1", efrows::kExpX1}, {"E1", efrows::kExpE1}, {"M2", efrows::kExpM2}, {"J1", efrows::kExpJ1}, {"S1", efrows::kExpS1}, {"IK", efrows::kExpIK},
    {"TS", efrows::kExpTS}, {"WakeStats", efrows::kExpWS}, {"ED", efrows::kExpED}, {"GF", efrows::kExpGF}, {"WL", efrows::kExpWL}, {"WG", efrows::kExpWG},
    {"TG", efrows::kExpTG}, {"DS", efrows::kExpDS}, {"LK", efrows::kExpLK}, {"CP", efrows::kExpCP}, {"SPF", efrows::kExpSPF}, {"MQ", efrows::kExpMQ},
    {"PT1", efrows::kExpPT1}, {"DL", efrows::kExpDL}, {"MA", efrows::kExpMA}, {"BPO", efrows::kExpBPO},
};

template <class Fn> void EachRow(Fn fn) {
    for (const ef::Feature* f : kOrder)
        for (int i = 0; i < f->nRows; ++i) fn(f->rows[i]);
}

}  // namespace

void Load(const ef::LoadCtx& c, std::initializer_list<const ef::Feature*> fixes) {
    for (const ef::Feature* f : fixes)
        if (f->load) f->load(c);
}

void InstallTo(const ef::Feature& last, const ef::InstallCtx& c) {
    int end = g_next;
    while (end < kCount && kOrder[end] != &last) ++end;
    if (end == kCount) { c.log("%s: called out of install order - not installed", last.id); return; }
    for (; g_next <= end; ++g_next)
        if (kOrder[g_next]->install) kOrder[g_next]->install(c);
}

void Tick(unsigned sec) {
    for (const ef::Feature* f : kOrder)
        if (f->tick) f->tick(sec);
}

std::string Rate(const ef::Feature& f, const std::string& here) {
    if (!f.stats) return here;
    char b[256] = {};
    f.stats(b, sizeof b);
    return b;
}

bool Tuning(const char* key, const char* val, char* reply, size_t n) {
    for (const ef::Feature* f : kOrder)
        if (f->tuning && f->tuning(key, val, reply, n)) return true;
    return false;
}

bool AnyRowInstalled() {
    bool any = false;
    EachRow([&](const ef::SwitchRow& r) { any |= *r.applied; });
    return any;
}

void FillRows(efrows::RowHost& h) {
    EachRow([&](const ef::SwitchRow& r) {
        for (const MenuRow& m : kMenuRows)
            if (!strcmp(m.key, r.key)) {
                h.exp[m.exp].ini = *r.ini ? 1 : 0;
                h.exp[m.exp].applied = *r.applied;
                h.exp[m.exp].enable = *r.applied ? r.live : nullptr;
            }
    });
}

}  // namespace effeatures
