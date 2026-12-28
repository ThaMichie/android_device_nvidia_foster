// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: hard-iron calibration of the magnetometer. The bias (the
// field the tablet's own parts add) is the centre of the samples seen while the tablet turns:
// per axis, the middle of the running minimum and maximum, used once every axis has spanned
// at least kMinSpanUt (a fraction of the earth's field, 25-65 uT), so a still tablet keeps
// reporting "unreliable" instead of a made-up bias. The uncalibrated sensor reports the raw
// field and this bias; the calibrated one the difference.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#pragma once

#include <algorithm>
#include <cfloat>

namespace dragon::sensors {

class MagCalibration {
  public:
    static constexpr float kMinSpanUt = 30.0f;

    void reset() {
        for (int i = 0; i < 3; i++) { mMin[i] = FLT_MAX; mMax[i] = -FLT_MAX; mBias[i] = 0; }
        mValid = false;
    }
    MagCalibration() { reset(); }

    // Feeds one raw sample (uT); returns true once a bias is known.
    bool add(const float raw[3]) {
        bool spanned = true;
        for (int i = 0; i < 3; i++) {
            mMin[i] = std::min(mMin[i], raw[i]);
            mMax[i] = std::max(mMax[i], raw[i]);
            if (mMax[i] - mMin[i] < kMinSpanUt) spanned = false;
        }
        if (spanned) {
            for (int i = 0; i < 3; i++) mBias[i] = (mMin[i] + mMax[i]) / 2;
            mValid = true;
        }
        return mValid;
    }
    bool valid() const { return mValid; }
    const float* bias() const { return mBias; }

  private:
    float mMin[3], mMax[3], mBias[3];
    bool mValid = false;
};

}  // namespace dragon::sensors
