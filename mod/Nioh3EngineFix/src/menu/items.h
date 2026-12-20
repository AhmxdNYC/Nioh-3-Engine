// ---- items ----------------------------------------------------------------------------------------------------------
enum Id { kVrr, kHitStop, kW3, kW3Mode, kR1, kL1, kF1, kWk, kLat,
          kXW6, kXB, kXPP, kXFPC, kXAABB, kXM1, kXX1, kXE1, kXM2, kXJ1, kXS1, kXIK, kXTS, kXWS, kXED, kXGF, kXWL,  // order = menu::ExpId
          kXWG, kXTG, kXDS, kXLK, kXCP, kXSPF, kXMQ, kXPT1, kXDL, kXDQ, kXP1E7, kXMA, kXBPO, kXW1B, kXRPA, kXAS, kXPJH, kXTR,
          kXVSMA, kXLPVR, kXSKYR, kXFOGT, kXCLDR, kXRTP, kXPCM,
          kGpu, kGR2a, kGR2b, kGR1,
          kEpPre, kEp0, kEp1, kEp2, kEp3, kEp4, kEp5, kEp6, kEp7, kEp8, kEp9,  // 1.7.59 Extra performance (extraperf.h order)
          kEp10, kEp11,  // #67772 XFOGS / XSSR (extraperf kFogScale / kSsr)
          kRd,  // #67225 Render distance. Not an extraperf::Opt (presets must not move it).
          kPam,  // #151195 Particle amount: hidden, an alias of the Particles (XPRT) level since 2.0.12.
          kSharp,  // #67772 FSR sharpness (XSHARP). Not an extraperf::Opt either (Extreme + sharpen).
          kFps, kFrameTime, kSpeed, kPos, kScale, kFg, kFgState, kUpscaler, kOffX, kOffY, kPerfNote, kHint, kPage, kAutoCont,
          kWorkerCap, kP12, kFreeze, kL1Wine, kFgWine, kFwp, kFgQueue, kSave, kClose, kVrs, kFrameWarp,
          kPvis,  // ParticleVisibility (QoL & Visuals): effect colour / opacity x pct, count unchanged
          kPsize,  // ParticleSize (QoL & Visuals): GPU particle quad size x pct (shader DLL kernel twins)
          kCount };
int TopTabCount();  // menu/actions.h: all top tabs, hidden ones too (Mod Menu page rows)
#include "../settings_catalog.h"
#include "../menu_shipped_defaults.h"
#include "../../../practice/practice_stats.h"
#include "../menu_pages.h"
#include "../../../shared/meter_onoff_abi.h"  // human 2026-12-19: Mods page live on/off of a loaded meter (Nioh3*Meter_SetOn)
menu_nav::Trail<> g_pages;
ULONGLONG g_rep[4] = {};  // repeats never carry into a different page
static_assert(kXPCM - kXW6 + 1 == kNumExp, "experimental items must match menu::ExpId");
static_assert(kEp11 - kEp0 + 1 == extraperf::kNumOpts, "Extra performance rows must match extraperf::Opt");
bool IsExp(int id) { return id >= kXW6 && id <= kXPCM; }
bool IsEp(int id) { return id >= kEp0 && id <= kEp11; }  // one Extra performance option each (level row)
const wchar_t* const kExpIniKey[kNumExp] = {L"W6", L"B", L"PP", L"FPC", L"AABB", L"M1", L"X1", L"E1", L"M2", L"J1", L"S1", L"IK", L"TS", L"WakeStats", L"ED", L"GF", L"WL",
                                             L"WG", L"TG", L"DS", L"LK", L"CP", L"SPF", L"MQ", L"PT1", L"DL",
                                             L"DQ", L"P1E7", L"MA", L"BPO", L"W1B", L"RPA", L"AS", L"PJH", L"TR",
                                             L"VSMA", L"LPVR", L"SKYR", L"FOGT", L"CLDR", L"RTP", L"PCM"};
struct ItemDef {
    const char* plain;   // plain-language name
    const char* tech;    // technical id, drawn small and dim after the name ("" = none)
    const char* what;    // one line: what it does
    const char* effect;  // one line: picture / behaviour, when it applies, measured effect where known
};
#define E_CPU "Picture unchanged. Applies now. Reduces CPU overhead."
#define E_CPU_NEXT "Picture unchanged. Applies at next launch (save to ini). Reduces CPU overhead."
const ItemDef kItems[] = {
    {"Smoother frame pacing", "(VRR)", "Game speed stays real below the fps cap instead of the whole game slowing down.", "Changes timing, not the picture. Applies now. Auto-suspended while an online session is detected (VRROnline)."},
    {"Fix hit slow-mo", "(HitStopFix)", "After a hit, the short freeze (hit-stop) lasts the game's normal time at any fps instead of longer below the cap.", "Only matters while Smoother frame pacing is on. Changes timing, not the picture. Applies now."},
    {"Message thread sleeps, not spins", "(W3)", "The window-message thread sleeps (<=1 ms) instead of spinning a CPU core.", E_CPU},
    {"Message wait style (Proton)", "(W3 mode)", "Proton only. Sleep 1 ms = few wake-ups; MsgWait = Windows wait (~24k wakes/s on Wine).", "Picture unchanged. Applies now."},
    {"Render wait timeout", "(R1)", "The game thread waits for the GPU with a timeout per round. 0 = stock busy poll.", "Picture unchanged. Applies now. Reduces CPU spin wait."},
    {"Frame limiter sleeps, not spins", "(L1)", "The frame limiter sleeps on a high-resolution timer instead of spinning.", E_CPU},
    {"Frame-gen presenter sleeps", "(F1)", "The FSR frame-gen presenter sleeps instead of spinning (only matters with frame gen ON).", E_CPU},
    {"Fewer worker wake-ups", "(WK)", "Skips waking a job worker when no queue holds work.", E_CPU},
    {"Frames queued ahead", "(max latency)", "How many frames the game queues (game: 1). Fewer = lower input delay.", "Picture unchanged. Applies now (Proton: after a swapchain rebuild or restart)."},
    {"CPU waits sleep instead of spinning", "(W6)", "The main thread sleeps while Present blocks, instead of spinning a core.", E_CPU},
    {"Faster draw-list search", "(B)", "Draw-list group length found by galloping, not a full binary search.", "Picture unchanged. Applies now. About +5 % main-thread headroom on PC."},
    {"Page-pool sweep less often", "(PP)", "Streaming page-pool usage sweep runs every N-th frame (Tuning PP_Period, default 4).", E_CPU},
    {"Cache material lookups", "(FPC)", "Per-frame cache of material parameter lookups on the render thread.", E_CPU},
    {"Faster bounding boxes", "(AABB)", "Character bounding boxes computed in SSE, bit-identical results.", E_CPU},
    {"Meshlet pool sum cached", "(M1)", "Meshlet workers stop re-summing the page-pool capacity per chunk.", E_CPU},
    {"Skip empty pad slots", "(X1)", "The active-pad scan skips XInput slots the game knows are empty.", E_CPU},
    {"Hidden effects update less", "(E1)", "Effects nobody can see update every N-th pass with N x the time step (E1_N=2).", "Visible effects untouched. Applies now. Saves off-screen CPU work."},
    {"Meshlet plain loads", "(M2)", "Meshlet workers read bitmaps with plain loads instead of locked ones.", E_CPU_NEXT},
    {"Job-queue plain loads", "(J1)", "Idle job workers poll queues with plain loads instead of locked ones.", E_CPU_NEXT},
    {"Pause in end-of-frame spin", "(S1)", "A PAUSE instruction in the main thread's end-of-frame spin.", E_CPU_NEXT},
    {"Read input earlier", "(IK)", "The pad is read at the start of the logic frame, not the end.", "Lower input delay (-4..9 ms), picture unchanged. Applies now: toggle while idle."},
    {"Input-to-screen timing", "(TS)", "Measures button press to frame shown (median; add half a refresh).", "Measurement only. Applies now."},
    {"Count worker wakes", "(WakeStats)", "Counts job-worker wakes and sleeps (log line every 30 s).", "Measurement only. Applies now."},
    {"Skip empty effect lists", "(ED)", "Effect workers with nothing to update are not woken.", "Same output. Applies now. Saves idle CPU wake-ups."},
    {"GPU wait fix", "(GF)", "Main thread and workers sleep until the GPU fence fires instead of spinning.", E_CPU},
    {"Close leaked handles", "(WL)", "Closes the per-frame frame-latency handle the game leaks (Windows; no-op on Proton).", "Picture unchanged. Applies now. Prevents a slow handle leak."},
    {"Wake gate", "(WG)", "No second wake-one while a woken worker of the pool is still on its way.", E_CPU},
    {"Logic ticks follow render rate", "(TG)", "EXPERIMENT: logic ticks follow rendered fps (floor 30). Needs the frame-limiter fix (L1).", "Changes timing behaviour. Applies now. Judge by feel."},
    {"Retry-spin sleeps", "(DS)", "The main loop's 1 ms no-new-frame spin sleeps on a timer. Needs L1.", E_CPU},
    {"Plain loads in workers", "(LK)", "18 locked 'atomic loads' in worker code become plain loads.", E_CPU_NEXT},
    {"Collision prefetch", "(CP)", "Collision workers prefetch the next colliders (same results, less memory stall).", E_CPU},
    {"Stage prefetch", "(SPF)", "The stage-update worker prefetches placeables 4 ahead (same results).", E_CPU},
    {"Faster matrix math", "(MQ)", "Skeleton matrix build in SSE, bit-identical (about 1 % of each scheduler thread).", E_CPU},
    {"Texture pool lock once", "(PT1)", "Texture tile requests take the pool lock once per texture (same state, fewer lock pairs).", E_CPU},
    {"Skip dead collision lookup", "(DL)", "Collision update skips a part-map search whose result is thrown away.", E_CPU},
    {"Shorter no-frame retry", "(DQ)", "The main loop re-checks for a new frame every 200 us instead of a blind 1 ms spin.", E_CPU},
    {"Texture-loop prefetch", "(P1E7)", "The main thread prefetches the next texture's streaming data (same results).", E_CPU},
    {"Plain loads in main thread", "(MA)", "25 locked 'atomic loads' in the main thread's meshlet bookkeeping become plain loads.", E_CPU_NEXT},
    {"Faster part bounds", "(BPO)", "Per-part bounds reuse each part's rotation instead of rebuilding it every frame (bit-identical).", E_CPU},
    {"Glyph clear plain stores", "(W1B)", "The text atlas padding clear writes its zeros with plain stores (same bytes, no rep stosd per row).", E_CPU},
    {"Range copy render params", "(RPA)", "RenderParamsAssign copies its 21 field ranges in 16-byte moves instead of 29.6 KB of code (same bytes).", E_CPU},
    {"Async compute slots", "(AS)", "EXPERIMENT. Effects / grass / tree wind compute run on the game's own async queues (same shaders, game's fences).",
     "Picture unchanged. Applies now. GPU-bound only: watch fps / GPU ms. Off = stock queues."},
    {"Pipelines ready before first use", "(PJH)", "Pipelines the game built in earlier sessions are built at the title screen and handed over when first drawn.",
     "Picture unchanged. Applies now. Fewer first-sight hitches from the 2nd launch on. Off = the game compiles them itself."},
    {"Steady timer resolution", "(TR)", "Holds the 1 ms Windows timer for the session instead of the pad-reader threads switching it ~250x/s.",
     "Picture unchanged. Applies now. Windows only (no effect on Proton). Steadier Sleep timing; the log shows the call rate."},
    {"Fewer shadow tile redraws", "(VSMA)", "Shadow-map tiles still waiting for their turn are redrawn on 1 visit in VSMA_K, not every visit.",
     "Same shadows (unmarked tiles are never shown). Applies now. Cuts shadow redraw bursts while moving."},
    {"LPV update rate", "(LPVR)", "EXPERIMENT. Writes LPVUpdateFrequency = LPVR_N into the frame's render config (game: 1).",
     "Slightly slower indirect light response. Applies now."},
    {"Sky ambient update rate", "(SKYR)", "EXPERIMENT. Writes SkylightAmbientUpdateFreq = SKYR_V into the render config (game: 1).",
     "Slower sky ambient updates. Applies now."},
    {"Fog temporal factor", "(FOGT)", "EXPERIMENT. Writes VolumetricFogTemporalFactor = FOGT_V (game: 0 = no history blend).",
     "Smoother fog with slight lag on moving lights. Applies now."},
    {"Cloud reprojection weight", "(CLDR)", "EXPERIMENT. Writes VolumetricCloudReprojectionBlendWeightCurrentFrame = CLDR_V (game: 0).",
     "Reprojects clouds across frames. Applies now."},
    {"Render threads first", "(RTP)", "Draw prep, D3D12 submit and Present threads get a higher Windows priority than the logic workers.",
     "Picture unchanged. Applies now. For CPUs that are fully busy (6 cores and less); the logic ticks on the CPU time left."},
    {"Faster pipeline lookup", "(PCM)", "The D3D12 submit thread remembers the last pipelines it found instead of searching the cache each draw.",
     "Picture unchanged (same pipelines). Applies now. CPU-bound PCs: shorter submit tail per frame."},
    {"Batch GPU barriers", "(GPU)", "Batches the game's D3D12 resource barriers into fewer calls.", "Picture unchanged. Applies now. Reduces D3D12 submit overhead."},
    {"Cheaper barriers A (Proton)", "(R2a)", "Buffer COMMON barriers get their real read state (cheaper wait on RADV).", "Picture unchanged. Applies now. Lowers GPU sync cost on Linux/Proton."},
    {"Cheaper barriers B (Proton)", "(R2b)", "EXPERIMENT. Same for UAV buffers. May flicker or show stale data.", "Experimental: check for flicker. Applies now."},
    {"Drop read->read barriers", "(R1 gpu)", "EXPERIMENT. Drops read->read superset barriers.", "Experimental: check for visual artifacts. Applies now."},
    // 1.7.59 Extra performance (changes the look): extraperf.h; gains = notes\extra-performance-settings.md (pc2 RX 6650 XT 1080p / Ally)
    {"Preset", "(XPRE)", "Off = game look. Effect visuals = cheaper clouds, GI and shadows. Optimized = also coarser fog, no AO or blur. Extreme = lower render size. Extreme HQ = full size, cheaper GI, fog, clouds and reflections.",
     "Handheld Balanced = sharp native res + VRS 70. Handheld Performance = 0.7x res + VRS 70. Handheld 60 = 0.6x res + RenderDistance 0.70 + VRS 70. Restart after a change."},
    {"Cloud quality", "(XCLD)", "Fewer ray-march steps for the volumetric clouds (game: up to 256 per pixel).",
     "Simpler cloud edges for lower GPU cost. Applies now."},
    {"Volumetric fog detail", "(XFOG)", "Coarser fog light grid than the game's lowest (LIGHT = 80x32); 'off' = VOLUMETRIC LIGHTEST.",
     "Softer god rays and fog lighting; off disables volumetric fog. Applies now."},
    {"Global illumination resolution", "(XGI)", "The bounce-light / reflection gathers run at this share of the GI setting's resolution.",
     "Softer indirect light and reflections for higher GPU headroom. Applies now."},
    {"Shadow distance", "(XSHD)", "Sun shadows fade out and stop drawing casters closer to the camera (game: 250-500 m).",
     "Distant objects lose their shadows. Applies now."},
    {"Shadow filtering", "(XSHF)", "Fewer soft-shadow filter taps (game: 4).",
     "Harder shadow edges for lower GPU cost. Applies now."},
    {"Geometry detail", "(XLOD)", "Meshes switch to their simpler versions sooner (game MESHLET_QUALITY LIGHT = x2).",
     "Simpler distant models for lower CPU draw overhead. Applies now."},
    {"Terrain detail", "(XTER)", "Shorter terrain tessellation distance and rate than LANDSCAPE LIGHTEST.",
     "Flatter distant ground geometry. Applies now."},
    {"Amount (fewer particles, more fps)", "(XPRT)", "Fewer particles in every effect: full, 75 %, 50 %, 25 % or fewest. Presets set this too.",
     "Every effect is thinned evenly and keeps at least one particle: sparks, hits, Ki pulse and enemy tells never vanish. Applies now."},
    {"Ambient occlusion off", "(XAO)", "Same values as the game's AMBIENT_OCCLUSION OFF, here so presets and A/B can switch it.",
     "Flatter contact shadows for extra GPU headroom. Applies now."},
    {"Camera effects off", "(XPOST)", "1 = motion blur + depth of field off, 2 = also bloom off (the game's own OFF values).",
     "Removes blur and light glow for a cleaner image and lower GPU load. Applies now."},
    {"Volumetric fog grid scale", "(XFOGS)", "The fog light grid at 75 % / 50 % of the game's cells per axis (not used while XFOG is set).",
     "Slightly softer fog shafts and glow. Applies now. Included in Extreme HQ."},
    {"Reflections at half size", "(XSSR)", "Screen-space reflections traced at half size (the game's SSR STANDARD path); 2 also halves the ray steps.",
     "Softer reflections on wet / shiny surfaces. Applies now. Included in Extreme HQ."},
    {"Render distance", "(RenderDistance)", "How far entities and grass are drawn (1.00 = the game). Lower hides distant detail. Characters keep the game distance.",
     "Draws distant props closer to the camera for smoother frame times. Applies now."},
    {"Particle amount", "(ParticleAmount)", "Hidden: now part of Particles (XPRT). Same level as that row.",
     "Kept for older ini files and remote control: setting it moves Particles to the nearest level."},
    {"Upscaler sharpening", "(XSHARP)", "FSR 3 sharpening strength (RCAS), overriding the game's FSR sharpness. Game = your FSR setting.",
     "Crisper image, more shimmer at high values. Applies now. Only with the game's FSR upscaler. Separate from the presets (use with Extreme)."},
    {"Show FPS counter", "", "Real fps (the game's frames) and, with frame gen, the displayed fps incl. generated frames.", "Overlay only. Applies now."},
    {"Show frame time", "", "Adds the real frame time (ms) to the counter.", "Overlay only. Applies now."},
    {"Show game speed", "", "Adds the game speed: 1.00x = real time, below 1 = the game runs slow.", "Overlay only. Applies now."},
    {"Move FPS counter", "(corner)", "Which screen corner the counter sits in. Top-left starts below the game's own health bars.", "Overlay only. Applies now. Save to ini keeps it."},
    {"FPS counter text size", "", "1.0 = 8x16 px letters (x2 at 4K). Whole numbers look sharpest.", "Overlay only. Applies now."},
    {"Frame generation (game setting)", "(FG)", "Shows the game's frame-generation setting. Change it in the game's Options.", "Status only."},
    {"Frame gen:", "", "Real fps (game thread) vs displayed fps (FSR presenter thread): running when displayed > 1.15x real.", "Status only."},
    {"Upscaler (game setting)", "", "The game's upscaler setting. FSR frame gen does not need the FSR upscaler.", "Status only."},
    {"Nudge counter right", "(offset X)", "Moves the counter away from its corner's left/right screen edge (pixels at 1080p).", "Overlay only. Applies now. A resets to 0."},
    {"Nudge counter down", "(offset Y)", "Moves the counter away from its corner's top/bottom edge (pixels at 1080p).", "Overlay only. Applies now. A resets to the corner default."},
    {"Game's own performance display", "", "Nioh 3's built-in fps overlay is compiled out of the retail game: no setting exists to toggle.", "Nothing to switch. The counter above is the mod's own."},
    {"Mod menu reminder (top-right)", "(PauseHint)", "The small 'Mod menu: F10 / Esc x3 / Start x3' note. Always, only while a game menu is open, or off. [Menu] OverlayKey (F11) flips it anytime.", "Overlay only. Applies now. Save to ini keeps it."},
    {"Optimizations page", "", "Page 1 keeps the picture the same. Page 2 can change how the game looks. Boss Matches, Training and Display Overlays are on the first screen. Left/Right or A switches.", "Menu only."},
    {"Skip load tip screen", "", "Presses Continue for you on the tip page when a load finishes. Tips still show while the game is loading.", "Off by default. Applies now; saved to the ini at once."},
    {"Job-thread limit (handhelds)", "(WorkerCap)", "Caps the job thread pools at N (try 10, then 8). Off on desktops.", "Picture unchanged. Applies at the next launch. Lowers CPU use on handhelds."},
    {"Keep 3 more pool threads", "(P12)", "Keeps 3 more pool threads on CPUs with <= 12 threads. Experimental.", "Picture unchanged. Applies at the next launch."},
    {"Freeze game while menu is open", "(FreezeGame)", "Stops game time while a mod menu page is open, only in a living boss fight (Boss Match, Training or an open-world boss with a health bar). With no boss alive the game keeps running.", "Picture unchanged. Applies now. Needs Nioh3Training. Overlays keep drawing. Released on close, hide and unload."},
    {"Sleeping limiter on Proton", "(L1)", "Install L1 under Wine/Proton too (Wine may not honour the timer).", "Picture unchanged. Applies at the next launch."},
    {"Sleeping FG presenter on Proton", "(F1)", "Install F1 under Wine/Proton too (same timer caveat as L1).", "Picture unchanged. Applies at the next launch."},
    {"Frame wait parks instead of spinning", "(FWP)", "The render thread sleeps on a timer while it waits for the frame, instead of spinning a core. Experimental.", "Picture unchanged. Applies at the next launch. Lowers CPU use where the frame wait spins; fps gain unproven."},
    {"Queue 1 more real frame", "(FgQueue)", "With the game's FSR frame generation on, the next real frame starts one frame earlier.", "Same picture. On by default. Applies at the next launch. Ally boss test: input lag 109 ms to 68 ms."},
    {"Save to ini", "", "Saves mod choices to Nioh3EngineFix.ini.", "Applies at the next launch."},
    {"Close menu", "", "Also: B / Esc / the menu key / the open gesture.", ""},
    {"World shading strength", "(VRS)", "Left/Right: Off, then 1 (weakest) to 6 (most fps, softest). 1-2 world surfaces only, 3 whole frame 2x2 with characters sharp, 4 the tested World shading, 5 2x2 on everything, 6 4x4 on everything. A: Off / 4.", "Default 2 (integrated GPUs and handhelds: 4). Saved when the menu closes; applies at the next launch. Requires hardware variable-rate shading."},
    {"Frame warp", "(FrameWarp)", "Re-aims FSR Frame Generation frames to your latest camera move to cut FG input latency (HUD stays sharp).", "Off by default. Applies now. Active automatically while FSR Frame Gen is ON; idle when FG is off."},
    {"Visibility (fainter)", "(ParticleVisibility)", "Effects drawn fainter and more see-through: 100 % (the game), 60, 35, 15 or 5 %. Same number of particles.",
     "For a cleaner screen in busy fights. Applies now (GPU particles: after one restart the first time). Uses the game's effect colour setting plus the GPU particle opacity. Needs Extra performance on."},
    {"Size (smaller)", "(ParticleSize)", "Sparks, embers, Ki and spell bits drawn smaller: 100 % (the game), 80, 60, 40 or 25 %. Same number of particles.",
     "For a cleaner screen in busy fights. Applies now once it was on at launch; the first time after one game restart. Mesh effects and trails keep their size."},
};
static_assert(sizeof(kItems) / sizeof(kItems[0]) == kCount, "every menu id needs a kItems row, in enum order");

struct OrderEnt {
    int id;
    const char* section;  // header drawn before this item (nullptr = none)
};
const OrderEnt kOrder[] = {
    {kPage, "Menu"},
    {kFps, "Display & overlay"}, {kFrameTime, nullptr}, {kSpeed, nullptr}, {kPos, nullptr}, {kOffX, nullptr}, {kOffY, nullptr},
    {kScale, nullptr}, {kHint, nullptr}, {kPerfNote, nullptr},
    {kFgState, "Frame generation"}, {kFg, nullptr}, {kUpscaler, nullptr},
    {kAutoCont, "Gameplay"}, {kPvis, nullptr}, {kPsize, nullptr},
    {kVrs, "Extra performance (changes the look)"}, {kEpPre, nullptr}, {kEp0, nullptr}, {kEp1, nullptr}, {kEp2, nullptr}, {kEp3, nullptr},
    {kEp4, nullptr}, {kEp5, nullptr}, {kEp6, nullptr}, {kEp7, nullptr}, {kEp8, nullptr}, {kEp9, nullptr}, {kEp10, nullptr},
    {kEp11, nullptr}, {kRd, nullptr}, {kPam, nullptr}, {kSharp, nullptr},
    {kVrr, "Performance fixes (safe)"}, {kHitStop, nullptr}, {kW3, nullptr}, {kW3Mode, nullptr}, {kR1, nullptr}, {kL1, nullptr}, {kF1, nullptr}, {kWk, nullptr},
    {kLat, nullptr}, {kFrameWarp, nullptr}, {kFreeze, nullptr}, {kGpu, nullptr},
    {kXW6, "Experimental (CPU, A/B live)"}, {kXGF, nullptr}, {kXIK, nullptr}, {kXED, nullptr}, {kXWL, nullptr}, {kXB, nullptr}, {kXPP, nullptr}, {kXFPC, nullptr}, {kXAABB, nullptr}, {kXM1, nullptr},
    {kXX1, nullptr}, {kXE1, nullptr}, {kXM2, nullptr}, {kXJ1, nullptr}, {kXS1, nullptr}, {kXWG, nullptr}, {kXTG, nullptr},
    {kXDS, nullptr}, {kXLK, nullptr}, {kXCP, nullptr}, {kXSPF, nullptr}, {kXMQ, nullptr}, {kXPT1, nullptr}, {kXDL, nullptr},
    {kXDQ, nullptr}, {kXP1E7, nullptr}, {kXMA, nullptr}, {kXBPO, nullptr}, {kXW1B, nullptr}, {kXRPA, nullptr}, {kXTR, nullptr},
    {kXAS, "Experimental (GPU, A/B live)"}, {kXPJH, nullptr}, {kXVSMA, nullptr}, {kXLPVR, nullptr}, {kXSKYR, nullptr},
    {kXFOGT, nullptr}, {kXCLDR, nullptr}, {kXRTP, "Experimental (CPU scheduling, A/B live)"}, {kXPCM, nullptr},
    {kGR2a, "Experimental (GPU, Proton)"}, {kGR2b, nullptr}, {kGR1, nullptr},
    {kXTS, "Diagnostics / logging"}, {kXWS, nullptr},
    {kWorkerCap, "Next launch (saved to the ini)"}, {kP12, nullptr}, {kL1Wine, nullptr}, {kFgWine, nullptr}, {kFwp, nullptr}, {kFgQueue, nullptr},
    {kSave, "Save & exit"}, {kClose, nullptr},
};
constexpr int kOrderN = (int)(sizeof(kOrder) / sizeof(kOrder[0]));
static_assert(kOrderN == (int)kCount, "every menu item must be in kOrder exactly once");
int OrderPos(int id) {
    for (int i = 0; i < kOrderN; ++i)
        if (kOrder[i].id == id) return i;
    return 0;
}

int g_sel = kPage;  // two-page menu (Layout=0) opens on the page switcher; grouped opens reset this
int g_page = 0;       // 0 = same picture, 1 = may change the look
bool g_dirty = false;
bool g_bootVrs = false, g_vrsEdited = false;
bool g_vrsFromHandheld = false;  // #150788: World shading turned on by picking Handheld (not on at boot)
vrsmenu::Values g_vrsVals;   // #79098: what the page shows and Save writes
bool g_vrsAdvanced = false;  // #79382 the raw rows stay hidden unless asked for, or the saved values are not a level
bool g_vrsPresetOn = false;  // the ON row's preset is the last edit, so Save also writes its motion key
int g_selectedEpPreset = -1;  // Only explicit preset picks change the startup half-rate choice.
int g_bootWorkerCap = 0, g_bootP12 = 0, g_bootL1Wine = 0, g_bootFgWine = 0, g_bootFwp = 0, g_bootFgQueue = 0;
// #169145 R1 / L1OnWine / FGOnWine may be -1 (auto by OS): Save writes -1 back while the row still shows what auto resolved to
bool g_r1Auto = false, g_l1WineAuto = false, g_fgWineAuto = false;
int g_r1AutoOn = 0, g_l1WineAutoVal = 0, g_fgWineAutoVal = 0;
int g_expIni0[kNumExp] = {};  // value at launch
bool g_expAuto[kNumExp] = {};  // ini held -1 (auto by OS) at launch
int g_latBoot = 0;
int g_expIni[kNumExp] = {};  // what Save writes for each experimental patch (live state when installed)

bool Visible(int id) {
    switch (id) {
        case kPage: return !g_cfg.layout;  // the two-page switcher is the Layout=0 menu; grouped pages hide it
        case kW3Mode: return g_host.wine && g_host.w3Enable && g_host.w3UseSleep;
        case kL1Wine:
        case kFgWine: return g_host.wine;
        case kPam: return false;  // merged into Particles (XPRT); the row stays for remote / ini compatibility
        case kFwp: return false;  // #188110: no-gain switch (Nov 14 PC2 + Main PC), hidden; [Patches] FWP stays a dev-only ini key
        case kFg: case kFgState: case kUpscaler: return g_anyb.engineSlots && g_host.base;  // engine slots: the overlay readouts (any DLC2 build)
        case kGpu: return gpuopt::GetState() != gpuopt::State::Off;
        case kGR2a: case kGR2b: case kGR1: return g_host.wine && gpuopt::GetState() != gpuopt::State::Off;
        default: return true;
    }
}

// status rows: shown, never selected
bool ReadOnly(int id) { return id == kFg || id == kFgState || id == kUpscaler; }

// Page 2 is only the rows whose text says the picture can change. Everything else stays on page 1.
bool LookChanging(int id) {
    return id == kVrs || id == kEpPre || IsEp(id) || id == kRd || id == kPam || id == kPvis || id == kPsize || id == kSharp || id == kFg || id == kFgState || id == kUpscaler ||
           id == kXLPVR || id == kXSKYR || id == kXFOGT || id == kXCLDR || id == kGR2b || id == kGR1;
}
const char* FlatPageName() { return g_page ? "2/2 may change the look" : "1/2 same picture"; }

// #34265: these leave Settings and live on the Gameplay / Overlays page (Layout=0). Layout=1 still files them under pDisplay.
// #37433: every non-performance row leaves Settings: frame-gen and upscaler status readouts, the input-to-screen and
// worker-wake diagnostics, and the loading-screen auto-click (#37423). Settings keeps only the performance fixes and their switches.
bool OverlayRow(int id) {
    return id == kFps || id == kFrameTime || id == kSpeed || id == kPos || id == kOffX || id == kOffY || id == kScale ||
           id == kHint || id == kPerfNote || id == kAutoCont || id == kFgState || id == kUpscaler || id == kXTS || id == kXWS;
}

// PS_FRAME_METER is index 7 in Nioh3Training. Its only menu row is Display Overlays > Frame meter settings.
constexpr int kFrameMeterWhat = 7;
constexpr int kKiWindowWhat = 21;  // PS_KI_WINDOW in Nioh3Training (#34558)
constexpr int kBossKiDrainWhat = 3;   // PS_BOSS_KI_DRAIN (#177741)
constexpr int kHoldKiBreakWhat = 11;  // PS_HOLD_KI_BREAK (#177741)
char g_bossKiNote[240] = "";
char g_holdKiNote[240] = "";
int (*g_pstGet)(int) = nullptr;
int (*g_pstSet)(int, int, int) = nullptr;
char g_frameMeterNote[200] = "Boss frame meter. Needs the Frame Meter mod.";
char g_kiWindowNote[220] = "Whole Ki window in dark blue on the player frame meter. The perfect Ki Pulse part (teal) always shows. Needs the Frame Meter mod.";
void ResolveFrameMeter() {
    if (g_pstGet && g_pstSet) return;
    static ULONGLONG tried = 0;
    if (tried && Now() - tried < 5000) return;
    tried = Now();
    const HMODULE m = CoreModule(L"Nioh3Training");
    if (!m) return;
    if (!g_pstGet) g_pstGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3Training_PracticeStatGet"));
    if (!g_pstSet) g_pstSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3Training_PracticeStatSet"));
}
// human 2026-12-19: the frame meter rows work without Training: Nioh3FrameMeter.dll answers them (it forwards to Training when Training
// is loaded, else its standalone meter host owns the [Practice] frame meter keys). Falls back to Training's exports (older FrameMeter).
int (*g_fmGet)(int) = nullptr;
int (*g_fmSet)(int, int, int) = nullptr;
void ResolveFrameMeterDll() {
    if (g_fmGet && g_fmSet) return;
    const HMODULE m = CoreModule(L"Nioh3FrameMeter");
    if (!m) return;
    g_fmGet = reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3FrameMeter_SettingGet"));
    g_fmSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(m, "Nioh3FrameMeter_SettingSet"));
    if (!g_fmGet || !g_fmSet) g_fmGet = nullptr, g_fmSet = nullptr;
}
int (*FmPsGetFn())(int) { ResolveFrameMeterDll(); return g_fmGet ? g_fmGet : g_pstGet; }
int (*FmPsSetFn())(int, int, int) { ResolveFrameMeterDll(); return g_fmSet ? g_fmSet : g_pstSet; }
int FrameMeterGet() {
    ResolveFrameMeter();
    return FmPsGetFn() ? FmPsGetFn()(kFrameMeterWhat) : -1;
}
void ChangeFrameMeter() {
    ResolveFrameMeter();
    if (!FmPsSetFn()) {
        snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), "Needs the Frame Meter mod (Mods page).");
        return;
    }
    const int v = FmPsSetFn()(kFrameMeterWhat, -1, 1);  // -1 flips; Training saves its own ini
    if (v < 0) snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), "Needs the Frame Meter mod (Mods page).");
    else snprintf(g_frameMeterNote, sizeof(g_frameMeterNote), v ? "Frame meter ON. Saved." : "Frame meter OFF. Saved.");
}
int KiWindowGet() {
    ResolveFrameMeter();
    return FmPsGetFn() ? FmPsGetFn()(kKiWindowWhat) : -1;
}
void ChangeKiWindow() {
    ResolveFrameMeter();
    if (!FmPsSetFn()) {
        snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), "Needs the Frame Meter mod (Mods page).");
        return;
    }
    const int v = FmPsSetFn()(kKiWindowWhat, -1, 1);
    if (v < 0) snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), "Needs the Frame Meter mod (Mods page).");
    else snprintf(g_kiWindowNote, sizeof(g_kiWindowNote), v ? "Ki window ON. Dark blue on the player frame meter. Saved."
                                                             : "Ki window OFF. The dark blue is hidden. Saved.");
}
// #38437: the rest of Training's frame-meter switches as rows of the "Frame meter settings" page (same PracticeStat flip as the
// Frame meter / Ki window rows; Training saves its own ini). kPsToggleN in menu_pages.h must match this table.
struct PsToggle { int what; const char* label; const char* note; };
const PsToggle kPsToggles[kPsToggleN] = {
    {10, "Player frame meter", "Second bar under the boss meter for your own attacks."},
    {22, "I-frame lane", "Own I-FR row under the PLAYER row showing only the i-frame cells in gold."},
    {23, "Player row", "Draw the PLAYER row. Off keeps the I-FR row."},
    {17, "Negative Ki meter", "Thin bar under a Training boss's Ki bar while its Ki is below 0. Off by default."},
    {18, "Colour key (legend)", "Show the KEY legend under the meter."},
    {19, "Readout line", "The top readout with the frame counts."},
    {20, "Ki lane", "Ki pulse / Ki debt lane on the meter."},
    {24, "Key: Startup", "Legend entry for startup frames."},
    {25, "Key: Active", "Legend entry for active frames."},
    {26, "Key: Recovery", "Legend entry for recovery frames."},
    {27, "Key: Unblockable", "Legend entry for unblockable moves."},
    {28, "Key: Grab", "Legend entry for grabs."},
    {29, "Key: Other", "Legend entries No hit / Pending / Empty."},
    {30, "Key: Timing", "Legend entries Action start / Total frames / Stun."},
    {31, "Key: Ki", "Legend entries Ki Pulse / Ki debt / Perfect."},
    {32, "Key: I-frames", "The four I-FR legend entries."},
};
char g_psNote[200] = "";
int PsGet(int what) {
    ResolveFrameMeter();
    return FmPsGetFn() ? FmPsGetFn()(what) : -1;
}
constexpr int kFrameMeterStyleWhat = 33; // append-only Training PracticeStat ABI
constexpr int kFrameMeterSizeWhat = 34;
void ChangeFrameMeterSize(int dir) {
    const int cur=PsGet(kFrameMeterSizeWhat);
    if(cur<0 || !FmPsSetFn()){snprintf(g_psNote,sizeof g_psNote,"Needs a newer Frame Meter mod.");return;}
    const int next=dir?std::clamp(cur+(dir>0?1:-1),0,2):(cur+1)%3;
    const int v=FmPsSetFn()(kFrameMeterSizeWhat,next,1);
    snprintf(g_psNote,sizeof g_psNote,v<0?"Could not change ring size.":"Ring size saved.");
}
// human #156704: whole-meter size and position (Training PracticeStat 38..40, same steps as Training's PstStep)
constexpr int kFrameMeterScaleWhat = 38, kFrameMeterXWhat = 39, kFrameMeterYWhat = 40;
int FrameMeterPlaceWhat(int id) { return id == kFrameMeterScaleRow ? kFrameMeterScaleWhat : id == kFrameMeterXRow ? kFrameMeterXWhat : id == kFrameMeterYRow ? kFrameMeterYWhat : -1; }
void ChangeFrameMeterPlace(int id, int dir) {
    const int what = FrameMeterPlaceWhat(id), cur = PsGet(what);
    if (what < 0 || !FmPsSetFn() || PsGet(kFrameMeterScaleWhat) <= 0) {  // an older Training answers -1 for ids past its PS_N; scale is never <= 0
        snprintf(g_psNote, sizeof g_psNote, "Needs a newer Frame Meter mod.");
        return;
    }
    const int v = FmPsSetFn()(what, PstStep(what, cur, dir), 1);
    snprintf(g_psNote, sizeof g_psNote, v < -1 ? "Could not change the frame meter." : "Saved.");
}
void FrameMeterPlaceText(int id, int v, char* out, size_t n) {
    if (id == kFrameMeterScaleRow) { if (v <= 0) snprintf(out, n, "needs newer Frame Meter"); else snprintf(out, n, "< %d%% >", v); return; }
    if (v < -1 || (v == -1 && PsGet(kFrameMeterScaleWhat) <= 0)) { snprintf(out, n, "needs newer Frame Meter"); return; }
    if (v < 0) snprintf(out, n, "< Auto >"); else snprintf(out, n, "< %d%% >", v);
}
void ChangeFrameMeterStyle(int dir) {
    const int cur = PsGet(kFrameMeterStyleWhat);
    if (cur < 0 || !FmPsSetFn()) {
        snprintf(g_psNote, sizeof(g_psNote), "Needs a newer Frame Meter mod.");
        return;
    }
    const int next = dir > 0 ? 1 : dir < 0 ? 0 : !cur;
    const int v = FmPsSetFn()(kFrameMeterStyleWhat, next, 1);
    snprintf(g_psNote, sizeof(g_psNote), v < 0 ? "Could not change frame meter style." :
        v ? "Ring style. Saved." : "Row style. Saved.");
}
// Global Display sky settings: owned by the standalone Mods/Weather/Nioh3Weather.dll (#38871, #204526: Training has no sky copy).
constexpr int kTimeOfDayWhat = 12, kWeatherWhat = 13;
char g_skyNote[200] = "";
// Nioh3Weather exports, resolved on first use (tests point these at a fake module).
int (*g_wxGet)(int) = nullptr;
int (*g_wxSet)(int, int, int) = nullptr;
void ResolveWeather() {
    if (g_wxGet && g_wxSet) return;
    const HMODULE wm = CoreModule(L"Nioh3Weather");
    if (!wm) return;
    g_wxGet = reinterpret_cast<int (*)(int)>(GetProcAddress(wm, "Nioh3Weather_Get"));
    g_wxSet = reinterpret_cast<int (*)(int, int, int)>(GetProcAddress(wm, "Nioh3Weather_Set"));
}
// -1 = no Weather module (Training no longer applies a sky), -2 = Weather is loaded but could not hook this game version
// (nothing applied, nothing saved).
int SkyGet(int what) {
    ResolveWeather();
    return g_wxGet ? g_wxGet(what) : -1;
}
int SkySet(int what, int value, int persist) {
    ResolveWeather();
    return g_wxSet ? g_wxSet(what, value, persist) : -1;
}
void SkyValueText(int id, int value, char* text, size_t cap) {
    if (value == -2) { snprintf(text, cap, "off: game version"); return; }
    if (value < 0) { snprintf(text, cap, "needs Weather"); return; }
    if (!value) { snprintf(text, cap, "Stock"); return; }
    if (id == kTimeOfDayRow) {
        const int minutes = (std::min(value, 48) - 1) * 30;
        const int hour = minutes / 60;
        snprintf(text, cap, "%d:%02d %s", hour % 12 ? hour % 12 : 12, minutes % 60, hour < 12 ? "am" : "pm");
    } else {
        static const char* const names[] = {"Stock", "Clear", "Overcast", "Rain", "Storm", "Snow"};
        snprintf(text, cap, "%s", names[std::min(value, 5)]);
    }
}
void ChangeSky(int id, int dir) {
    const int what = id == kTimeOfDayRow ? kTimeOfDayWhat : kWeatherWhat;
    const int cur = SkyGet(what);
    if (cur == -2) { snprintf(g_skyNote, sizeof(g_skyNote), "Weather & Time of Day could not hook this game version; the sky is not changed. See the Report."); return; }
    if (cur < 0) { snprintf(g_skyNote, sizeof(g_skyNote), "Needs the Weather & Time of Day module (Mods/Weather)."); return; }
    // Left/right select; A/Enter restores the area's own authored sky.
    const int next = dir ? std::clamp(cur + (dir > 0 ? 1 : -1), 0, id == kTimeOfDayRow ? 48 : 5) : 0;
    if (next == cur) return;
    const int value = SkySet(what, next, 1);
    if (value < 0) { snprintf(g_skyNote, sizeof(g_skyNote), "Could not change this sky setting."); return; }
    char text[32]; SkyValueText(id, value, text, sizeof(text));
    snprintf(g_skyNote, sizeof(g_skyNote), "%s: %s. Saved.", id == kTimeOfDayRow ? "Time of day" : "Weather", text);
}
// human #128100: 'Player log' row = [Record] PlayerLog + PlayerClock together. TASK #197465: own mod Nioh3PlayerLog.dll (Nioh3PlayerLog_Get / _Set).
char g_plogNote[200] = "";
int PlayerLogGet() {
    const HMODULE m = CoreModule(L"Nioh3PlayerLog");
    const auto f = m ? reinterpret_cast<int (*)()>(GetProcAddress(m, "Nioh3PlayerLog_Get")) : nullptr;
    return f ? f() : -1;
}
void ChangeBossKiDrain(int dir) {  // #177741: same steps as Training's Boss Ki drain (PstStep). A leaves the rate.
    ResolveFrameMeter();
    const int cur = g_pstGet ? g_pstGet(kBossKiDrainWhat) : -1;
    if (cur < 0 || !g_pstSet) { snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Needs Nioh3Training."); return; }
    const int next = PstStep(kBossKiDrainWhat, cur, dir);
    if (next == cur) return;
    const int v = g_pstSet(kBossKiDrainWhat, next, 1);
    if (v < 0) snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Could not change Boss Ki drain.");
    else if (!v) snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Boss Ki drain OFF. Saved. A Boss Match does not use it.");
    else snprintf(g_bossKiNote, sizeof(g_bossKiNote), "Boss Ki drain %d Ki / s. Saved. A Boss Match does not use it.", v);
}
void ChangeHoldKiBreak(int dir) {  // #177741: A flips, Right = ON, Left = OFF. Training PracticeStat 11.
    ResolveFrameMeter();
    if (!g_pstSet) { snprintf(g_holdKiNote, sizeof(g_holdKiNote), "Needs Nioh3Training."); return; }
    const int v = g_pstSet(kHoldKiBreakWhat, dir > 0 ? 1 : dir < 0 ? 0 : -1, 1);
    if (v < 0) snprintf(g_holdKiNote, sizeof(g_holdKiNote), "Needs Nioh3Training.");
    else snprintf(g_holdKiNote, sizeof(g_holdKiNote), v
        ? "Hold Ki break ON. A broken boss stays broken until this is off. Saved. A Boss Match does not use it."
        : "Hold Ki break OFF. A broken boss recovers again. Saved. A Boss Match does not use it.");
}
void ChangePlayerLog(int dir) {  // A flips, Right = ON, Left = OFF
    const HMODULE m = CoreModule(L"Nioh3PlayerLog");
    const auto f = m ? reinterpret_cast<int (*)(int)>(GetProcAddress(m, "Nioh3PlayerLog_Set")) : nullptr;
    const int v = f ? f(dir > 0 ? 1 : dir < 0 ? 0 : -1) : -1;
    if (v < 0) snprintf(g_plogNote, sizeof(g_plogNote), "Needs the Player Log mod (Mods tab).");
    else snprintf(g_plogNote, sizeof(g_plogNote), v ? "Player log ON: writing Nioh3PlayerLog.txt in the game folder now. Saved." : "Player log OFF. Saved.");
    if (g_log) g_log("MENU: Player log -> %d (#128100)", v);
}
void ChangePs(int index) {
    ResolveFrameMeter();
    const PsToggle& t = kPsToggles[index];
    const int v = FmPsSetFn() ? FmPsSetFn()(t.what, -1, 1) : -1;
    if (v < 0) snprintf(g_psNote, sizeof(g_psNote), "Needs the Frame Meter mod (Mods page).");
    else snprintf(g_psNote, sizeof(g_psNote), "%s %s. Saved.", t.label, v ? "ON" : "OFF");
}
// 'All frame rows' / 'All key indicators' masters (were Practice hub rows, human #38180): same Training settings
// as the Practice masters were. State 1 = all ON, 0 = all OFF, 2 = mixed, -1 = Training missing or too old.
constexpr int kPsRowSet[] = {10, 23, 22};  // player meter, Player row, I-frame lane. Not 7 (boss meter = the frame meter's on/off, Mods page only, human 2026-12-19)
constexpr int kPsKeySet[] = {18, 24, 25, 26, 27, 28, 29, 30, 31, 32};  // legend + every KEY entry group
int PsMasterState(bool keys) {
    const int* set = keys ? kPsKeySet : kPsRowSet;
    const int n = keys ? (int)(sizeof(kPsKeySet) / sizeof(*kPsKeySet)) : (int)(sizeof(kPsRowSet) / sizeof(*kPsRowSet));
    int on = 0, off = 0;
    for (int i = 0; i < n; ++i) { const int v = PsGet(set[i]); if (v < 0) return -1; (v ? on : off)++; }
    return !off ? 1 : !on ? 0 : 2;
}
void ChangePsMaster(bool keys, int dir) {
    const int st = PsMasterState(keys);
    if (st < 0 || !FmPsSetFn()) { snprintf(g_psNote, sizeof(g_psNote), "Needs a newer Frame Meter mod."); return; }
    const int want = dir > 0 ? 1 : dir < 0 ? 0 : st == 1 ? 0 : 1;
    const int* set = keys ? kPsKeySet : kPsRowSet;
    const int n = keys ? (int)(sizeof(kPsKeySet) / sizeof(*kPsKeySet)) : (int)(sizeof(kPsRowSet) / sizeof(*kPsRowSet));
    for (int i = 0; i < n; ++i) FmPsSetFn()(set[i], want, 1);
    snprintf(g_psNote, sizeof(g_psNote), keys ? "All key indicators %s (the KEY under the meter and every entry). Saved."
                                              : "All frame rows %s (player, i-frames). Saved.", want ? "ON" : "OFF");
}

// #38437 / human #43461: snapshot, then open the report folder and the website.
char g_reportNote[300] = "A: save a snapshot, open its folder, and open the report website.";
void DoReport() {
    char path[520] = {};
    const bool ok = crashreport::Snapshot(path, sizeof(path));
    const bool clip = crashreport::CopyReportUrl();
    crashreport::OpenReportUrl();
    // Wine's Explorer covers the game. Same rule as the Update row: no folder window under Wine/Proton.
    const bool wine = updatecheck::RunningUnderWine();
    if (!wine) crashreport::OpenReportFolder(ok ? path : nullptr);
    if (ok && wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened %s. Folder skipped under Wine/Proton%s", path, crashreport::ReportUrl(), clip ? "." : " (clipboard failed).");
    else if (ok)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened the folder and %s%s", path, crashreport::ReportUrl(), clip ? "." : " (clipboard failed).");
    else if (wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened %s. Folder skipped under Wine/Proton.", crashreport::ReportUrl());
    else
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened the folder and %s.", crashreport::ReportUrl());
    MLOG("Report row: %s", g_reportNote);
}

// human #45507: 'Reverse Mods' row = 'Restore Vanilla Game.cmd' from inside the game. Renames the loader and the .asi files
// to *.mod-off (saves and ini files stay), so the NEXT start is the normal game. Windows and Wine both allow renaming a
// loaded module; this session keeps the mod until the game closes. Pressing it again while the mod is off puts it back.
namespace reversemods {
const wchar_t* const kFiles[] = {L"dinput8.dll", L"Nioh3EngineFix.asi", L"Nioh3BossRematch.asi", L"Nioh3Training.asi", L"Mods\\CamKi\\Nioh3CamKiProbe.dll", L"Nioh3CamKiProbe.asi"};
inline bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
inline std::wstring GameDir() {
    wchar_t exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe, n);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1);
}
// The mod counts as off when the loader is parked and not present.
inline bool IsOff(const std::wstring& dir) { return !Exists(dir + kFiles[0]) && Exists(dir + kFiles[0] + L".mod-off"); }
// off=true parks every present file, off=false brings every parked file back. Returns files moved, or -1 after undoing a
// partial move (a target already there, or a rename refused), so the folder is never left half on / half off.
inline int Move(const std::wstring& dir, bool off) {
    int moved = 0; const wchar_t* done[sizeof(kFiles) / sizeof(kFiles[0])] = {};
    for (const wchar_t* f : kFiles) {
        const std::wstring on = dir + f, parked = on + L".mod-off";
        const std::wstring& from = off ? on : parked; const std::wstring& to = off ? parked : on;
        if (!Exists(from)) continue;
        if (Exists(to) || !MoveFileExW(from.c_str(), to.c_str(), 0)) {
            for (int i = moved - 1; i >= 0; --i) {
                const std::wstring a = dir + done[i], b = a + L".mod-off";
                MoveFileExW(off ? b.c_str() : a.c_str(), off ? a.c_str() : b.c_str(), 0);
            }
            return -1;
        }
        done[moved++] = f;
    }
    return moved;
}
}  // namespace reversemods
#include "modtabs.h"  // TASK #197309: needs reversemods::GameDir
#include "hotkeys.h"  // Active Hotkeys tab across built-in and installed mods
#include "outfits.h"  // Outfits tab (outfit mods Mod Forge turned on)
static_assert(kOutfitRowMax == outfits::kMaxOutfits, "one menu row per outfit");
static_assert(kOutfitSecMax == outfits::kSections, "one header row per Outfits section");
// Outfits tab row id <-> layout entry (outfits::BuildLayout)
static int OutfitEntryId(const outfits::Entry& e) {
    using namespace outfits;
    switch (e.kind) {
        case kEntHeader: return kOutfitSecFirst + e.sec;
        case kEntSet: return kOutfitRowFirst + e.outfit;
        case kEntAllOriginal: return kOutfitOrigRow;
        case kEntPiece: return kOutfitPieceFirst + (e.sec - 1) * kOutfitRowMax + e.outfit;
        case kEntSlotOriginal: return kOutfitSlotOrigFirst + e.sec - 1;
        case kEntOther: return kOutfitPieceFirst + 5 * kOutfitRowMax + e.outfit;
    }
    return kOutfitsTabRow;
}
static int OutfitSection(int id) {  // the section a row of the tab is in (-1 = not one)
    if (id >= kOutfitSecFirst && id < kOutfitSecFirst + kOutfitSecMax) return id - kOutfitSecFirst;
    if (id == kOutfitOrigRow || (id >= kOutfitRowFirst && id < kOutfitRowFirst + kOutfitRowMax)) return outfits::kSecSets;
    if (id >= kOutfitSlotOrigFirst && id < kOutfitSlotOrigFirst + 5) return 1 + id - kOutfitSlotOrigFirst;
    if (id >= kOutfitPieceFirst && id < kOutfitPieceFirst + kOutfitPieceMax) return 1 + (id - kOutfitPieceFirst) / kOutfitRowMax;
    return -1;
}
// The menu body draws at most 128 rows: when every section open would not fit, only the section holding the selection
// stays open (the others show their header), so a long list never loses the selected row.
constexpr int kOutfitRowBudget = 110;
static int OutfitRows(int* ids, int cap) {
    using namespace outfits;
    Entry e[kSections + kOutfitPieceMax + kOutfitRowMax + 8];
    const int ecap = (int)(sizeof e / sizeof e[0]);
    const int oc = g_count < kOutfitRowMax ? g_count : kOutfitRowMax;
    int k = BuildLayout(g_list, oc, g_collapsed, e, ecap);
    if (k > kOutfitRowBudget) {
        const int keep = OutfitSection(g_sel);
        bool fold[kSections];
        for (int i = 0; i < kSections; ++i) fold[i] = g_collapsed[i] || i != keep;
        k = BuildLayout(g_list, oc, fold, e, ecap);
    }
    int n = 0;
    for (int i = 0; i < k && n < cap; ++i) ids[n++] = OutfitEntryId(e[i]);
    return n;
}
char g_reverseNote[200] = "A twice: mod OFF from the next start. Saves stay.";
uint64_t g_reverseConfirmAt = 0;
std::wstring g_reverseDir;  // tests point this at a temp folder; empty = the game folder
void DoReverseMods(uint64_t now) {
    const std::wstring dir = g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir;
    const bool off = !reversemods::IsOff(dir);
    if (!g_reverseConfirmAt || now - g_reverseConfirmAt > 5000) {
        g_reverseConfirmAt = now ? now : 1;
        snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", off ? "Press A again: mod OFF from the next start."
                                                                 : "Press A again: mod back ON from the next start.");
        return;
    }
    g_reverseConfirmAt = 0;
    const int moved = reversemods::Move(dir, off);
    if (moved < 0) snprintf(g_reverseNote, sizeof(g_reverseNote), "Rename failed, nothing changed. Use '%s' instead.", off ? "Restore Vanilla Game" : "Put the mod back");
    else if (off) snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is OFF from the next start. A twice here: back ON."
                                                                           : "No mod files found to turn off.");
    else snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is back ON from the next start." : "No parked mod files found.");
    MLOG("Reverse Mods row: %s (%d files)", off ? "off" : "on", moved);
}

int HideHudSettingRow() {  // #44871: Display Overlays row for [Menu] HideGameHud
    for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "HideGameHud")) return kSettingRow + i;
    return -1;
}
bool IsInputDisplayKey(const char* key) { return key && (strncmp(key, "InputDisplay", 12) == 0 || strcmp(key, "PadDebug") == 0); }  // #98294 pad debug lives on Input display
int PadDebugSettingRow() {
    for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "PadDebug")) return kSettingRow + i;
    return -1;
}
// [Debug] AssetLog catalog row ("Asset loading log"): also on the Report tab, the only place it shows in Layout 0
int AssetLogSettingRow() {
    for (int i = 0; i < kConfigN; ++i)
        if (!strcmp(kConfigSettings[i].section, "Debug") && !strcmp(kConfigSettings[i].key, "AssetLog")) return kSettingRow + i;
    return -1;
}
bool IsControllerOnlyKey(const char* key) { return key && (strncmp(key, "ControllerDisplay", 17) == 0 || strcmp(key, "ButtonStyle") == 0); }
// #109970: the loading fixes (catalog rows, next launch) also live on Settings > CPU in layout 0, where catalog pages are not reachable
bool IsLoadFixKey(const char* key) {
    return key && (strcmp(key, "PollFix") == 0 || strcmp(key, "RC") == 0 || strcmp(key, "Inflate") == 0 || strcmp(key, "FileLinger") == 0 || strcmp(key, "LW") == 0 ||
                   strcmp(key, "MLM") == 0 || strcmp(key, "TSQ") == 0 || strcmp(key, "TSM") == 0 || strcmp(key, "UTM") == 0 ||
                   strcmp(key, "WF") == 0 || strcmp(key, "J2") == 0 || strcmp(key, "SFA") == 0 || strcmp(key, "SFB") == 0 ||
                   strcmp(key, "LRL") == 0 || strcmp(key, "OPF") == 0 || strcmp(key, "OBJN") == 0 || strcmp(key, "MeshletCap") == 0 || strcmp(key, "HybridPin") == 0);
}
bool IsGpuOptKey(const char* key) { return key && (strcmp(key, "DXB") == 0 || strcmp(key, "GpuUploadHeap") == 0); }
// #121260: the held attack fix row also lives on Settings > Game in layout 0, where the General catalog page is not reachable
bool IsGameFixKey(const char* section, const char* key) {
    if (!section || !key) return false;
    if (!strcmp(section, "Menu")) return !strcmp(key, "GameMenuRepeat") || !strcmp(key, "GameMenuRepeatSpeed");  // #137071
    return strcmp(section, "General") == 0 && (!strcmp(key, "HoldKeyGap") || !strcmp(key, "AiStepReal") || !strcmp(key, "AiApproachReal") || !strcmp(key, "AiClock120") || !strcmp(key, "FullRate120"));  // #177741 Game toggles; #196781 AiApproachReal; GH #333 AiClock120 (was only on the General catalog page, unreachable in Layout 0)
}
// Settings sub-page of a performance row (layout 0): CPU / GPU / Game / Frame Gen; -1 = not a Settings row
int SetGroup(int id) {
    if (id == kF1 || id == kFgWine || id == kFgQueue || id == kFg || id == kFgState || id == kUpscaler) return pFrameGen;  // #38461: frame-gen rows live only in Settings > Frame Gen
    if (id == kEpPre || id == kPvis || id == kPsize || id == kEp0 + extraperf::kParticles) return -1;  // particle rows: QoL & Visuals > Particles only  // kPvis: QoL & Visuals only. #43269: preset is the first row of Optimizations, not a row inside GPU
    if (id == kRd || id == kPam || id == kSharp) return pSGpu;  // #67225 / #67772: with the other look rows, not on the camera page
    if (id == kVrr || id == kHitStop || id == kLat || id == kFrameWarp || id == kWorkerCap || id == kP12 || id == kFreeze) return pSGame;
    if (id == kEp9 || OverlayRow(id) || id == kPage || id == kSave || id == kClose || id == kL1Wine || id == kFwp) return (id == kL1Wine || id == kFwp) ? pSCpu : -1;
    const int sp = SettingsPage(id);
    if (id == kGpu || sp == pGpu || sp == pProton || sp == pExtra) return pSGpu;
    if (sp == pCpu || sp == pScheduling || sp == pSafe) return pSCpu;
    return -1;
}

std::string g_saveName;int g_saveConfirm=0;uint64_t g_saveConfirmAt=0;
// human #150388 / TASK #150390: Patch notes tab. The player's own report references (Nioh3Reports\reports.log beside the mod) are read
// when the tab opens, so a release that answers one of them says "YOUR report".
std::vector<std::string> g_patchOwn;
constexpr size_t kPatchCols = 54;  // panel is 58 columns; "> " prefix + 2 spare
void LoadPatchOwnRefs() {
    g_patchOwn = patchnotes::ParseOwnRefs(reportsend::ReadOwnLog());  // reportsend owns reports.log (#150889)
}
std::vector<patchnotes::Line> PatchLines() {
    if (g_patchRel < 0 || g_patchRel >= patchnotes::kReleaseN) return {};
    std::vector<patchnotes::Line> v = patchnotes::Lines(patchnotes::kReleases[g_patchRel], g_patchOwn, kPatchCols);
    if (v.size() > (size_t)kPatchLineMax) v.resize(kPatchLineMax);
    return v;
}
// human 2026-12-19 "the mods page is the source of the mods being on": Style / DPS / Frame Meter have no other on/off. Their Mods page row
// writes [Mods] (next start, the key Mod Forge writes) and, when the DLL is loaded this session, applies at once through its SetOn export
// (shared/meter_onoff_abi.h). Not loaded = "not loaded": turn it on in Mod Forge (or here) and restart.
const wchar_t* MeterModuleOf(const std::string& modsKey) {
    const std::string k = n3m::Lower(modsKey);
    return k == "stylemeter" ? L"Nioh3StyleMeter" : k == "dpsmeter" ? L"Nioh3DpsMeter" : k == "framemeter" ? L"Nioh3FrameMeter" : nullptr;
}
const char* MeterSetOnExport(const std::string& modsKey) {
    const std::string k = n3m::Lower(modsKey);
    return k == "stylemeter" ? "Nioh3StyleMeter_SetOn" : k == "dpsmeter" ? "Nioh3DpsMeter_SetOn" : k == "framemeter" ? "Nioh3FrameMeter_SetOn" : nullptr;
}
bool MeterModsRow(int i) { return i >= 0 && i < (int)modtabs::g_names.size() && MeterModuleOf(modtabs::g_names[i]) != nullptr; }
bool MeterLoaded(int i) { return MeterModsRow(i) && CoreModule(MeterModuleOf(modtabs::g_names[i])) != nullptr; }
// want: 1 / 0 / -1 flip / -2 query. -1 = not loaded or no export (an older meter DLL: it applies at the next start).
int MeterSetOn(int i, int want) {
    if (!MeterLoaded(i)) return -1;
    const HMODULE m = CoreModule(MeterModuleOf(modtabs::g_names[i]));
    const auto f = m ? reinterpret_cast<N3MeterSetOnFn>(GetProcAddress(m, MeterSetOnExport(modtabs::g_names[i]))) : nullptr;
    return f ? f(want) : -1;
}
// Mods page A / Left / Right on row i: [Mods] as for every mod, then the live switch of a loaded meter.
void ModsRowToggle(int i, int dir) {
    modtabs::ToggleOn(i, dir);
    CoreModsChanged();  // v3 Core: flips the live flag now (a module exporting Nioh3Mod_SetEnabled applies it at once)
    if (!MeterModsRow(i) || i >= (int)modtabs::g_on.size()) return;
    const int want = modtabs::g_on[i] ? 1 : 0;
    if (!MeterLoaded(i)) {
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s is not loaded this session. %s at the next start ([Mods] %s=%d, same as Mod Forge).",
                 modtabs::Disp(i), want ? "It loads" : "It stays off", modtabs::g_names[i].c_str(), want);
        return;
    }
    const int v = MeterSetOn(i, want);
    if (v < 0) snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s %s at the next start ([Mods] %s=%d). Restart the game to apply.",
                        modtabs::Disp(i), want ? "is on" : "stays off", modtabs::g_names[i].c_str(), want);
    else snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s %s now. Saved ([Mods] %s=%d, same as Mod Forge).",
                  modtabs::Disp(i), v ? "on" : "off", modtabs::g_names[i].c_str(), want);
    MLOG("mod tabs: %s live %d -> %d", modtabs::g_names[i].c_str(), want, v);
}
bool HostedModLoaded(int id) {
    if (!g_rematchSession.load()) return false;
    if (id == kStyleRow) return CoreModule(L"Nioh3StyleMeter") != nullptr;
    if (id == kSoulCoresRow) return CoreModule(L"Nioh3SoulCores") != nullptr;
    if (id == kWeaponsRow) return CoreModule(L"Nioh3ExtraWeapons") != nullptr;
    return false;
}
bool ModTabSupersededByHosted(int tabIdx) {
    if (tabIdx < 0 || tabIdx >= modtabs::TabCount()) return false;
    const std::string l = n3m::Lower(modtabs::g_tabs[tabIdx].m.name);
    if (l == "stylemeter" && HostedModLoaded(kStyleRow)) return true;
    if (l == "extraweapons" && HostedModLoaded(kWeaponsRow)) return true;
    return false;
}
int PageRowsBody(int* out, bool selectable) {
    int n = 0;
    auto add = [&](int id) { out[n++] = id; };
    if (g_pages.page == pPatchNotes) {
        for (int i = 0; i < patchnotes::kReleaseN; ++i) add(kPatchRelFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pModsList) {  // Unified Mods hub: live Mod Settings sub-menus first, then grouped Pack/SubPack toggles
        for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
            if (!ModTabSupersededByHosted(i)) add(kModTabFirst + i);
        for (int i = 0; i < (int)modtabs::g_names.size() && i < kModsOnMax; ++i) add(kModsOnFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pModPage) {
        if (g_modTab >= 0 && g_modTab < modtabs::TabCount())
            for (int i = 0; i < (int)modtabs::g_tabs[g_modTab].m.rows.size() && i < kModItemMax; ++i) {
                if (selectable && modtabs::IsAutoHeader(g_modTab, i)) continue;
                add(kModItemFirst + i);
            }
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pMenuLayout) {  // Dedicated 'Mod Menu' tab: live width, dock side, X/Y position, height, scale, icons
        add(kMenuDockRow);
        add(kMenuWidthRow);
        add(kMenuHeightRow);
        add(kMenuPosXRow);
        add(kMenuPosYRow);
        for (int i = 0; i < kConfigN; ++i)
            if (!strcmp(kConfigSettings[i].section, "Menu") &&
                (!strcmp(kConfigSettings[i].key, "Scale") || !strcmp(kConfigSettings[i].key, "ButtonStyle")))
                add(kSettingRow + i);
        add(kHint);
        add(kFreeze);
        add(kMenuResetRow);
        {   // Top tabs: order and visibility ([Menu] TabOrder / TabHidden)
            const int tn = TopTabCount();
            for (int i = 0; i < tn && i < kTabOrderRowMax; ++i) add(kTabOrderRowFirst + i);
            add(kTabOrderResetRow);
        }
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pQolGeneral) {  // QoL & Visuals -> QoL sub-tab (mirrors Mod Forge QoL & Visuals features)
        for (int i = 0; i < kConfigN; ++i)
            if (!strcmp(kConfigSettings[i].section, "Menu") &&
                (!strcmp(kConfigSettings[i].key, "GameMenuRepeat") || !strcmp(kConfigSettings[i].key, "GameMenuRepeatSpeed") ||
                 !strcmp(kConfigSettings[i].key, "HideOverlaysInGameMenus")))
                add(kSettingRow + i);
        if (Visible(kAutoCont)) add(kAutoCont);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pQolParticles) {  // QoL & Visuals -> Particles: every particle setting in one place
        if (Visible(kEp0 + extraperf::kParticles)) add(kEp0 + extraperf::kParticles);  // the level a preset chose shows here
        if (Visible(kPvis)) add(kPvis);
        if (Visible(kPsize)) add(kPsize);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pReportTab) {  // Dedicated 'Report' tab: feedback, telemetry opt-in, updates, vanilla toggle
        add(kReportRow);
        if (AssetLogSettingRow() >= 0) add(AssetLogSettingRow());  // [Debug] AssetLog next to Report: turn on, play to a slow load, Report
        add(kShareDataRow);
        add(kUpdatePageRow);
        add(kReverseModsRow);
        add(kCloseTopRow);
        return n;
    }
    if (g_pages.page == pHotkeys) {  // Dedicated 'Hotkeys' tab: active keybinds grouped by mod
        const int hc = hotkeys::Count();
        for (int i = 0; i < hc && i < kHotkeyRowMax; ++i) add(kHotkeyRowFirst + i);
        if (!hc) add(kHotkeysTabRow);  // empty-state placeholder row so selection always has a valid target
        return n;
    }
    if (g_pages.page == pOutfits) {  // Dedicated 'Outfits' tab: outfit mods Mod Forge turned on + Original look
        if (outfits::g_count) {  // Full sets, then Head / Body / Arms / Waist / Legs pieces, then Other
            int ids[kOutfitSecMax + kOutfitPieceMax + kOutfitRowMax + 8];
            const int k = OutfitRows(ids, (int)(sizeof ids / sizeof ids[0]));
            for (int i = 0; i < k; ++i) add(ids[i]);
        } else add(kOutfitsTabRow);  // empty-state row
        return n;
    }
    if (g_pages.page == pPatchRelease) {
        const int lines = (int)PatchLines().size();
        for (int i = 0; i < lines; ++i) add(kPatchLineFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pVrsTune) {
        add(kVrsRowFirst + vrsmenu::kRowStrength);  // #150941 first: the one slider
        add(kVrsRowFirst + vrsmenu::kRowLevel);
        add(kVrsRowFirst + vrsmenu::kRowAdvanced);
        if (g_vrsAdvanced) for (int i = vrsmenu::kRowAdvanced + 1; i < vrsmenu::kRowReset; ++i) add(kVrsRowFirst + i);
        add(kVrsRowFirst + vrsmenu::kRowReset);
        add(kBackRow);
        return n;
    }
    if(g_pages.page==pSaveFiles||g_pages.page==pSaveActions){
        if(savefiles::Pending())add(kSaveCancelRow);
        else if(savefiles::Allowed()){
            if(g_pages.page==pSaveFiles){
                for(int i=0;i<savefiles::SlotCount();++i)add(kSaveNamedFirst+i);
                add(kSaveBackupRow);add(kSaveRefreshRow);add(kSaveOpenRow);
            }else if(!g_saveName.empty()){add(kSaveSwitchRow);if(savefiles::LiveAvailable())add(kSaveLiveRow);}
        }
        add(kBackRow);return n;
    }
    if (!g_cfg.layout) {
        // #38437 first screen: Boss Matches, Practice, Display Overlays, Camera settings, Settings, Close.
        const int pg = g_pages.page;
        if (pg == pSettings) {  // #43269: preset first, then the CPU / GPU / Game / Frame Gen groups
            if (Visible(kEpPre)) add(kEpPre);
            for (int p : {pSCpu, pSGpu, pSGame, pFrameGen}) add(kPageRow + p);
            add(kSave);
            add(kBackRow);
            return n;
        }
        if (pg == pSCpu || pg == pSGpu || pg == pSGame || pg == pFrameGen) {
            for (const auto& row : kOrder)
                if (SetGroup(row.id) == pg && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
                    add(row.id);
                    // #79450 no values page: the switch alone, On = All + 2x2 with characters and skinned models sharp
                }
            if (pg == pSCpu)
                for (int i = 0; i < kConfigN; ++i)
                    if (!strcmp(kConfigSettings[i].section, "Patches") && IsLoadFixKey(kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGpu)
                for (int i = 0; i < kConfigN; ++i)
                    if (!strcmp(kConfigSettings[i].section, "Patches") && IsGpuOptKey(kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGame)
                for (int i = 0; i < kConfigN; ++i)
                    if (IsGameFixKey(kConfigSettings[i].section, kConfigSettings[i].key)) add(kSettingRow + i);
            if (pg == pSGame) {  // #177741: same Game page as the Boss Ki fix and full 120 toggles
                add(kBossKiDrainRow);
                add(kHoldKiBreakRow);
                add(kPlayerLogRow);  // human #128100
            }
            add(kBackRow);
            return n;
        }
        if (pg == pDisplay) {
            for (int p : {pOvController, pOvFrameMeter, pOvInput, pOvFps}) add(kPageRow + p);
            if (!CoreModule(L"Nioh3Weather")) { add(kTimeOfDayRow); add(kWeatherRow); }  // Standalone Weather & Sky owns its own tab when loaded
            add(kPageRow + pOvLook);  // Color filter submenu (preset + saturation/contrast/brightness/warmth/sharpening)
            if (HideHudSettingRow() >= 0) add(kPageRow + pOvHud);  // one 'Game HUD >' row; the master + per-part rows live on that page
            for (int i = 0; i < kConfigN; ++i) if (!strcmp(kConfigSettings[i].key, "HideOverlaysInGameMenus")) add(kSettingRow + i);  // human #156704
            if (Visible(kAutoCont)) add(kAutoCont);
            add(kBackRow);
            return n;
        }
        if (pg == pOvLook) {  // Color filter submenu: preset + 5 tuning sliders
            for (int i = 0; i < kLookRowN; ++i) add(kLookRowFirst + i);
            add(kBackRow);
            return n;
        }
        if (pg == pOvHud) {  // master 'Hide game HUD' on top, then the per-element rows (#44877, hudhide::kElems, catalog order)
            if (HideHudSettingRow() >= 0) add(HideHudSettingRow());
            for (int i = 0; i < kConfigN; ++i)
                if (hudhide::ElemIndex(kConfigSettings[i].key) >= 0) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        if (pg == pOvFps) {
            for (const auto& row : kOrder) {
                if (!OverlayRow(row.id) || row.id == kAutoCont || SetGroup(row.id) == pFrameGen || !Visible(row.id)) continue;
                if (selectable && ReadOnly(row.id)) continue;
                add(row.id);
            }
            add(kBackRow);
            return n;
        }
        if (pg == pOvFrameMeter) {  // human 2026-12-19: no 'Frame meter' on/off row: the Mods page ([Mods] FrameMeter) is the only switch
            add(kFrameMeterStyleRow);
            add(kFrameMeterSizeRow);
            add(kFrameMeterScaleRow);
            add(kFrameMeterXRow);
            add(kFrameMeterYRow);
            add(kPsAllRowsRow);
            add(kKiWindowRow);
            for (int i = 0; i < kPsToggleN; ++i) {
                if (i == 7) add(kPsAllKeysRow);  // before 'Key: Startup' (kPsToggles[7])
                add(kPsRowFirst + i);
            }
            add(kBackRow);
            return n;
        }
        if (pg == pOvController || pg == pOvInput) {
            for (int i = 0; i < kConfigN; ++i)
                if (pg == pOvInput ? IsInputDisplayKey(kConfigSettings[i].key) : IsControllerOnlyKey(kConfigSettings[i].key)) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        if (pg == pCamera) {  // the camera options the mod already has: motion blur / depth of field / bloom (XPOST)
            for (int i : {kCamRight, kCamUp, kCamDistance, kCamLens}) add(kCamRowFirst + i);
            add(kLockOnCamRow);  // #178504 lock-on strength. Not a Training switch.
            add(kCamYawRow);     // #178512 rotate. 0 = today's camera.
            add(kCamPitchRow);   // #178512 tilt. 0 = today's camera.
            add(kCamMarginRow);  // TASK #194554 floor/wall margin of the moved camera. 15 = default.
            add(kCamRowFirst + kCamReset);
            if (Visible(kEp9)) add(kEp9);
            add(kBackRow);
            return n;
        }
        // Root order matches Mod Forge's pack/sub-pack split (one mod = one tab, zero duplicates):
        // 1. Nioh 3 Engine Fix (Optimizations, Display Overlays)
        // 2. QoL & Visuals (Camera Customization, Weather & Sky, ...)
        // 3. HUD & Meters (Style Meter, DPS Meter, ...)
        // 4. Combat & Gameplay (Boss Matches, Training, Player, Soul Cores, Extra Weapons, ...)
        // 5. Installed Mods (community & custom mod tabs)
        // 6. Tools & Menu (Mods, Save files, Mod Menu, Update + Page, Patch notes, Reverse Mods, Close)
        auto addTabsInRank = [&](int rank) {
            for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
                if (modtabs::TabGroupRank(i) == rank && !ModTabSupersededByHosted(i)) add(kModTabFirst + i);
        };
        add(kPageRow + pSettings);
        add(kPageRow + pDisplay);
        addTabsInRank(0);
        add(kPageRow + pCamera);
        addTabsInRank(1);
        if (HostedModLoaded(kStyleRow)) add(kStyleRow);
        addTabsInRank(2);
        if (g_rematchSession.load()) { add(kRematchRow); add(kPracticeRow); add(kPlayerRow); }
        if (HostedModLoaded(kSoulCoresRow)) add(kSoulCoresRow);
        if (HostedModLoaded(kWeaponsRow)) add(kWeaponsRow);
        if (g_rematchSession.load()) add(kBossRushRow);
        addTabsInRank(3);
        for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
            if (modtabs::TabGroupRank(i) >= 4 && !ModTabSupersededByHosted(i)) add(kModTabFirst + i);
        add(kClose);
        return n;
    }
    const int page = g_pages.page;
    if (page == pRoot) {
        add(kPageRow + pSettings);  // user #13223: Settings / Boss Rematch / Practice (+ Close)
        if (g_rematchSession.load()) { add(kRematchRow); add(kPracticeRow); add(kPlayerRow); }
    }
    else if (page == pSettings) {
        for (int p : {pDisplay, pFrameGen, pGameplay, pSafe, pExtra, pExperimental, pDiagnostics, pBoot, pAll, pConfig}) {
            bool visible = p == pExperimental || p == pAll || p == pConfig;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    } else if (page == pExperimental) {
        for (int p : {pCpu, pGpu, pScheduling, pProton}) {
            bool visible = false;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    }
    if (page == pConfig) {
        for (int group = 0; group < kConfigGroupN; ++group) add(kPageRow + pCfgFirst + group);
    } else if (page >= pCfgFirst && page < pCount) {
        for (int i = 0; i < kConfigN; ++i)
            if (kConfigSettings[i].group == page - pCfgFirst) add(kSettingRow + i);
        add(kSave);
    }
    for (const auto& row : kOrder)
        if (PageContains(page, row.id) && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
            add(row.id);
            // #79450 the shading values page is no longer listed; its code stays for ini-tuned dev runs
        }
    if (page == pDisplay) { add(kTimeOfDayRow); add(kWeatherRow); add(kPageRow + pOvLook); }
    if (page == pOvLook) { for (int i = 0; i < kLookRowN; ++i) add(kLookRowFirst + i); }
    // All settings deliberately has exactly the original traversal order, so
    // keyed test sequences can enter it without acquiring an extra Back row.
    if (page != pRoot && page != pAll) add(kBackRow);
    return n;
}

// #38077/#38437: every page starts with 'Mod menu' (top-level page), 'Close' (close the menu) and 'Report', then its own rows.
bool ResettableRow(int id);
void ResetCurrentPage();
int PageRows(int* out, bool selectable) {
    int top = 0;
    if (g_cfg.layout || g_pages.page == pRoot) {
        out[0] = kModMenuRow;
        out[1] = kCloseTopRow;
        out[2] = kReportRow;  // #38437
        top = 3;
        if (g_pages.page == pRoot) out[top++] = kShareDataRow;
    }
    int n = top + PageRowsBody(out + top, selectable);
    // On flat top-level tabs (!g_cfg.layout, depth <= 1), drop the redundant trailing Back row (B/Esc closes directly; LB/RB switches tabs).
    if (!g_cfg.layout && g_pages.page != pRoot && g_pages.depth <= 1 && n > top && out[n - 1] == kBackRow) --n;
    bool reset = false, ownReset = false;
    for (int i = top; i < n; ++i) {
        reset |= ResettableRow(out[i]);
        ownReset |= out[i] == kCamRowFirst + kCamReset || out[i] == kVrsRowFirst + vrsmenu::kRowReset || out[i] == kMenuResetRow;
    }
    if (g_pages.page != pRoot && g_pages.page != pReportTab && reset && !ownReset) {
        const bool back = n > top && (out[n - 1] == kBackRow || out[n - 1] == kClose);
        if (back) out[n] = out[n - 1];
        out[back ? n - 1 : n] = kResetPageRow; ++n;
    }
    if (g_pages.page == pRoot) {  // Tools & Menu group at the end of the LB/RB tab strip
        out[n] = out[n-1]; out[n-1] = kModsTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kSaveFilesRow; ++n;
        out[n] = out[n-1]; out[n-1] = kMenuLayoutTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kReportTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kHotkeysTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kPatchNotesRow; ++n;
    }
    return n;
}
int FirstOwnRow(const int* rows, int n) {  // never lands on 'Share data' on legacy root
    if (n > 3 && rows[0] == kModMenuRow) {
        const int i = rows[3] == kShareDataRow ? 4 : 3;
        return n > i ? rows[i] : rows[0];
    }
    return n > 0 ? rows[0] : kBackRow;
}
int TopLevelSel() { return kPageRow + pSettings; }

void EnterPage(int page) {
    if (!g_pages.Enter(page, g_sel)) return;
    inputlog::NoteMenu("page", PageName(page), "", "", "");
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_sel = page == pAll ? kClose : FirstOwnRow(rows, n);
    for (auto& repeat : g_rep) repeat = 0;
}

bool Available(int id) {
    if (id == kVrs) return gpuopt::VrsSupport() == 1;
    switch (id) {
        case kVrr: return g_host.vrrEnable != nullptr;
        case kHitStop: return g_host.hitStopOn != nullptr;  // GH #159: P11 installed
        case kW3: return g_host.w3Enable != nullptr;
        case kW3Mode: return g_host.w3Enable && g_host.w3UseSleep;
        case kR1: return g_host.r1Timeout != nullptr;
        case kL1: return g_host.l1Enable != nullptr;
        case kF1: return g_host.fgEnable != nullptr;
        case kWk: return g_host.wkEnable != nullptr;
        case kAutoCont: return g_host.autoContinue != nullptr;
        case kEpPre: return extraperf::AnyAvailable();
        case kRd: return extraperf::RdAvailable();
        case kPam: return extraperf::PamAvailable();
        case kPvis: return extraperf::PvisAvailable();
        case kPsize: return true;  // the shader DLL does the work; not armed yet = applies after a restart (Value says so)
        case kSharp: return extraperf::SharpAvailable();
        case kFg: return g_anyb.engineSlots && g_host.base;
        case kGpu:  // #180459: Standby = not hooked yet; switching the row on installs the hooks live
            return gpuopt::GetState() == gpuopt::State::Active || gpuopt::GetState() == gpuopt::State::Paused ||
                   gpuopt::GetState() == gpuopt::State::Standby;
        case kGR2a: case kGR2b: case kGR1:
            return gpuopt::GetState() == gpuopt::State::Active || gpuopt::GetState() == gpuopt::State::Paused;
        default:
            if (IsEp(id)) return extraperf::Available(id - kEp0);
            return true;
    }
}

constexpr uint32_t cWhite = 0xFFDEE9EF, cGray = 0xFF98A3AA, cDim = 0xFF7A848A, cGreen = 0xFFB0D98A, cYellow = 0xFF67B5E5,
                   cOrange = 0xFF9491F2, cCyan = 0xFFB8C4CE, cGold = 0xFF53A5D4;

const char* NaText(int id) {
    if (id == kVrs) return gpuopt::VrsSupport() == 0 ? "unavailable: waiting for renderer" : "unavailable: hardware VRS unsupported";
    if ((id == kL1 && g_host.l1 == FixState::WineSkipped) || (id == kF1 && g_host.f1 == FixState::WineSkipped))
        return "off on Linux/Proton";
    if (id == kW3Mode && !g_host.wine) return "Windows uses the normal wait";
    if (id == kFg) return g_anyb.engineSlots ? "frame generation is changed in the game's Options" : "not read on this game version - see the log";
    if (id == kGpu || id == kGR2a || id == kGR2b || id == kGR1) {
        if (!g_host.wine && id != kGpu) return "off on Windows";
        const gpuopt::State s = gpuopt::GetState();
        if (s == gpuopt::State::Waiting) return "waiting for the renderer";
        if (s == gpuopt::State::Failed) return "GPU hook failed - see the log";
        return "GPU hook is off in the settings file";
    }
    if (id == kRd) return "render-distance hook was not found - see the log";
    if (id == kPam) return "particle-spawn hook was not found - see the log";
    if (id == kEpPre || IsEp(id) || id == kSharp || id == kPvis) return "extra-performance hook was not found - see the log";
    if (id == kAutoCont) return "tip-page hook was not found - see the log";
    if (id == kHitStop) return "hit-stop patch (P11) not installed: needs VRR - see the log";
    if (!g_host.knownBuild) return "not found on this game version - see the log";
    return "hook was not found - see the log";
}

bool LiveBool(int id) {
    switch (id) {
        case kVrr: return (g_host.vrrUserEnable ? *g_host.vrrUserEnable : *g_host.vrrEnable) != 0;
        case kHitStop: return *g_host.hitStopOn != 0;
        case kW3: return *g_host.w3Enable != 0;
        case kW3Mode: return *g_host.w3UseSleep != 0;
        case kL1: return *g_host.l1Enable != 0;
        case kF1: return *g_host.fgEnable != 0;
        case kWk: return *g_host.wkEnable != 0;
        default:
            if (IsExp(id) && g_host.exp[id - kXW6].enable) return *g_host.exp[id - kXW6].enable != 0;
            return false;
    }
}

// experimental rows: ON/OFF live when installed with a switch, otherwise the ini value for the next launch
void ExpValue(int id, char* buf, size_t n, uint32_t& color, uint32_t cGreenC, uint32_t cGrayC, uint32_t cYellowC, uint32_t cDimC) {
    const int e = id - kXW6;
    const ExpFix& x = g_host.exp[e];
    if (x.enable) {
        const bool on = *x.enable != 0;
        if (e == kExpTS && on) {  // the measurement itself: median input -> display
            const long us = g_host.tsInDispUs ? *g_host.tsInDispUs : -1;
            if (us >= 0) snprintf(buf, n, "ON  %.1f ms", us / 1000.0);
            else snprintf(buf, n, "ON  measuring...");
            color = cGreenC;
            return;
        }
        if (e == kExpTG && on) {  // governor state: the cap it publishes, or why it does not engage
            const long st = g_host.tgState ? *g_host.tgState : 0;
            const uint32_t cap = g_host.tgCap ? *g_host.tgCap : 0;
            if (st == 1 && cap) snprintf(buf, n, "ON  ticks <= %u", cap);
            else if (st == 2) snprintf(buf, n, "ON  REFUSED: L1 off");
            else if (st == 3) snprintf(buf, n, "ON  (VRR not armed)");
            else snprintf(buf, n, "ON  (idle)");
            color = st == 2 ? cYellowC : cGreenC;
            return;
        }
        snprintf(buf, n, "%s", on ? "ON" : "OFF");
        color = on ? cGreenC : cGrayC;
        return;
    }
    const bool changed = g_expIni[e] != x.ini;
    if (x.ini && !x.applied && !changed) {
        snprintf(buf, n, "%s", g_host.knownBuild ? "failed - see the log" : "not found on this game version - see the log");
        color = cDimC;
        return;
    }
    snprintf(buf, n, "%s%s%s", g_expIni[e] ? "ON" : "OFF", changed ? "  * restart" : (x.applied ? "" : "  (ini)"),
             g_expAuto[e] && g_expIni[e] == g_expIni0[e] ? "  (auto)" : "");
    color = changed ? cYellowC : (g_expIni[e] ? cGreenC : cGrayC);
}

// frame-generation rows (status from osd::FrameGen; also shown when the switch itself is not available)
void FgValue(int id, char* buf, size_t n, uint32_t& color) {
    const osd::FgStatus s = osd::FrameGen();
    const char* name = osd::FgTypeName(s.setting);
    if (id == kUpscaler) {
        const char* u = osd::FgTypeName(s.upscaler);
        snprintf(buf, n, "%s", !u ? "?" : s.upscaler == 0 ? "OFF (native)" : u);
        color = u ? cWhite : cDim;
        return;
    }
    if (id == kFgState) {  // 'ON - running (R -> D fps)' green / 'ON - paused (...)' orange / 'OFF' grey
        static const uint32_t kCol[4] = {cGray, cGreen, cOrange, cYellow};
        const int cls = osd::FgStateText(s, buf, n);
        color = kCol[cls & 3];
        return;
    }
    // The setting is telemetry only, including when FG is OFF.
    snprintf(buf, n, "%s  (read-only)", name ? name : "?");
    color = !name ? cDim : s.setting == 0 ? cGray : s.active ? cGreen : cYellow;
}

void Value(int id, char* buf, size_t n, uint32_t& color) {
    buf[0] = 0;
    color = cWhite;
    if (id == kFg || id == kFgState || id == kUpscaler) {
        FgValue(id, buf, n, color);
        return;
    }
    if (IsExp(id)) {
        ExpValue(id, buf, n, color, cGreen, cGray, cYellow, cDim);
        return;
    }
    if (id == kGR2a || id == kGR2b || id == kGR1) {
        const bool on = gpuopt::Rewrite(id - kGR2a);
        snprintf(buf, n, "%s", on ? "ON" : "off");
        color = on ? (id == kGR2a ? cGreen : cYellow) : cGray;
        return;
    }
    if (id == kGpu) {
        const gpuopt::State s = gpuopt::GetState();
        snprintf(buf, n, "%s", s == gpuopt::State::Active ? "ON" : s == gpuopt::State::Paused ? "OFF (hooked)"
                                   : s == gpuopt::State::Standby ? "OFF"
                                   : s == gpuopt::State::Waiting ? "waiting for the device" : "failed - see the log");
        color = s == gpuopt::State::Active ? cGreen : (s == gpuopt::State::Paused || s == gpuopt::State::Standby) ? cGray : cDim;
        return;
    }
    if (id == kLat) {
        const osd::LatencyStatus ls = osd::Latency();
        char game[16];
        if (ls.game > 0) snprintf(game, sizeof(game), "%d", ls.game);
        else snprintf(game, sizeof(game), "?");
        if (ls.state == 2) snprintf(buf, n, "%s (n/a: no waitable swapchain)", ls.want ? std::to_string(ls.want).c_str() : "game");
        else if (!ls.want) snprintf(buf, n, "game (%s)", game);
        else snprintf(buf, n, "%d (game %s)", ls.want, game);
        color = ls.state == 2 ? cDim : ls.want ? cGreen : cGray;
        return;
    }
    if (id == kFrameWarp) {
        const int m = fwarp::Mode();
        if (m == 0) { snprintf(buf, n, "OFF"); color = cGray; }
        else if (fwarp::Failed()) { snprintf(buf, n, "failed - see the log"); color = cDim; }
        else if (m == 2) { snprintf(buf, n, "ON (diagnostic)"); color = cYellow; }
        else if (fwarp::IsFgActive()) { snprintf(buf, n, "ON (FSR Frame Gen)"); color = cGreen; }
        else { snprintf(buf, n, "ON (waiting for FSR FG)"); color = cYellow; }
        return;
    }
    if (!Available(id)) {
        snprintf(buf, n, "%s", NaText(id));
        color = cDim;
        return;
    }
    if (id == kVrs) {
        // #151081: the Off + 1-6 strength slider lives on this row; the VRS page it was built on (#150941) is not linked from any page (#79450)
        snprintf(buf, n, "%s (%s)", vrsmenu::StrengthName(vrsmenu::StrengthOf(g_vrsVals), gpuopt::Vrs4x4() != 0), vrsmenu::RowEffect(vrsmenu::kRowStrength, g_vrsVals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive ? "live" : "next launch");
        color = g_bootVrs ? cGreen : cGray;
        return;
    }
    if (IsEp(id)) {  // 1.7.59 Extra performance level rows
        const int e = id - kEp0, l = extraperf::Level(e);
        snprintf(buf, n, "%s", extraperf::LevelName(e, l));
        color = l ? cCyan : cGray;
        return;
    }
    if (id == kEpPre) {
        const int m = extraperf::MatchPreset();
        if (extraperf::ResRestartNeeded()) {
            // #155320: note first; the long preset name gets cut on 1080p, the note must stay visible.
            snprintf(buf, n, "Restart needed: %s", extraperf::PresetName(m));
            color = cYellow;
        } else {
            snprintf(buf, n, "%s", extraperf::PresetName(m));
            color = m == 0 ? cGray : m > 0 ? cGreen : cCyan;
        }
        return;
    }
    if (id == kRd) {
        snprintf(buf, n, "%.2f", extraperf::RdMul());
        color = extraperf::RdPct() >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kPam) {
        const int p = extraperf::PamPct();
        snprintf(buf, n, p >= 100 ? "100%% (full)" : "%d%%", p);
        color = p >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kPsize) {
        const int p = extraperf::PsizePct();
        snprintf(buf, n, p >= 100 ? "100%% (game)" : psoswap::PtclArmed() ? "%d%%" : "%d%% (restart)", p);
        color = p >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kPvis) {
        const int p = extraperf::PvisPct();
        snprintf(buf, n, p >= 100 ? "100%% (game)" : "%d%%", p);
        color = p >= 100 ? cGray : cCyan;
        return;
    }
    if (id == kSharp) {
        const int l = extraperf::SharpLevel();
        snprintf(buf, n, "%s", extraperf::SharpName(l));
        color = l ? cCyan : cGray;
        return;
    }
    osd::OverlaySettings& o = osd::Overlay();
    auto onoff = [&](bool v) {
        snprintf(buf, n, "%s", v ? "ON" : "OFF");
        color = v ? cGreen : cGray;
    };
    auto boot = [&](bool v, bool changed) {
        snprintf(buf, n, "%s%s", v ? "ON" : "OFF", changed ? "  * restart" : "");
        color = changed ? cYellow : (v ? cGreen : cGray);
    };
    switch (id) {
        case kVrr: case kHitStop: case kW3: case kL1: case kF1: case kWk: onoff(LiveBool(id)); break;
        case kW3Mode:
            snprintf(buf, n, "%s", *g_host.w3UseSleep ? "Sleep 1 ms" : "MsgWait");
            color = *g_host.w3UseSleep ? cGreen : cYellow;
            break;
        case kR1: {
            const uint32_t v = *g_host.r1Timeout;
            if (v) snprintf(buf, n, "%u ms", v);
            else snprintf(buf, n, "0 = stock poll");
            color = v ? cGreen : cGray;
            break;
        }
        case kFps: onoff(o.fpsCounter != 0); break;
        case kAutoCont: {
            const bool on = *g_host.autoContinue != 0;
            const long used = g_host.autoContinueCount ? g_host.autoContinueCount() : 0;
            if (on && used > 0) snprintf(buf, n, "ON  (used)");
            else snprintf(buf, n, "%s", on ? "ON" : "OFF");
            color = on ? cGreen : cGray;
            break;
        }
        case kHint:
            snprintf(buf, n, "%s", g_cfg.pauseHint == 2 ? "Always" : g_cfg.pauseHint ? "In game menus" : "OFF");
            color = g_cfg.pauseHint ? cGreen : cGray;
            break;
        case kPage:
            snprintf(buf, n, "%s", FlatPageName());
            color = g_page ? cYellow : cGreen;
            break;
        case kFrameTime: onoff(o.frameTime != 0); break;
        case kSpeed: onoff(o.speed != 0); break;
        case kPos: snprintf(buf, n, "%s", osd::PositionName(o.pos)); break;
        case kScale: snprintf(buf, n, "%.1f", o.scale); break;
        case kOffX: snprintf(buf, n, "%d px", osd::OffsetX()); break;
        case kOffY: snprintf(buf, n, "%d px%s", osd::OffsetY(), o.offUser ? "" : " (default)"); break;
        case kPerfNote: snprintf(buf, n, "not in this game build"); color = cDim; break;
        case kWorkerCap: {
            const bool ch = g_bootWorkerCap != g_host.workerCap;
            if (g_bootWorkerCap) snprintf(buf, n, "%d threads%s", g_bootWorkerCap, ch ? "  * restart" : "");
            else snprintf(buf, n, "off%s", ch ? "  * restart" : "");
            color = ch ? cYellow : (g_bootWorkerCap ? cGreen : cGray);
            break;
        }
        case kFreeze: onoff(g_cfg.freezeGame != 0); break;
        case kP12: boot(g_bootP12 != 0, g_bootP12 != g_host.p12); break;
        case kL1Wine: boot(g_bootL1Wine != 0, g_bootL1Wine != g_host.l1OnWine); break;
        case kFgWine: boot(g_bootFgWine != 0, g_bootFgWine != g_host.fgOnWine); break;
        case kFwp: boot(g_bootFwp != 0, g_bootFwp != g_host.fwp); break;
        case kFgQueue: boot(g_bootFgQueue != 0, g_bootFgQueue != g_host.fgQueue); break;
        default: break;
    }
}
