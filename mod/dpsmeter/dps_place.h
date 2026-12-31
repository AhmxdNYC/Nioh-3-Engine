// dps_place.h - the DPS Meter's place on the screen (common/OVERLAYS.md). The rows in manifest.ini are these (tests/dps_meter_test.c).
#pragma once
#include "../common/overlay_place_calc.h"
static const N3OvpSpec k_dps_place = N3OVP_TEXT_PANEL("DpsMeter", "", "Size", "X", 830, "Y", 220, "Opacity");
