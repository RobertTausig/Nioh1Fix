#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace nioh1fix {
struct AddressRange {
    std::uintptr_t begin, end; // Half-open
};

// Both directions of every jump must fit, including the ends of the pages.
inline std::array<AddressRange, 2> RelayRanges(AddressRange image, AddressRange user) {
    constexpr std::uintptr_t reach = INT32_MAX;
    const auto high = image.begin + std::min(reach, user.end - image.begin);
    const auto low = image.end - std::min(reach, image.end - user.begin);
    return {{{image.end, high}, {low, image.begin}}};
}

template<class Query, class Reserve>
std::uintptr_t FindRelayMemory(AddressRange image, AddressRange user,
                               std::uintptr_t granularity, std::uintptr_t size,
                               Query query, Reserve reserve) {
    for (const auto range : RelayRanges(image, user)) {
        auto cursor = range.begin;
        while (cursor < range.end) {
            bool free = false;
            const auto end = std::min(range.end, query(cursor, free));
            if (end <= cursor) break;
            if (free) {
                const auto padding = (0 - cursor) & (granularity - 1);
                if (padding < end - cursor) {
                    auto candidate = cursor + padding;
                    while (size <= end - candidate) {
                        if (reserve(candidate)) return candidate;
                        if (granularity >= end - candidate) break;
                        candidate += granularity;
                    }
                }
            }
            cursor = end;
        }
    }
    return 0;
}
} // namespace nioh1fix
