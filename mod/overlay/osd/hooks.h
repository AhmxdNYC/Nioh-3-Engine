// ---- hooks ----------------------------------------------------------------------------------------------------------
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using SetCs1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, DXGI_COLOR_SPACE_TYPE);
PresentFn g_origPresent = nullptr;
Present1Fn g_origPresent1 = nullptr;
// GitHub #38: real DXGI Present/Present1 read from dxgi.dll on disk (vtdisk.h). Another overlay that hooks the same vtable slot
// before and again after us makes Present call itself through both hooks until the stack overflows (framepacer.dll).
// No legitimate chain nests 8 presents on one thread, so at that depth the call goes straight to DXGI.
PresentFn g_realPresent = nullptr;
Present1Fn g_realPresent1 = nullptr;
constexpr int kPresentLoopDepth = 8;
volatile LONG g_presentLoopLogged = 0;
SetCs1Fn g_origSetCs1 = nullptr;
SetCs1Fn g_realSetCs1 = nullptr;           // GitHub #100: DXGI SetColorSpace1 read from disk (loop breaker)
volatile LONG g_csLoopLogged = 0;
volatile LONG g_csSkipLogged = 0, g_presentSkipLogged = 0;  // GitHub #138
thread_local int t_csDepth = 0;
// Fallback queue source: some swapchain proxies (Streamline's sl.interposer on DXVK/vkd3d-proton under Proton) refuse
// IDXGISwapChain::GetDevice(ID3D12CommandQueue). Then the presenting queue is taken from the game's own submissions:
// the last DIRECT queue that called ExecuteCommandLists on the presenting thread (else on any thread). Pointers only,
// no references - BuildCtx AddRefs the one it picks, right after it submitted (it is alive then).
using EclFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
constexpr int kSlotExecuteCommandLists = 10;
EclFn g_origEcl = nullptr;
thread_local ID3D12CommandQueue* t_lastQ = nullptr;        // last queue seen on this thread (any type)
thread_local ID3D12CommandQueue* t_lastDirectQ = nullptr;  // last DIRECT queue that submitted on this thread
ID3D12CommandQueue* volatile g_lastDirectQ = nullptr;
// GH #215/#216: queue captures are raw pointers, so a capture older than a swapchain change can name a queue that belonged
// to the old chain's setup. Frame generation FSR -> Off: the presenting thread's last DIRECT queue was FSR's frame-gen queue
// (76CB1A20); with FG off that thread submits nothing, so the capture stayed, the overlay built its context on that retired
// queue and the device was removed 50 ms later (887A002B ACCESS_DENIED, #181963; no crash with the Present hook off,
// #182686). Every capture is stamped with this epoch; a presenting-swapchain change bumps it, and only queues the game
// submitted on (or waited on) AFTER the change are used again. The game submits every frame, so the wait is a frame or two.
volatile LONG g_qEpoch = 1;
// GH #215: game submissions so far (any queue type; lost increments under a race are harmless). A wait for a fresh queue
// counts only presents during which the game submitted: a loading hitch (10.8 s at the FG start, gh215q 02:26:05) has
// the FSR presenter repeating frames with no game work, which used up the 600-present budget before the game resumed.
volatile LONG g_gameSubmits = 0;
thread_local LONG t_lastDirectEpoch = 0;
volatile LONG g_lastDirectEpoch = 0;
thread_local LONG t_lastWaitEpoch = 0;
thread_local LONG t_lastQEpoch = 0;
LONG QEpoch() { return *(volatile LONG*)&g_qEpoch; }
// this thread's last DIRECT queue, only when it submitted on it since the last swapchain change
ID3D12CommandQueue* ThreadDirectQ() { return t_lastDirectEpoch == QEpoch() ? t_lastDirectQ : nullptr; }
// any game thread's last DIRECT queue, same rule (epoch read first: the queue was stored before its epoch)
ID3D12CommandQueue* AnyDirectQ() {
    const LONG e = InterlockedCompareExchange(&g_lastDirectEpoch, 0, 0);
    return e == QEpoch() ? g_lastDirectQ : nullptr;
}
// [Debug] OsdAnyThreadQueue = 1 (test only): any thread's DIRECT queue, never re-checked. That is the FG-on
// device-removed bug. Default 0 still uses another thread's game queue when THIS thread is not the FSR presenter.
bool g_anyThreadQueue = false;
thread_local int t_depth = 0;
volatile LONG g_disabled = 0;
volatile LONG g_colorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
SRWLOCK g_lock = SRWLOCK_INIT;
