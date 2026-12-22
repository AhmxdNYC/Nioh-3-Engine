// loader_ctx.h - Core ctx key the loader (n3engine/src/loader.cpp) sets when every mod it loads this launch has been loaded. After that
// a mod whose own keys are absent is off, missing or failed: it is not "still loading". Absent = the loader is still at it (or an
// older one that does not say), so a reader needs its own time limit too. C and C++.
#ifndef N3_LOADER_CTX_H
#define N3_LOADER_CTX_H
#define N3CTX_LOADER_DONE "loader.done"  // 1 = all mods are loaded
#endif
