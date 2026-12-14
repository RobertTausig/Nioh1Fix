#include "presentation.hpp"

#include <iostream>
#include <vector>

namespace {
constexpr std::int32_t busy = static_cast<std::int32_t>(0x887A000A);
constexpr std::int32_t removed = static_cast<std::int32_t>(0x887A0005);
constexpr std::int32_t occluded = 0x087A0001;

bool Check(const char* name, bool testOnly, std::int32_t first, std::int32_t second,
           std::vector<unsigned> expectedFlags, std::int32_t expectedStatus,
           bool submitted) {
    std::vector<unsigned> flags;
    bool synchronized = false;
    const auto result = nioh1fix::SubmitFrame(testOnly, [&](unsigned sync, unsigned mode) {
        synchronized |= sync != 0;
        flags.push_back(mode);
        return flags.size() == 1 ? first : second;
    });
    if (!synchronized && flags == expectedFlags && result.status == expectedStatus &&
        result.retried == (expectedFlags.size() == 2) && result.submitted == submitted)
        return true;
    std::cerr << "Failed presentation case " << name << '\n';
    return false;
}

bool CheckCadence() {
    nioh1fix::PresentationClock clock;
    auto sample = [&](std::int64_t start, bool probe, std::int32_t status) {
        const auto result = nioh1fix::SubmitFrame(probe, [status](unsigned, unsigned flags) {
            return flags == 0 ? 0 : status;
        });
        return clock.Sample(start, probe, result);
    };
    // A visibility check between frames must not shorten the measured interval.
    return sample(1000, false, 0) == 0 &&
           sample(1100, true, 0) == 0 &&
           sample(2000, false, busy) == 1000 &&
           sample(3000, false, 0) == 1000 &&
           sample(4000, false, occluded) == 0 &&
           sample(90000, false, 0) == 0 &&
           sample(91000, false, 0) == 1000 &&
           sample(92000, false, removed) == 0 &&
           sample(99000, false, 0) == 0;
}
} // namespace

int main() {
    bool ok = CheckCadence();
    if (!ok) std::cerr << "Failed presentation cadence test\n";
    ok &= Check("ready", false, 0, removed, {8}, 0, true);
    ok &= Check("queue full", false, busy, 0, {8, 0}, 0, true);
    ok &= Check("still busy", false, busy, busy, {8, 0}, busy, false);
    ok &= Check("retry failed", false, busy, removed, {8, 0}, removed, false);
    ok &= Check("device removed", false, removed, 0, {8}, removed, false);
    ok &= Check("occluded", false, occluded, 0, {8}, occluded, false);
    ok &= Check("visibility probe", true, 0, 0, {1}, 0, false);
    ok &= Check("busy probe", true, busy, 0, {1}, busy, false);
    return ok ? 0 : 1;
}
