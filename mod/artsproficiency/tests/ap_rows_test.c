// The size, place and opacity rows in manifest.ini are the panel's own (common/OVERLAYS.md). ap_rows_test.exe manifest.ini
#include "../ap_place.h"
#include "../../common/tests/overlay_rows_check.h"
int main(int argc, char** argv) { return argc < 2 || N3OvpRowsIn(&k_ap_place, argv[1], 0); }
