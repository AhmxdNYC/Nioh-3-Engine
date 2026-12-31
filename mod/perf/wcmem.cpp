// wcmem.cpp - see ../shared/ef/wcmem.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/ef/wcmem.h"
#include "../Nioh3EngineFix/src/patcher.h"

namespace wcmem {

Settings set;

namespace {

void LoadW1(const ef::LoadCtx& c) { set.w1 = c.num(L"Patches", L"W1", set.w1); }
void LoadW2(const ef::LoadCtx& c) { set.w2 = c.num(L"Patches", L"W2", set.w2); }

// W1: in place
void InstallW1(const ef::InstallCtx& c) {
    if (set.w1) { auto v = c.sites("W1"); c.run("W1", v, c.allFound(v)); }
}
// W2a-d: in place, independent
void InstallW2(const ef::InstallCtx& c) {
    if (set.w2)
        for (patcher::Item* it : c.sites("W2")) {
            std::vector<patcher::Item*> one{it};
            c.run(it->s->id, one, it->found);
        }
}

}  // namespace

const ef::Feature kW1 = {"W1", &LoadW1, &InstallW1};
const ef::Feature kW2 = {"W2", &LoadW2, &InstallW2};

}  // namespace wcmem
