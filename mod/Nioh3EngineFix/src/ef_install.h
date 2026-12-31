// ef_install.h - finds the sites of every wanted patch group and installs all fixes in their order (ef_features.h).
#pragma once
#include <string>

namespace efinstall {

struct Params {
    bool known;               // the known build
    const char* wineVersion;  // nullptr = not Wine / Proton
    int physCores;            // physical cores of this PC
    int fewCoresMax;          // [Tuning] FewCores_MaxCpus
};
struct Result {
    int applied = 0, skipped = 0;
    std::string skippedNames;  // for the startup popup
};

// Once, after the game's code is decrypted and its addresses are known (gamerva::Verify).
Result Run(const Params& p);

}  // namespace efinstall
