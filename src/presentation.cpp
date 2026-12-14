#include "presentation.hpp"
#include "runtime.hpp"

#include <bit>
#include <dxgi.h>

namespace nioh1fix::runtime {
static_assert(kPresentTest == DXGI_PRESENT_TEST);
static_assert(kPresentDoNotWait == DXGI_PRESENT_DO_NOT_WAIT);
static_assert(kStillDrawing == static_cast<std::uint32_t>(DXGI_ERROR_WAS_STILL_DRAWING));

static PresentationClock presentationClock;

static void PublishInterval(LONG64 ticks) {
    if (ticks <= 0 || g.frequency.QuadPart <= 0) return;
    InterlockedExchange64(&g.lastPresentInterval, ticks);
    const double scale = UpdateTimingScale(g.timing,
        double(ticks) / double(g.frequency.QuadPart), kInternalTargetFps);
    const LONG bits = std::bit_cast<LONG>(IsThirtyFpsProfile() ? 1.0F : float(scale));
    InterlockedExchange(&g.timingScaleBits, bits);
    PublishTimingData(bits);
}

HRESULT AggressivePresent(void* renderer, const std::uint8_t* config) {
    auto* chain = *reinterpret_cast<IDXGISwapChain**>(
        static_cast<std::uint8_t*>(renderer) + 0x2FB0);
    bool testOnly = false;
    if (*config) {
        auto* alternate = *reinterpret_cast<IDXGISwapChain* const*>(config + sizeof(void*));
        if (alternate) chain = alternate;
        else testOnly = true;
    }

    LARGE_INTEGER start{}, end{};
    QueryPerformanceCounter(&start);
    const auto result = SubmitFrame(testOnly, [chain](UINT sync, UINT flags) -> std::int32_t {
        return chain->Present(sync, flags);
    });
    QueryPerformanceCounter(&end);
    InterlockedIncrement(&g.presentCalls);
    InterlockedAdd64(&g.presentTicks, end.QuadPart - start.QuadPart);
    if (result.retried) InterlockedIncrement(&g.presentWouldBlock);
    if (FAILED(result.status)) InterlockedIncrement(&g.presentFailures);

    // Keep the validated start-to-start cadence, including any queue wait.
    if (result.submitted) InterlockedIncrement(&g.presentSubmitted);
    PublishInterval(presentationClock.Sample(start.QuadPart, testOnly, result));
    return result.status;
}
} // namespace nioh1fix::runtime
