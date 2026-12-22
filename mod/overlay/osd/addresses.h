// ---- engine addresses (Nioh 3 Steam v2.02 only; see notes\frame-timing.md, notes\settings.md) -----------------------
constexpr uint32_t kRvaRenFps = 0x45BAF54;       // REN_FPS index -> {30,60,120}
constexpr uint32_t kRvaDynamicFps = 0x45BAF58;   // DYNAMIC_FPS 0 = OFF, 1 = ON
constexpr uint32_t kRvaFrameGen = 0x45BB008;     // FRAME_GENERATION 0 OFF, 1 DLSS, 2 FSR, 3 XeSS
constexpr uint32_t kRvaUpscaler = 0x45BAFF8;     // RESOLUTION_SCALING 0 OFF, 1 DLSS, 2 FSR, 3 XESS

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
    const Nioh3CoreApi* core = nullptr;
    const char* owner = "";
    uint8_t* base = nullptr;
    bool known = false;
};

Settings g_cfg;
Info g_info;
const MenuHost* g_menu = &kNoMenu;
LARGE_INTEGER g_freq{};
volatile LONG g_disabled = 0;  // the overlay failed: nothing is drawn any more
