// ef_features.h - Engine Fix's fixes in install order (../../shared/ef_feature.h) and the calls dllmain drives them with.
#pragma once
#include <initializer_list>
#include <string>

#include "../../shared/ef_feature.h"
#include "../../shared/ef/vrr.h"
#include "../../shared/ef/framewaits.h"
#include "../../shared/ef/fgopts.h"
#include "../../shared/ef/jobwakes.h"
#include "../../shared/ef/kidswaits.h"
#include "../../shared/ef/presentwaits.h"
#include "../../shared/ef/loaderwaits.h"
#include "../../shared/ef/cpucaves.h"
#include "../../shared/ef/objopt.h"
#include "../../shared/ef/replaycuts.h"
#include "../../shared/ef/clothsolve.h"
#include "../../shared/ef/stagewait.h"
#include "../../shared/ef/latency.h"
#include "../../shared/ef/haptics.h"
#include "../../shared/ef/wcmem.h"
#include "../../shared/ef/dxbinstall.h"
#include "../../shared/ef/sprtiming.h"
#include "../../shared/ef/samelookinstall.h"
#include "../../shared/ef/resetlog.h"

namespace efrows { struct RowHost; }

namespace effeatures {

// Reads the settings of these fixes, in this order.
void Load(const ef::LoadCtx& c, std::initializer_list<const ef::Feature*> fixes);

// Installs every fix from where the last call stopped up to and including `last`.
void InstallTo(const ef::Feature& last, const ef::InstallCtx& c);

void Tick(unsigned sec);

// A fix's part of the shared "stats/s" line: from the fix itself, or `here` while its counters still live in dllmain.
std::string Rate(const ef::Feature& f, const std::string& here = {});

bool Tuning(const char* key, const char* val, char* reply, size_t n);

bool AnyRowInstalled();       // at least one fix with a menu row is installed
void FillRows(efrows::RowHost& h);  // ini value, installed state and live switch of every fix that has a menu row

}  // namespace effeatures
