// ef_rowvalues.h - where Engine Fix's own menu rows (ef_rows.h) read their numbers and switches: the caves and the features.
#pragma once
#include "ef_start.h"

namespace efrowvalues {
void Fill(efrows::RowHost& rh, const efstart::Ctx& c, int workerCap, int p12);  // after the patches are in
}
