#include "cloud_mask.hpp"
#include "runtime.hpp"

#include <bit>
#include <cstring>
#include <sstream>

namespace nioh1fix::runtime {
void PublishTimingData(LONG bits) {
    if (!g.timingData) return;
    InterlockedExchange(g.timingData, bits);
}

static std::array<std::uint8_t, 12> AbsoluteJump(const void* destination) {
    std::array<std::uint8_t, 12> bytes{0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xE0};
    const auto target = reinterpret_cast<std::uintptr_t>(destination);
    std::memcpy(bytes.data() + 2, &target, sizeof(target));
    return bytes;
}

bool EnsureHookResources(const PeImage& image, HookResources& resources) {
    if (resources.code) return true;
    const auto [code, data] = AllocateHookPages(image);
    if (!code) {
        Log("Could not reserve adjacent timing pages within reach of nioh.exe.");
        return false;
    }
    resources = {code, data};
    const auto motion = AbsoluteJump(reinterpret_cast<const void*>(&GetNormalizedMotionDelta));
    const auto input = AbsoluteJump(reinterpret_cast<const void*>(&NormalizedInputUpdate));
    const auto textScroll = AbsoluteJump(
        reinterpret_cast<const void*>(&NormalizedTextScrollUpdate));
    std::memcpy(code, motion.data(), motion.size());
    std::memcpy(code + 16, input.data(), input.size());
    std::memcpy(code + 32, textScroll.data(), textScroll.size());
    auto* values = reinterpret_cast<LONG*>(data);
    values[0] = std::bit_cast<LONG>(ReadTimingScale());
    for (std::size_t i = 1; i < 16; ++i) values[i] = 0;
    DWORD ignored{};
    if (!VirtualProtect(code, 4096, PAGE_EXECUTE_READ, &ignored)) {
        VirtualFree(code, 0, MEM_RELEASE);
        resources = {}; Log("Could not make the timing relays executable.");
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), code, 4096);
    g.timingData = reinterpret_cast<volatile LONG*>(data);
    return true;
}

static bool AppendRip(std::array<std::uint8_t, 64>& bytes, std::size_t& size,
                      std::span<const std::uint8_t> opcode,
                      std::uint8_t* stub, const void* target) {
    const std::size_t end = size + opcode.size() + sizeof(std::int32_t);
    if (end > bytes.size() || !IsReachable(stub + end, target)) return false;
    std::memcpy(bytes.data() + size, opcode.data(), opcode.size());
    const auto displacement = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(target) -
        reinterpret_cast<std::intptr_t>(stub + end));
    std::memcpy(bytes.data() + size + opcode.size(), &displacement,
                sizeof(displacement));
    size = end; return true;
}

static bool AppendMultiply(std::array<std::uint8_t, 64>& bytes,
                           std::size_t& size, std::uint8_t* stub,
                           std::uint8_t reg, const void* scale) {
    if (reg < 8) {
        const std::array<std::uint8_t, 4> opcode{0xF3,0x0F,0x59,
            static_cast<std::uint8_t>(0x05 + reg * 8)};
        return AppendRip(bytes, size, opcode, stub, scale);
    }
    const std::array<std::uint8_t, 5> opcode{0xF3,0x44,0x0F,0x59,
        static_cast<std::uint8_t>(0x05 + (reg - 8) * 8)};
    return AppendRip(bytes, size, opcode, stub, scale);
}

PatchStatus InstallBlockHook(const PeImage& image, const HookSpec& spec,
                             std::uint8_t* block, const std::uint8_t* cloudMask,
                             HookState& state, HookResources& resources) {
    if (!EnsureHookResources(image, resources)) return PatchStatus::unavailable;
    auto* stub = resources.code + spec.stubOffset;
    std::array<std::uint8_t, 64> stubBytes{};
    std::size_t size = spec.blockSize;
    std::memcpy(stubBytes.data(), block, size);
    if (cloudMask && !RelocateCloudMask({stubBytes.data(), size},
            reinterpret_cast<std::intptr_t>(stub), reinterpret_cast<std::intptr_t>(cloudMask))) {
        Log("Could not relocate the cloud-circle sign mask.");
        return PatchStatus::unavailable;
    }
    for (std::size_t i = 0; i < spec.xmmCount; ++i)
        if (!AppendMultiply(stubBytes, size, stub, spec.xmm[i], resources.data)) {
            Log(std::string("The ") + spec.name + " stub could not reach its scale.");
            return PatchStatus::unavailable;
        }
    if (spec.counterIndex >= 0) {
        constexpr std::array<std::uint8_t, 3> increment{0xF0,0xFF,0x05};
        if (!AppendRip(stubBytes, size, increment, stub,
                       resources.data + spec.counterIndex * sizeof(LONG))) {
            Log(std::string("The ") + spec.name + " stub could not reach its counter.");
            return PatchStatus::unavailable;
        }
    }
    constexpr std::array<std::uint8_t, 1> jump{0xE9};
    if (!AppendRip(stubBytes, size, jump, stub, block + spec.blockSize) ||
        !WriteExecutable(stub, {stubBytes.data(), size})) {
        Log(std::string("Could not complete the ") + spec.name + " timing stub.");
        return PatchStatus::unavailable;
    }
    state.patch = {}; state.patch.address = block; state.patch.size = spec.blockSize;
    std::memcpy(state.patch.original.data(), block, spec.blockSize);
    std::fill_n(state.patch.applied.data(), spec.blockSize, 0x90);
    state.patch.applied[0] = 0xE9;
    if (!IsReachable(block + 5, stub)) return PatchStatus::unavailable;
    const auto displacement = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(stub) -
        reinterpret_cast<std::intptr_t>(block + 5));
    std::memcpy(state.patch.applied.data() + 1, &displacement, sizeof(displacement));
    if (!PatchCode(block, {state.patch.original.data(), spec.blockSize},
                   {state.patch.applied.data(), spec.blockSize}, spec.name))
        return PatchStatus::unavailable;
    Log(spec.success); return PatchStatus::installed;
}
} // namespace nioh1fix::runtime
