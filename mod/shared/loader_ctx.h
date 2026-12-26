// loader_ctx.h - Core ctx key the loader (n3engine/src/loader.cpp) sets when every mod it loads this launch has been loaded. After that
// a mod whose own keys are absent is off, missing or failed: it is not "still loading". Absent = the loader is still at it (or an
// older one that does not say), so a reader needs its own time limit too. C and C++.
#ifndef N3_LOADER_CTX_H
#define N3_LOADER_CTX_H
#define N3CTX_LOADER_DONE "loader.done"  // 1 = all mods are loaded
// A module with BeforeGame=1 in its manifest sets N3CTX_LOADER_READY "<its Name>" to 1 once the game may start: its hooks that must be
// there first are in, or its wait for the unpacked code is running. The loader holds the game's main until then (n3engine/src/startgate.h).
// It must say so on every way out of its start, and must not wait for the game's main thread before it does.
#define N3CTX_LOADER_READY "loader.ready."
// 0 = drop-in plugins (plugins\*.dll) are switched on and did not all start yet, 1 = they are through, or there are none for the loader to
// start. Set before the first mod loads; absent = an older loader: do not wait. Read it with shared/plugins_wait.h. A plugin that is
// wrapped in a manifest starts after every mod, after loader.done: this key does not cover it.
#define N3CTX_LOADER_PLUGINS "loader.plugins.through"
#endif
