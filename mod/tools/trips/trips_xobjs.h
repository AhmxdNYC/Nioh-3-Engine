// The cross-world path's state (moved from darkrealm/dr_objs.h, C2). One definition. Training sees it through N3TripsHostApi.xw_state.
#ifndef N3_DR_OBJS_H
#define N3_DR_OBJS_H
#include "../../shared/abi/darkrealm_abi.h"

static int g_cfg_xworld = 1, g_cfg_xpre = 1, g_xw_busy, g_cfg_xearly;
static int g_cfg_xabbm = 1, g_cfg_xhold = 30000, g_cfg_xsettle = 700, g_cfg_xprewarm, g_xw_last_mission;
static uint32_t g_cfg_xprewarm_mission;
static DrXw g_xw;
static DrXr g_xr;
static DrXs g_xs;
static int g_cfg_xcells;
static int g_cfg_xblock;
static int g_cfg_xaoskip;
static int g_cfg_xforce;
static const ArenaRow* g_ps_row;  // set by XwStart right before XsStart (whitelist source); NULL for the oworld command = old world only

#endif
