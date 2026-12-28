// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: matches the EC's flush markers to flush() calls.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>

namespace dragon::sensors {

// One per EC sensor device. Each flush() that asked the EC for a marker queues its sensor
// handle; the EC sends the markers in the same order, so the n-th marker belongs to the
// n-th entry. Sensors that share a device (gyro and uncalibrated gyro, mag and uncalibrated
// mag) share the queue.
//
// An entry whose flush is no longer expected (the sensor was deactivated, or its flush was
// completed by the timeout) cannot simply be removed: its marker may still arrive, and it
// would then complete the next sensor's flush before that sensor's pre-flush samples. It
// becomes a tombstone instead, which its marker pops without a completion. A tombstone can
// only make a completion late, never early.
//
// Not thread safe: guarded by Sensors::mLock.
class FlushQueue {
  public:
    static constexpr int32_t kNone = 0;  // sensor handles start at 1
    static constexpr size_t kMaxEntries = 256;

    // false when full (markers lost for a long time): the caller uses the drain path
    bool push(int32_t handle) {
        if (mEntries.size() >= kMaxEntries) return false;
        mEntries.push_back(handle);
        return true;
    }

    // undo the last push when its marker could not be requested
    void popLast() {
        if (!mEntries.empty()) mEntries.pop_back();
    }

    // a marker arrived: the handle whose flush it completes, or kNone (tombstone, or a
    // marker nobody asked for)
    int32_t onMarker() {
        if (mEntries.empty()) return kNone;
        int32_t h = mEntries.front();
        mEntries.pop_front();
        return h;
    }

    // the handle's queued flushes are no longer expected: their markers pop silently
    void cancel(int32_t handle) {
        for (auto& h : mEntries) {
            if (h == handle) h = kNone;
        }
    }

    // only where no queued marker can arrive any more (the device's buffer is off)
    void clear() { mEntries.clear(); }

    size_t size() const { return mEntries.size(); }

  private:
    std::deque<int32_t> mEntries;
};

}  // namespace dragon::sensors
