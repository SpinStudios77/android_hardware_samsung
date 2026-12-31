/*
 * SPDX-FileCopyrightText: 2019-2025 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <android-base/file.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <livedisplay/samsung/DisplayColorCalibration.h>

#include <unistd.h>

#include <fstream>

using android::base::ParseInt;
using android::base::ReadFileToString;
using android::base::Split;
using android::base::Trim;
using android::base::WriteStringToFile;

namespace aidl {
namespace vendor {
namespace lineage {
namespace livedisplay {
namespace samsung {

// Samsung mDNIe RGB sensor calibration (newer Samsung kernels), range 1-255.
static constexpr const char* kRGBPath = "/sys/class/mdnie/mdnie/sensorRGB";

// KCAL (MDSS PCC) RGB calibration, used when sensorRGB is missing (e.g. msm8974 kernels with
// KCAL such as the Galaxy Note 3's). Range kcal_min-256. It runs in the display hardware, so
// LiveDisplay no longer falls back to a SurfaceFlinger color matrix, which forces GPU
// composition on HWC 1.x devices.
static constexpr const char* kKcalPath = "/sys/devices/platform/kcal_ctrl.0/kcal";
static constexpr const char* kKcalEnablePath = "/sys/devices/platform/kcal_ctrl.0/kcal_enable";
static constexpr const char* kKcalMinPath = "/sys/devices/platform/kcal_ctrl.0/kcal_min";
static constexpr int32_t kKcalMax = 256;

/**
 * @brief Checks whether a sysfs node can be opened for reading and writing.
 * @param path the node's path
 * @return true if the node exists and is readable and writable
 */
static bool isReadWrite(const char* path) {
    std::fstream file(path, file.in | file.out);
    return file.good();
}

/**
 * @brief Tells whether this device uses KCAL instead of mDNIe sensorRGB.
 *
 * Only checks that the KCAL node exists: init gives it to the system user in "on boot", which
 * can run after this service started, so a write-access check could wrongly report no support.
 * @return true when sensorRGB isn't usable and the KCAL node exists
 */
static bool useKcal() {
    return !isReadWrite(kRGBPath) && access(kKcalPath, F_OK) == 0;
}

/**
 * @brief Returns the RGB calibration node this device uses.
 * @return the KCAL node when useKcal(), otherwise the mDNIe sensorRGB node
 */
static const char* rgbPath() {
    return useKcal() ? kKcalPath : kRGBPath;
}

/**
 * @brief Tells whether RGB calibration is available (mDNIe sensorRGB or KCAL).
 * @return true if sensorRGB is readable and writable, or the KCAL node exists
 */
bool DisplayColorCalibration::isSupported() {
    return isReadWrite(kRGBPath) || useKcal();
}

// Methods from ::aidl::vendor::lineage::livedisplay::BnDisplayColorCalibration follow.

/**
 * @brief Highest value of one color channel.
 * @param _aidl_return receives 256 for KCAL, 255 for mDNIe sensorRGB
 * @return ok
 */
ndk::ScopedAStatus DisplayColorCalibration::getMaxValue(int32_t* _aidl_return) {
    *_aidl_return = useKcal() ? kKcalMax : 255;
    return ndk::ScopedAStatus::ok();
}

/**
 * @brief Lowest value of one color channel.
 * @param _aidl_return receives KCAL's kcal_min (the driver clamps lower values to it), or 1 for
 *        mDNIe sensorRGB
 * @return ok
 */
ndk::ScopedAStatus DisplayColorCalibration::getMinValue(int32_t* _aidl_return) {
    int32_t min = 1;
    std::string tmp;

    if (useKcal() && ReadFileToString(kKcalMinPath, &tmp)) {
        ParseInt(Trim(tmp), &min);  // stays 1 if it is no number
    }

    *_aidl_return = min;
    return ndk::ScopedAStatus::ok();
}

/**
 * @brief Reads the current calibration.
 * @param _aidl_return receives the red, green and blue values
 * @return ok, or EX_UNSUPPORTED_OPERATION if the node can't be read
 */
ndk::ScopedAStatus DisplayColorCalibration::getCalibration(std::vector<int32_t>* _aidl_return) {
    std::vector<int32_t> rgb;
    std::string tmp;

    if (ReadFileToString(rgbPath(), &tmp)) {
        std::vector<std::string> colors = Split(Trim(tmp), " ");
        for (const std::string& color : colors) {
            int32_t value;
            if (!ParseInt(color, &value)) {
                return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
            }
            rgb.push_back(value);
        }
    } else {
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }

    *_aidl_return = rgb;
    return ndk::ScopedAStatus::ok();
}

/**
 * @brief Applies a calibration; for KCAL, also makes sure KCAL is enabled.
 * @param rgb the red, green and blue values, within getMinValue()-getMaxValue()
 * @return ok, or EX_UNSUPPORTED_OPERATION if the node can't be written
 */
ndk::ScopedAStatus DisplayColorCalibration::setCalibration(const std::vector<int32_t>& rgb) {
    std::string contents;
    const bool kcal = useKcal();

    for (const int32_t& color : rgb) {
        contents += std::to_string(color) + " ";
    }

    if (kcal) {
        WriteStringToFile("1", kKcalEnablePath, true);
    }

    if (!WriteStringToFile(Trim(contents), kcal ? kKcalPath : kRGBPath, true)) {
        return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }

    return ndk::ScopedAStatus::ok();
}

}  // namespace samsung
}  // namespace livedisplay
}  // namespace lineage
}  // namespace vendor
}  // namespace aidl
