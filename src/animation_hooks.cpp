#include "signatures.hpp"

namespace nioh1fix::runtime {
static bool InstallAnimation(const PeImage& image, const CompatibilityPlan& plan,
                             PatchSet& patches) {
    patches.motionStatus = InstallMotionHooks(image, plan, patches);
    if (patches.motionStatus != PatchStatus::installed) {
        Log("Required motion compensation could not be installed.");
        return false;
    }
    if (!InstallProjectileTiming(image, plan, patches)) return false;
    for (std::size_t i = 0; i < kHooks.size(); ++i) {
        auto& state = patches.hooks[i];
        const auto* mask = i == kCloudCircleIndex ? plan.cloudMask : nullptr;
        state.status = InstallBlockHook(image, kHooks[i], plan.hookBlocks[i],
                                        mask, state, patches.resources);
        if (state.status != PatchStatus::installed) {
            Log(std::string("Required timing hook failed for ") + kHooks[i].name + ".");
            return false;
        }
    }
    patches.textScrollStatus = InstallTextScrollHook(image, plan, patches);
    if (patches.textScrollStatus != PatchStatus::installed) {
        Log("Required text scrolling compensation could not be installed.");
        return false;
    }
    return true;
}

bool VerifyAnimation(const PatchSet& patches) {
    for (const auto& patch : patches.motion) {
        if (!IsApplied(patch)) {
            Log("An animation timing call changed unexpectedly.");
            return false;
        }
    }
    if (!IsApplied(patches.controlScriptTiming.patch) ||
        !IsApplied(patches.postureTiming.patch)) {
        Log("A projectile timing call changed unexpectedly.");
        return false;
    }
    for (std::size_t i = 0; i < kHooks.size(); ++i) {
        if (!IsApplied(patches.hooks[i].patch)) {
            Log(std::string("The ") + kHooks[i].name + " timing block changed unexpectedly.");
            return false;
        }
    }
    if (!IsApplied(patches.textScroll)) {
        Log("The overflow-text scroll update changed unexpectedly.");
        return false;
    }
    return true;
}

static void Restore(const PatchRecord& record) {
    // A protection restore can fail after the replacement bytes were written.
    // Check the actual bytes even if the installer reported failure.
    if (!IsApplied(record)) return;
    if (!PatchCode(record.address, {record.applied.data(), record.size},
                   {record.original.data(), record.size}, "animation rollback"))
        Log("Failed to restore an animation patch during rollback.");
}

bool InstallWithAnimation(const PeImage& image, const CompatibilityPlan& plan,
                          PatchSet& patches, DWORD elapsed) {
    if (InstallAnimation(image, plan, patches) && VerifyAnimation(patches) &&
        InstallCore(image, plan, patches, elapsed)) return true;

    // Leave relay memory valid for any game thread already inside a callback.
    Restore(patches.textScroll);
    for (auto it = patches.hooks.rbegin(); it != patches.hooks.rend(); ++it)
        Restore(it->patch);
    Restore(patches.postureTiming.patch);
    Restore(patches.controlScriptTiming.patch);
    for (auto it = patches.motion.rbegin(); it != patches.motion.rend(); ++it)
        Restore(*it);
    return false;
}
} // namespace nioh1fix::runtime
