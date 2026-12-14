#include "near_memory.hpp"
#include "runtime.hpp"

namespace nioh1fix::runtime {
HookResources AllocateHookPages(const PeImage& image) {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const auto base = reinterpret_cast<std::uintptr_t>(image.base);
    const AddressRange executable{base, base + image.headers->OptionalHeader.SizeOfImage};
    const AddressRange user{
        reinterpret_cast<std::uintptr_t>(info.lpMinimumApplicationAddress),
        reinterpret_cast<std::uintptr_t>(info.lpMaximumApplicationAddress) + 1};
    const SIZE_T page = info.dwPageSize;
    if (page < 4096 || executable.begin < user.begin || executable.end > user.end)
        return {};

    auto query = [](std::uintptr_t cursor, bool& free) -> std::uintptr_t {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<void*>(cursor), &region, sizeof(region))) return 0;
        free = region.State == MEM_FREE;
        return reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
    };
    auto reserve = [page](std::uintptr_t candidate) {
        return VirtualAlloc(reinterpret_cast<void*>(candidate), 2 * page,
                            MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) != nullptr;
    };
    const auto address = FindRelayMemory(executable, user, info.dwAllocationGranularity,
                                         2 * page, query, reserve);
    if (!address) return {};
    auto* code = reinterpret_cast<std::uint8_t*>(address);
    return {code, code + page};
}
} // namespace nioh1fix::runtime
