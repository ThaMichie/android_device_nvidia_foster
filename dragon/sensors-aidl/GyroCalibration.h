// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: zero-rate bias of the gyroscope. The EC applies no gyro
// offset unless told to (and keeps it only in RAM), so the samples carry the BMI160's
// zero-rate offset (up to +-3 deg/s per the datasheet). This estimates it in the HAL, without
// any EC command: over windows of about one second, a window in which the gyroscope is steady
// (low variance, mean within the offset range) AND the accelerometer is still gives the bias
// as the gyro mean. The accelerometer check rejects slow steady turns that the gyroscope
// alone cannot tell from an offset; with no accelerometer samples (no client) nothing is
// estimated. A turn about the vertical axis while lying flat is not visible to either.
// The first accepted window sets the bias, later ones blend in at 1/4.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#pragma once

#include <cstdint>

namespace dragon::sensors {

class GyroCalibration {
  public:
    static constexpr int64_t kWindowNs = 1'000'000'000;
    static constexpr double kMaxVariance = 2.5e-5;   // (rad/s)^2, about 0.29 deg/s RMS
    static constexpr double kMaxMean = 0.1;          // rad/s, about 5.7 deg/s (offset spec +-3)
    static constexpr double kMaxAccelVariance = 1e-3;  // (m/s^2)^2, about 0.03 m/s^2 RMS
    static constexpr int kMinSamples = 10;

    void reset() {
        mValid = false;
        for (int i = 0; i < 3; i++) mBias[i] = 0;
        restart(0);
    }
    GyroCalibration() { reset(); }

    // One accelerometer sample (m/s^2): counted into the current gyro window, if one is open.
    void addAccel(const float a[3]) {
        if (mN == 0) return;
        for (int i = 0; i < 3; i++) {
            mASum[i] += a[i];
            mASumSq[i] += static_cast<double>(a[i]) * a[i];
        }
        mAN++;
    }

    // One raw gyroscope sample (rad/s) at boottime ts (ns).
    void add(const float v[3], int64_t ts) {
        // a window must not span a sensor-off gap: start a new one after a long pause
        if (mN > 0 && ts - mLast > 2 * kWindowNs) restart(ts);
        mLast = ts;
        if (mN == 0) mStart = ts;
        for (int i = 0; i < 3; i++) {
            mSum[i] += v[i];
            mSumSq[i] += static_cast<double>(v[i]) * v[i];
        }
        mN++;
        if (ts - mStart < kWindowNs) return;
        if (mN >= kMinSamples && mAN >= kMinSamples) {
            bool still = true;
            double mean[3] = {0, 0, 0};
            for (int i = 0; i < 3 && still; i++) {
                mean[i] = mSum[i] / mN;
                double var = mSumSq[i] / mN - mean[i] * mean[i];
                still = var < kMaxVariance && mean[i] < kMaxMean && mean[i] > -kMaxMean;
            }
            for (int i = 0; i < 3 && still; i++) {
                double am = mASum[i] / mAN;
                still = mASumSq[i] / mAN - am * am < kMaxAccelVariance;
            }
            if (still) {
                for (int i = 0; i < 3; i++) {
                    mBias[i] = mValid ? static_cast<float>(0.75 * mBias[i] + 0.25 * mean[i])
                                      : static_cast<float>(mean[i]);
                }
                mValid = true;
            }
        }
        restart(ts);
    }
    bool valid() const { return mValid; }
    const float* bias() const { return mBias; }

  private:
    void restart(int64_t ts) {
        mN = 0;
        mAN = 0;
        mStart = ts;
        for (int i = 0; i < 3; i++) { mSum[i] = 0; mSumSq[i] = 0; mASum[i] = 0; mASumSq[i] = 0; }
    }
    float mBias[3];
    bool mValid = false;
    int mN = 0;
    int mAN = 0;
    int64_t mStart = 0;
    int64_t mLast = 0;
    double mSum[3], mSumSq[3];
    double mASum[3], mASumSq[3];
};

}  // namespace dragon::sensors
