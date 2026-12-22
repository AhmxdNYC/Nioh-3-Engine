// ef_rows_remote_gpu.h - "menu set" on the rows of the GPU page (ef_rows_remote.h); golden: tests/golden/ef_rows_remote_gpu.txt
#pragma once
#include "ef_rows_remote.h"
#include "ef_rows_gpu_scenario.h"
static const RemoteRow kRemoteGpu[] = {
    {"XPRE", {{"ExtraPerf", "Preset"}, {"ExtraPerf", "XCLD"}, {"ExtraPerf", "XRES"}, {"ExtraPerf", "XHALF"}, {"ExtraPerf", "SkipRenewFilter"}, {"Perf", "VrsCeiling"}}},
    {"VRS", {{"Perf", "VrsCeiling"}, {"Perf", "VrsWideExclude"}, {"Perf", "VrsLayouts"}, {"Perf", "VrsRate"}, {"Perf", "VrsSkipSkinned"}, {"Perf", "VrsKeepCharacters"}}},
    {"XCLD", {{"ExtraPerf", "XCLD"}, {"ExtraPerf", "Preset"}, {"ExtraPerf", "XHALF"}}},
    {"XFOG", {{"ExtraPerf", "XFOG"}}},
    {"XGI", {{"ExtraPerf", "XGI"}}},
    {"XSHD", {{"ExtraPerf", "XSHD"}}},
    {"XSHF", {{"ExtraPerf", "XSHF"}}},
    {"XLOD", {{"ExtraPerf", "XLOD"}}},
    {"XTER", {{"ExtraPerf", "XTER"}}},
    {"XPRT", {{"ExtraPerf", "XPRT"}, {"ExtraPerf", "ParticleAmount"}}},
    {"XAO", {{"ExtraPerf", "XAO"}}},
    {"XFOGS", {{"ExtraPerf", "XFOGS"}}},
    {"XSSR", {{"ExtraPerf", "XSSR"}}},
    {"RenderDistance", {{"ExtraPerf", "RenderDistance"}}},
    {"ParticleAmount", {{"ExtraPerf", "ParticleAmount"}}},
    {"ParticleVisibility", {{"ExtraPerf", "ParticleVisibility"}}},
    {"ParticleSize", {{"ExtraPerf", "ParticleSize"}}},
    {"XSHARP", {{"ExtraPerf", "XSHARP"}}},
    {"GPU", {{"GpuOpt", "Barriers"}}},
    {"R2a", {{"GpuOpt", "R2a"}}},
    {"R2b", {{"GpuOpt", "R2b"}}},
    {"R1gpu", {{"GpuOpt", "R1"}}},
};
