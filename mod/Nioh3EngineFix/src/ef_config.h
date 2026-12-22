// ef_config.h - Nioh3EngineFix.ini as read once at start. A fix keeps its own settings (<file>::set); Config holds what is left:
// the start itself, the boot patches and the few keys that decide over several fixes.
#pragma once

namespace efconfig {

struct Config {
    int fc = 1, fcMaxCpus = 4;  // #185936 FewCoresOnly gate (0 off, 1 AX/PD/LW2, 2 + AW) + FewCores_MaxCpus
    int enabled = 1, log = 1, decryptWaitSec = 60;
    int p12 = 0, workerCap = 0, kidstsCapCpus = 0, as0 = 0;
    int skipOds = 0;  // 1.7.45 [Debug] SkipDebugString (notes\game-logic-audit.md 4)
    // 1.6.0 (notes\cpu-hotspots-ally.md, notes\worker-jobs-opt.md): all opt-in, 0 = off / not installed
    // 1.7.23 LO (loadonly.cpp): GF/W6/RWb installed but on only inside 58A; *User = the keys as written in the ini
    int loadOnly = 0, rwbUser = 0;
    int iats = 1;  // #180786/#914 [Perf] IATS (undo the ASI loader IAT shims; default on since #203269); ini only, next launch
};

Config Load();    // also fills the settings of every fix
void LogNotes();  // which -1 (auto) keys became what on this OS, and what the settings migrations changed: once the log is open

}  // namespace efconfig
