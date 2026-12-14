#include "cloud_mask.hpp"
#include "near_memory.hpp"

#include <iostream>
#include <vector>

using namespace nioh1fix;

namespace {
bool Check(bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool TestAllocation() {
    constexpr AddressRange image{0x140000000, 0x14306E000};
    constexpr AddressRange user{0x10000, 0x800000000000};
    const auto ranges = RelayRanges(image, user);
    bool ok = Check(ranges[0].end - image.begin == INT32_MAX &&
                    image.end - ranges[1].begin == INT32_MAX,
                    "relays could escape signed displacement range");
    const auto limited = RelayRanges({0x20000, 0x50000}, {0x10000, 0x80000});
    ok &= Check(limited[1].begin == 0x10000 && limited[0].end == 0x80000,
                "address space bounds ignored");

    std::vector<std::uintptr_t> attempts;
    auto reserve = [&](std::uintptr_t address) {
        attempts.push_back(address);
        return attempts.size() == 2;
    };
    auto query = [&](std::uintptr_t address, bool& free) {
        free = true;
        return address >= image.end ? user.end : image.begin;
    };
    auto address = FindRelayMemory(image, user, 65536, 8192, query, reserve);
    ok &= Check(address == 0x143080000 && attempts.front() == 0x143070000,
                "did not retry the next aligned address in a free region");

    auto fragmented = [&](std::uintptr_t cursor, bool& free) -> std::uintptr_t {
        free = true;
        if (cursor < image.begin) return image.begin;
        if (cursor == image.end) return 0x143071000; // Only one aligned page fits.
        free = false;
        return user.end;
    };
    address = FindRelayMemory(image, user, 65536, 8192, fragmented,
                              [](auto) { return true; });
    ok &= Check(address >= ranges[1].begin && address + 8192 <= image.begin &&
                address % 65536 == 0, "lower allocation fallback failed");
    address = FindRelayMemory(image, user, 65536, 8192,
                              [](auto cursor, bool&) { return cursor; },
                              [](auto) { return true; });
    ok &= Check(address == 0, "invalid region query did not fail safely");
    return ok;
}

bool TestRelocation() {
    alignas(16) std::array<std::uint8_t, 32> data{};
    std::memcpy(data.data(), kCloudSignMask.data(), 16);
    bool ok = Check(ValidCloudMask({data.data(), 16}), "valid mask rejected");
    data[15] = 0;
    ok &= Check(!ValidCloudMask({data.data(), 16}), "bad mask accepted");
    std::memcpy(data.data() + 1, kCloudSignMask.data(), 16);
    ok &= Check(!ValidCloudMask({data.data() + 1, 16}), "unaligned mask accepted");

    std::array<std::uint8_t, 7> bytes{0x0F, 0x57, 0x0D, 1, 2, 3, 4};
    constexpr std::intptr_t mask = 0x140010000;
    for (std::intptr_t stub : {0x138000000, 0x145000000}) {
        ok &= Check(RelocateCloudMask(bytes, stub, mask), "valid relocation rejected");
        std::int32_t displacement{};
        std::memcpy(&displacement, bytes.data() + 3, sizeof(displacement));
        ok &= Check(stub + 7 + displacement == mask, "mask target changed");
    }
    ok &= Check(!RelocateCloudMask(bytes, mask + INT32_MAX, mask),
                "out-of-range relocation accepted");
    bytes[2] = 0;
    ok &= Check(!RelocateCloudMask(bytes, mask, mask), "wrong operand accepted");
    return ok;
}
} // namespace

int main() {
    const bool allocation = TestAllocation();
    const bool relocation = TestRelocation();
    return allocation && relocation ? 0 : 1;
}
