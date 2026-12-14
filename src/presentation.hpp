#pragma once

#include <atomic>
#include <cstdint>

namespace nioh1fix {
inline constexpr unsigned kPresentTest = 0x1;
inline constexpr unsigned kPresentDoNotWait = 0x8;
inline constexpr std::uint32_t kStillDrawing = 0x887A000A;

struct PresentationResult {
    std::int32_t status;
    bool retried;
    bool submitted;
};

class PresentationClock {
public:
    std::int64_t Sample(std::int64_t start, bool testOnly, PresentationResult result) {
        if (testOnly) return 0;
        // Rebase after occlusion or failure so a pause cannot become a frame delta.
        const auto previous = previousStart.exchange(result.submitted ? start : 0);
        if (!result.submitted || previous <= 0 || start <= previous) return 0;
        return start - previous;
    }

private:
    std::atomic<std::int64_t> previousStart{};
};

template<class Present>
PresentationResult SubmitFrame(bool testOnly, Present present) {
    if (testOnly) return {present(0, kPresentTest), false, false};

    auto status = present(0, kPresentDoNotWait);
    const bool busy = static_cast<std::uint32_t>(status) == kStillDrawing;
    // Keep the same frame and let DXGI wait for queue space without enabling vsync.
    if (busy) status = present(0, 0);
    // Positive DXGI statuses such as OCCLUDED do not confirm a submission.
    return {status, busy, status == 0};
}
} // namespace nioh1fix
