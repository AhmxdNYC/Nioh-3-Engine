// ---- engine addresses (Nioh 3 Steam v2.02 only; see notes\frame-timing.md, notes\settings.md) -----------------------
constexpr uint32_t kRvaFrameMgrPtr = 0x4759910;  // G = [base+4759910]
// G+610: +1 per game-update TICK (`add [rdi+610h],r12d` at 233B73, the end of the update tick 2338B0 called from 45A54;
// skipped while G+646h is 0). It is not tied to Present: when the render side presents fewer frames than the game
// updates (seen on the Ally: 54.6 ticks/s vs 35.8 presents/s with FG off), ticks > frames. So the counter shows the
// presented (rendered) rate as FPS and the tick rate only as a secondary "game Hz" when they differ.
constexpr uint32_t kOffFrameCounter = 0x618;
constexpr uint32_t kOffFpsForDt = 0x61C;         // G+61C: fps used for dt this frame (DLC2 +8)
constexpr uint32_t kRvaRenFps = 0x45BAF54;       // REN_FPS index -> {30,60,120}
constexpr uint32_t kRvaDynamicFps = 0x45BAF58;   // DYNAMIC_FPS 0 = OFF, 1 = ON
constexpr uint32_t kRvaFrameGen = 0x45BB008;     // FRAME_GENERATION 0 OFF, 1 DLSS, 2 FSR, 3 XeSS
constexpr uint32_t kRvaUpscaler = 0x45BAFF8;     // RESOLUTION_SCALING 0 OFF, 1 DLSS, 2 FSR, 3 XESS

// ---- DXGI vtable slots (IDXGISwapChain4 single-inheritance layout) -------------------------------------------------
constexpr int kSlotPresent = 8, kSlotPresent1 = 22, kSlotSetColorSpace1 = 38;

constexpr int kRing = 4;          // command allocators / instance regions in flight
constexpr int kMaxInst = 32768;   // quads per frame (counter + popup + pad/input history + mod menu); the input history's AA
                                  // stroke glyphs / arrows / face rings are 1 px DrawRect runs (thousands of quads per frame)
constexpr int kMenuReserve = 8192;  // quads kept free for the mod menu group (drawn last): earlier groups stop at kMaxInst - this
constexpr UINT kInstBytes = 40;   // float4 rect + uint glyph + uint color + float4 uv (sprites)
constexpr UINT kFontCb = 9216;    // 95 float4 ranges + 481 float4 segments
constexpr UINT kSlotBytes = kMaxInst * kInstBytes;
constexpr uint32_t kSolid = 0xFFFF;
constexpr uint32_t kSprite = 0xFFFE;  // controller-display atlas quad (padviz.h)
static_assert(sizeof(n3_osd_strokes) <= kFontCb, "font does not fit the constant buffer");

using LogFn = void (*)(const char*, ...);
LogFn g_log = nullptr;
#define OLOG(...)                                \
    do {                                         \
        if (g_log) g_log("OSD: " __VA_ARGS__);   \
    } while (0)

using Settings = OverlaySettings;  // osd.h (shared with the mod menu)

struct Info {
    std::string version, wine, skippedNames;
    uint8_t* base = nullptr;
    bool known = false, vrr = false;
    int applied = 0, skipped = 0;
    State l1 = State::Off, f1 = State::Off;
};

Settings g_cfg;
Info g_info;
LARGE_INTEGER g_freq{};
// #174105 (human #174102 '1 tiny flicker every bit of time'): per displayed frame on the FG presenter path, whether the
// overlay went in. Counted lock-free, logged with the 30 s stats line.
volatile LONG64 g_fgPresN = 0;      // presenter presents that took the FG overlay path
volatile LONG64 g_fgDrawnN = 0;     // ... overlay drawn
volatile LONG64 g_fgMissDraw = 0;   // ... DrawFrame returned false (no quads, fence 50 ms, ctx failure)
volatile LONG64 g_fgMissCtx = 0;    // ... no FG context (waiting for the queue, dead, rebuild)
volatile LONG64 g_fgLockWaits = 0;  // presenter found the tick lock held: before #174105 this frame lost the overlay
volatile LONG64 g_fgLockWaitUs = 0, g_fgLockWaitMaxUs = 0;
