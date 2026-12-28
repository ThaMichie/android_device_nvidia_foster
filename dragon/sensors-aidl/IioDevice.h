// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: one IIO device of the Chrome EC sensor hub (cros-ec-accel,
// -gyro, -mag, -light, -prox, -activity), found by its name, never by its number. Reads and
// writes its sysfs attributes and decodes the records of its buffer (/dev/iio:deviceN) from
// the scan_elements layout the kernel reports, so nothing about the record format is assumed.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace dragon::sensors {

struct IioChannel {
    std::string name;      // scan element name without "_en", e.g. "in_accel_x"
    int index = 0;         // position in the record (scan_elements/<name>_index)
    bool isSigned = false;
    bool bigEndian = false;
    int realBits = 0;
    int storageBits = 0;
    int shift = 0;
    size_t byteOffset = 0; // offset in the record, after alignment
    double scale = 1.0;    // <name>_scale, or the shared scale, or 1
    double offset = 0.0;   // <name>_offset, or the shared offset, or 0
};

class IioDevice {
  public:
    // The device whose sysfs "name" is `name`, or nullptr when there is none.
    static std::unique_ptr<IioDevice> find(const std::string& name);
    // The device in sysfs directory `dir` (tests: a fake directory tree).
    static std::unique_ptr<IioDevice> openDir(const std::string& dir, const std::string& name,
                                              int number);

    const std::string& name() const { return mName; }
    const std::string& sysfsDir() const { return mDir; }
    int number() const { return mNumber; }

    std::optional<std::string> readAttr(const std::string& attr) const;
    bool writeAttr(const std::string& attr, const std::string& value) const;
    std::optional<double> readDouble(const std::string& attr) const;

    // Turns on the given scan elements (by name, without "_en") and the timestamp, turns off
    // every other one, and computes the record layout. Call with the buffer disabled.
    bool setupScan(const std::vector<std::string>& channels);
    const std::vector<IioChannel>& channels() const { return mChannels; }
    size_t recordSize() const { return mRecordSize; }

    // Buffer: opened once (non-blocking) and kept open; enabling only changes sysfs.
    int bufferFd();
    bool enableBuffer(bool on);
    bool bufferEnabled() const { return mEnabled; }

    // Frequencies from sampling_frequency_available, without 0, ascending.
    std::vector<double> availableFrequencies() const;
    bool setFrequency(double hz) const;
    // hwfifo_timeout in seconds: how long the EC may hold samples (batching). Writing it
    // also makes the EC flush its FIFO.
    bool setFifoTimeout(double seconds) const;
    // FIFO capacity the EC reports (hwfifo_watermark_max), 0 when unknown.
    int fifoMax() const;
    // Opt-in flush marker (kernel "ANDROID: iio: cros_ec_sensors: opt-in flush marker"):
    // a scan element named "<type>_flush". When the kernel has it, setupScan() enables it,
    // requestFlush() writes the "flush" attribute, and the EC's marker arrives as a record
    // with the flag set, after every sample queued before the flush.
    bool hasFlushMarker() const { return mFlush.has_value(); }
    bool requestFlush() const;
    bool isFlushRecord(const uint8_t* record) const;

    // Value of channel `i` (scaled, with offset) and the record's timestamp (ns, the EC
    // sensor hub's boottime clock), from one record of recordSize() bytes.
    double value(const uint8_t* record, size_t i) const;
    int64_t timestamp(const uint8_t* record) const;

  private:
    IioDevice(std::string dir, std::string name, int number);
    bool parseChannel(const std::string& base, IioChannel* ch) const;

    std::string mDir;
    std::string mName;
    int mNumber;
    int mFd = -1;
    bool mEnabled = false;
    std::vector<IioChannel> mChannels;
    std::optional<IioChannel> mTimestamp;
    std::optional<IioChannel> mFlush;
    size_t mRecordSize = 0;
};

}  // namespace dragon::sensors
