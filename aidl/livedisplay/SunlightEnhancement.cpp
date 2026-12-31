/*
 * SPDX-FileCopyrightText: 2019-2025 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <livedisplay/samsung/SunlightEnhancement.h>
#include <unistd.h>

#include <fstream>

using android::base::ParseInt;
using android::base::ReadFileToString;
using android::base::Trim;
using android::base::WriteStringToFile;

namespace aidl {
namespace vendor {
namespace lineage {
namespace livedisplay {
namespace samsung {

// Note: Exynos method is also available on Qualcomm
static constexpr const char* kSREPath = "/sys/class/mdnie/mdnie/outdoor";

// Panels with a high brightness mode: at level 6, the kernel uses it as long as the brightness is
// at its maximum. Samsung's software sets that level in bright sunlight.
static constexpr const char* kPanelLevelPath = "/sys/class/lcd/panel/panel/auto_brightness";
static constexpr const char* kPanelLevelSunlight = "6";
static constexpr const char* kPanelLevelNormal = "0";

bool SunlightEnhancement::isSupported() {
    std::fstream file(kSREPath, file.in | file.out);
    return file.good();
}

// Methods from ::aidl::vendor::lineage::livedisplay::BnSunlightEnhancement follow.
ndk::ScopedAStatus SunlightEnhancement::getEnabled(bool* _aidl_return) {
    std::string tmp;
    int32_t contents = 0;

    if (!ReadFileToString(kSREPath, &tmp)) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }
    ParseInt(Trim(tmp), &contents);  // stays 0 if it is no number

    *_aidl_return = contents == 1;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus SunlightEnhancement::setEnabled(bool enabled) {
    if (!WriteStringToFile(enabled ? "1" : "0", kSREPath, true)) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }

    // Not every panel has it, and the picture is right without it, too.
    if (access(kPanelLevelPath, W_OK) == 0 &&
        !WriteStringToFile(enabled ? kPanelLevelSunlight : kPanelLevelNormal, kPanelLevelPath,
                           true)) {
        PLOG(WARNING) << "Failed to set the brightness level of the panel";
    }

    return ndk::ScopedAStatus::ok();
}

}  // namespace samsung
}  // namespace livedisplay
}  // namespace lineage
}  // namespace vendor
}  // namespace aidl
