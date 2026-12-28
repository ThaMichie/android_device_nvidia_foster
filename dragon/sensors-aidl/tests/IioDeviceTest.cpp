// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: IioDevice record layout and the opt-in flush marker,
// against a fake sysfs tree shaped like the cros-ec accel device.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).

#include "../IioDevice.h"

#include <android-base/file.h>
#include <gtest/gtest.h>
#include <sys/stat.h>

#include <cstring>
#include <string>

namespace dragon::sensors {
namespace {

void put(const std::string& path, const std::string& value) {
    ASSERT_TRUE(android::base::WriteStringToFile(value, path)) << path;
}

std::string get(const std::string& path) {
    std::string s;
    android::base::ReadFileToString(path, &s);
    return s;
}

// A cros-ec accel device: x/y/z s16 (index 0-2), optionally the u8 flush flag (index 3),
// timestamp s64 last.
class IioDeviceTest : public ::testing::Test {
  protected:
    void makeDevice(bool withFlush) {
        std::string se = std::string(mDir.path) + "/scan_elements";
        ASSERT_EQ(mkdir(se.c_str(), 0755), 0);
        ASSERT_EQ(mkdir((std::string(mDir.path) + "/buffer").c_str(), 0755), 0);
        int i = 0;
        for (const char* a : {"x", "y", "z"}) {
            std::string b = se + "/in_accel_" + a;
            put(b + "_en", "0");
            put(b + "_type", "le:s16/16>>0");
            put(b + "_index", std::to_string(i++));
        }
        if (withFlush) {
            put(se + "/in_accel_flush_en", "0");
            put(se + "/in_accel_flush_type", "le:u1/8>>0");
            put(se + "/in_accel_flush_index", std::to_string(i++));
        }
        put(se + "/in_timestamp_en", "0");
        put(se + "/in_timestamp_type", "le:s64/64>>0");
        put(se + "/in_timestamp_index", std::to_string(i));
        put(std::string(mDir.path) + "/in_accel_scale", "0.5");
        mDev = IioDevice::openDir(mDir.path, "cros-ec-accel", 0);
        ASSERT_TRUE(mDev->setupScan({"in_accel_x", "in_accel_y", "in_accel_z"}));
    }

    TemporaryDir mDir;
    std::unique_ptr<IioDevice> mDev;
};

TEST_F(IioDeviceTest, FlushChannelEnabledAndLaidOut) {
    makeDevice(true);
    EXPECT_TRUE(mDev->hasFlushMarker());
    EXPECT_EQ(get(std::string(mDir.path) + "/scan_elements/in_accel_flush_en"), "1");
    // x 0, y 2, z 4, flush 6, timestamp 8 (8-aligned): 16 bytes
    EXPECT_EQ(mDev->recordSize(), 16u);
}

TEST_F(IioDeviceTest, FlushRecordRecognisedSampleIsNot) {
    makeDevice(true);
    uint8_t sample[16] = {};
    int16_t v[3] = {100, -200, 300};
    memcpy(sample, v, sizeof(v));
    int64_t ts = 123456789;
    memcpy(sample + 8, &ts, sizeof(ts));
    EXPECT_FALSE(mDev->isFlushRecord(sample));
    EXPECT_DOUBLE_EQ(mDev->value(sample, 0), 50.0);
    EXPECT_EQ(mDev->timestamp(sample), ts);

    uint8_t marker[16] = {};
    marker[6] = 1;
    memcpy(marker + 8, &ts, sizeof(ts));
    EXPECT_TRUE(mDev->isFlushRecord(marker));
}

// Three markers back to back in one read are three flush records, in order.
TEST_F(IioDeviceTest, BackToBackMarkers) {
    makeDevice(true);
    uint8_t buf[5 * 16] = {};
    for (int r : {1, 2, 3}) buf[r * 16 + 6] = 1;  // record 0 and 4 are samples
    int flushes = 0, samples = 0;
    for (size_t o = 0; o + 16 <= sizeof(buf); o += 16) {
        if (mDev->isFlushRecord(buf + o)) flushes++;
        else samples++;
    }
    EXPECT_EQ(flushes, 3);
    EXPECT_EQ(samples, 2);
}

// Negative: a kernel without the flush channel keeps today's layout and never reports a
// flush record, whatever byte 6 holds.
TEST_F(IioDeviceTest, NoFlushChannelUnchangedLayout) {
    makeDevice(false);
    EXPECT_FALSE(mDev->hasFlushMarker());
    EXPECT_EQ(mDev->recordSize(), 16u);  // x, y, z, pad, timestamp at 8
    uint8_t rec[16] = {};
    rec[6] = 1;
    EXPECT_FALSE(mDev->isFlushRecord(rec));
}

}  // namespace
}  // namespace dragon::sensors
