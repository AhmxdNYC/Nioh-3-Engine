// human 2026-12-13: run_controller_features_test.py runs this beside a test Nioh3EngineFix.ini. No argument: prints On() twice.
// Argument 0 / 1: prints On, Saved, then after Save(arg) On, Saved.
#define N3_CONTROLLER_FEATURES_OWNER  // the ini side (EngineFix's)
#include "../../controller_features.h"
#include <stdio.h>
int main(int c, char** v) {
    const int a = ControllerFeaturesOn();
    if (c < 2) { printf("%d%d\n", a, ControllerFeaturesOn()); return 0; }
    const int s = ControllerFeaturesSaved();
    if (!ControllerFeaturesSave(v[1][0] == '1')) return 2;
    printf("%d%d%d%d\n", a, s, ControllerFeaturesOn(), ControllerFeaturesSaved()); return 0;
}
