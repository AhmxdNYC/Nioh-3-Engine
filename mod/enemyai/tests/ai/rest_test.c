// rest_test.c - what counts as a rest (ai/rest.h). The act pairs are those of the player log of 2026-12-23.
#include <stdint.h>
#include <stdio.h>
#define RX_PURE_ONLY 1
#include "../../ai/rest.h"
#define CK(c) do { if (!(c)) { printf("rest_test: line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    CK(RestAct(0x5A8, 0x2332) && !RestAct(0x2332, 0x2333) && !RestAct(0x2333, 0x7D4) && !RestAct(0x7D0, 0x5A8));   // step up, kneel, get up: one rest
    CK(RestAct(0x5A8, 0x2333));                                                                                     // the kneeling itself was missed (13:31:20: it ran 15 ms)
    CK(RestAct(0x5A8, 0x2788) && !RestAct(0x2788, 0x7D0) && !RestAct(0x5A8, 0x2734));                              // the first prayer; stepping up, then a fight
    CK(!RestAct(0x62D4, 0x2788) && !RestAct(0x6702, 0x2788) && !RestAct(0x277D, 0x2788) && !RestAct(0x6731, 0x2788));   // the same act in a fight: no rest
    CK(!RestAct(0x1FBC, 0x289E) && !RestAct(0x3B0A, 0x3B0B) && !RestAct(0x5C3, 0x7D0));                            // fast travel, items, death: they have a load
    puts("rest_test: ok"); return 0;
}
