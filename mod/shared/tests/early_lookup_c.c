// early_lookup_c.c - a lookup made while the game code is still encrypted is not remembered as a miss (common/gamerva.h, C mods)
#include "../../common/gamerva.h"
#define LOOKUP(r) Grva(r)
#define VERIFY() (void)GrVerify()
#define SCANS() g_gr_scans
#define COUNT GR_COUNT
#define STEP 7
static int HasOlder(uint32_t rva);  // steps 1 to 7 count the searches: rows with one pattern only
#define IS_CODE(i) (k_grdefs[i].kind == GRV_CODE && !HasOlder(k_grdefs[i].rva))
#define PATTERN(i) k_grdefs[i].pattern
#define OFFSET(i) k_grdefs[i].offset
#define RVA(i) k_grdefs[i].rva
#ifdef GR_OLDER_COUNT
static int HasOlder(uint32_t rva) { for (int k = 0; k < GR_OLDER_COUNT; ++k) if (k_grolder[k].rva == rva) return 1; return 0; }
static int OlderCode(void) { int k = 0; while (k_grolder[k].kind != GRV_CODE) ++k; return k; }  // the first code row
#define OLDER_ROW GrIndex(k_grolder[OlderCode()].rva)
#define OLDER_PATTERN k_grolder[OlderCode()].pattern
#define OLDER_OFFSET k_grolder[OlderCode()].offset
#else
static int HasOlder(uint32_t rva) { (void)rva; return 0; }
#endif
static void Reset(uintptr_t b) {
    memset((void*)g_gr_cache, 0, sizeof g_gr_cache);
    memset((void*)g_gr_miss, 0, sizeof g_gr_miss);
    g_gr_settled = 0; g_gr_sample_tick = 0; g_gr_sample_since = 0; g_gr_sample_id = 0;
    GrInit(b, 0);
}
#define RESET(b) Reset(b)
#include "early_lookup_body.h"
int main(void) { return Body("early_lookup_c"); }
