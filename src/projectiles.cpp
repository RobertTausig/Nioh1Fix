#include "signatures.hpp"

namespace nioh1fix::runtime {
bool InstallProjectileTiming(const PeImage& image,
    const CompatibilityPlan& plan, PatchSet& patches) {
    auto& posture = patches.postureTiming;
    auto& control = patches.controlScriptTiming;
    control.status = InstallShotControlScriptTiming(image, plan, control, patches.resources);
    if (control.status != PatchStatus::installed) {
        Log("Required Shot lifetime compensation could not be installed.");
        return false;
    }
    posture.status = InstallPostureTiming(image, plan, posture, patches.resources);
    if (posture.status != PatchStatus::installed) {
        Log("Required Shot posture compensation could not be installed.");
        return false;
    }
    return true;
}
} // namespace nioh1fix::runtime
