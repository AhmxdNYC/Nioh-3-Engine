// propplaces.h - [Patches] PropPlaces: more houses, props and other things loaded at the same time while playing (propplaces_calc.h).
#pragma once
#include "ioctx.h"

namespace propplaces {
bool Wants(const ioctx::Ctx& io);
void Start(const ioctx::Ctx& io);  // after EngineFix, before proporder::Start
int Now();                         // the number in force: 10, Engine Fix's LC, or ours
}
