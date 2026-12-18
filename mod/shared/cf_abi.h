// cf_abi.h - Color Filters look table (TASK #196173). The DLL publishes this. EngineFix calls it.
// The shader-patch and PSO hook stay in EngineFix. This table is the look callback: no game-code patching.
#pragma once

#define N3_COLORFILTERS_VERSION 1

struct CfSettings {
    int filter;
    int saturation;
    int contrast;
    int brightness;
    int warmth;
    int sharpen;
};

struct CfGrade {
    float sat, contrast, bright, warm, black;
    float shadow[3];
    float highlight[3];
};

struct ColorFiltersApi {
    int version;
    int filterCount;
    const char* const* filterNames;
    int (*Active)(const CfSettings* s);
    void (*Sanitize)(CfSettings* s);
    void (*Resolve)(const CfSettings* s, CfGrade* out);
};
