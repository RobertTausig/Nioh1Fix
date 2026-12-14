#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <span>

namespace nioh1fix {
inline constexpr std::array<std::uint32_t, 4> kCloudSignMask{
    0x80000000, 0x80000000, 0x80000000, 0x80000000};

inline bool ValidCloudMask(std::span<const std::uint8_t> bytes) {
    return bytes.size() == sizeof(kCloudSignMask) &&
           reinterpret_cast<std::uintptr_t>(bytes.data()) % 16 == 0 &&
           std::memcmp(bytes.data(), kCloudSignMask.data(), bytes.size()) == 0;
}

// XORPS xmm1, [rip + disp32] uses the end of the seven-byte instruction.
inline bool RelocateCloudMask(std::span<std::uint8_t> instruction,
                              std::intptr_t stub, std::intptr_t mask) {
    if (instruction.size() != 7 || instruction[0] != 0x0F ||
        instruction[1] != 0x57 || instruction[2] != 0x0D) return false;
    const auto distance = mask - (stub + 7);
    if (distance < INT32_MIN || distance > INT32_MAX) return false;
    const auto displacement = static_cast<std::int32_t>(distance);
    std::memcpy(instruction.data() + 3, &displacement, sizeof(displacement));
    return true;
}
} // namespace nioh1fix
