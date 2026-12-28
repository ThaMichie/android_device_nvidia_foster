// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: IIO device access. See IioDevice.h.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#define LOG_TAG "sensors-dragon"

#include "IioDevice.h"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parsedouble.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace dragon::sensors {

namespace {
constexpr char kIioDir[] = "/sys/bus/iio/devices";

// "in_accel_x" -> "in_accel": the prefix of attributes shared by the axes of one type.
std::string sharedPrefix(const std::string& name) {
    for (const char* axis : {"_x", "_y", "_z"}) {
        if (android::base::EndsWith(name, axis)) return name.substr(0, name.size() - 2);
    }
    return name;
}
}  // namespace

IioDevice::IioDevice(std::string dir, std::string name, int number)
    : mDir(std::move(dir)), mName(std::move(name)), mNumber(number) {}

std::unique_ptr<IioDevice> IioDevice::find(const std::string& name) {
    std::unique_ptr<DIR, int (*)(DIR*)> d(opendir(kIioDir), closedir);
    if (!d) return nullptr;
    while (dirent* e = readdir(d.get())) {
        int n;
        if (sscanf(e->d_name, "iio:device%d", &n) != 1) continue;
        std::string dir = std::string(kIioDir) + "/" + e->d_name;
        std::string got;
        if (!android::base::ReadFileToString(dir + "/name", &got)) continue;
        if (android::base::Trim(got) == name) {
            return std::unique_ptr<IioDevice>(new IioDevice(dir, name, n));
        }
    }
    return nullptr;
}

std::unique_ptr<IioDevice> IioDevice::openDir(const std::string& dir, const std::string& name,
                                              int number) {
    return std::unique_ptr<IioDevice>(new IioDevice(dir, name, number));
}

std::optional<std::string> IioDevice::readAttr(const std::string& attr) const {
    std::string s;
    if (!android::base::ReadFileToString(mDir + "/" + attr, &s)) return std::nullopt;
    return android::base::Trim(s);
}

bool IioDevice::writeAttr(const std::string& attr, const std::string& value) const {
    if (!android::base::WriteStringToFile(value, mDir + "/" + attr)) {
        PLOG(WARNING) << mName << ": write " << attr << "=" << value;
        return false;
    }
    return true;
}

std::optional<double> IioDevice::readDouble(const std::string& attr) const {
    auto s = readAttr(attr);
    double v;
    if (!s || !android::base::ParseDouble(*s, &v)) return std::nullopt;
    return v;
}

bool IioDevice::parseChannel(const std::string& base, IioChannel* ch) const {
    auto type = readAttr("scan_elements/" + base + "_type");
    auto index = readAttr("scan_elements/" + base + "_index");
    if (!type || !index) return false;
    // e.g. "le:s16/16>>0"; a repeat count ("X2") is not used by the cros-ec devices
    char endian, sign;
    int real, storage, shift;
    if (sscanf(type->c_str(), "%ce:%c%d/%d>>%d", &endian, &sign, &real, &storage, &shift) != 5) {
        LOG(ERROR) << mName << ": cannot parse " << base << "_type '" << *type << "'";
        return false;
    }
    if (storage != 8 && storage != 16 && storage != 32 && storage != 64) return false;
    ch->name = base;
    ch->bigEndian = endian == 'b';
    ch->isSigned = sign == 's';
    ch->realBits = real;
    ch->storageBits = storage;
    ch->shift = shift;
    if (!android::base::ParseInt(*index, &ch->index)) return false;
    std::string prefix = sharedPrefix(base);
    if (auto s = readDouble(base + "_scale")) ch->scale = *s;
    else if (auto s2 = readDouble(prefix + "_scale")) ch->scale = *s2;
    if (auto o = readDouble(base + "_offset")) ch->offset = *o;
    else if (auto o2 = readDouble(prefix + "_offset")) ch->offset = *o2;
    return true;
}

bool IioDevice::setupScan(const std::vector<std::string>& wanted) {
    mChannels.clear();
    mTimestamp.reset();
    mFlush.reset();
    // every scan element off, then the wanted ones and the timestamp on
    std::unique_ptr<DIR, int (*)(DIR*)> d(opendir((mDir + "/scan_elements").c_str()), closedir);
    if (!d) return false;
    std::vector<std::string> all;
    while (dirent* e = readdir(d.get())) {
        std::string f = e->d_name;
        if (android::base::EndsWith(f, "_en")) all.push_back(f.substr(0, f.size() - 3));
    }
    std::string flushBase;
    for (const auto& base : all) {
        if (android::base::EndsWith(base, "_flush")) flushBase = base;
    }
    for (const auto& base : all) {
        bool on = base == "in_timestamp" || (!flushBase.empty() && base == flushBase) ||
                  std::find(wanted.begin(), wanted.end(), base) != wanted.end();
        writeAttr("scan_elements/" + base + "_en", on ? "1" : "0");
    }
    for (const auto& base : wanted) {
        IioChannel ch;
        if (!parseChannel(base, &ch)) {
            LOG(ERROR) << mName << ": no usable scan element " << base;
            return false;
        }
        mChannels.push_back(ch);
    }
    IioChannel ts;
    if (parseChannel("in_timestamp", &ts)) mTimestamp = ts;
    IioChannel fl;
    if (!flushBase.empty()) {
        if (parseChannel(flushBase, &fl)) {
            mFlush = fl;
        } else {
            writeAttr("scan_elements/" + flushBase + "_en", "0");
        }
    }
    // record layout: elements in index order, each aligned to its own storage size
    std::vector<IioChannel*> order;
    for (auto& c : mChannels) order.push_back(&c);
    if (mFlush) order.push_back(&*mFlush);
    if (mTimestamp) order.push_back(&*mTimestamp);
    std::sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->index < b->index; });
    size_t off = 0, maxAlign = 1;
    for (auto* c : order) {
        size_t bytes = c->storageBits / 8;
        off = (off + bytes - 1) / bytes * bytes;
        c->byteOffset = off;
        off += bytes;
        maxAlign = std::max(maxAlign, bytes);
    }
    mRecordSize = (off + maxAlign - 1) / maxAlign * maxAlign;
    writeAttr("buffer/length", "128");
    return mRecordSize > 0;
}

int IioDevice::bufferFd() {
    if (mFd < 0) {
        std::string dev = "/dev/iio:device" + std::to_string(mNumber);
        mFd = open(dev.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (mFd < 0) PLOG(ERROR) << "open " << dev;
    }
    return mFd;
}

bool IioDevice::enableBuffer(bool on) {
    if (on == mEnabled) return true;
    if (!writeAttr("buffer/enable", on ? "1" : "0")) return false;
    mEnabled = on;
    return true;
}

std::vector<double> IioDevice::availableFrequencies() const {
    std::vector<double> out;
    auto s = readAttr("sampling_frequency_available");
    if (!s) return out;
    for (const auto& tok : android::base::Split(*s, " ")) {
        double v;
        if (android::base::ParseDouble(tok, &v) && v > 0) out.push_back(v);
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool IioDevice::setFrequency(double hz) const {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.6f", hz);
    return writeAttr("sampling_frequency", buf);
}

bool IioDevice::setFifoTimeout(double seconds) const {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.6f", seconds);
    return writeAttr("buffer/hwfifo_timeout", buf) || writeAttr("hwfifo_timeout", buf);
}

int IioDevice::fifoMax() const {
    auto s = readAttr("buffer/hwfifo_watermark_max");
    if (!s) s = readAttr("hwfifo_watermark_max");
    int v = 0;
    if (s) android::base::ParseInt(*s, &v);
    return v;
}

namespace {
uint64_t loadRaw(const uint8_t* p, int storageBits, bool bigEndian) {
    uint64_t v = 0;
    int bytes = storageBits / 8;
    for (int i = 0; i < bytes; i++) {
        int b = bigEndian ? i : bytes - 1 - i;
        v = (v << 8) | p[b];
    }
    return v;
}
}  // namespace

double IioDevice::value(const uint8_t* record, size_t i) const {
    const IioChannel& c = mChannels[i];
    uint64_t raw = loadRaw(record + c.byteOffset, c.storageBits, c.bigEndian) >> c.shift;
    int64_t v;
    if (c.realBits >= 64) {
        v = static_cast<int64_t>(raw);
    } else {
        raw &= (uint64_t{1} << c.realBits) - 1;
        if (c.isSigned && (raw >> (c.realBits - 1)) & 1) {
            v = static_cast<int64_t>(raw) - (int64_t{1} << c.realBits);
        } else {
            v = static_cast<int64_t>(raw);
        }
    }
    return (static_cast<double>(v) + c.offset) * c.scale;
}

bool IioDevice::requestFlush() const {
    return writeAttr("buffer/flush", "1") || writeAttr("flush", "1");
}

bool IioDevice::isFlushRecord(const uint8_t* record) const {
    if (!mFlush) return false;
    uint64_t raw = loadRaw(record + mFlush->byteOffset, mFlush->storageBits,
                           mFlush->bigEndian) >> mFlush->shift;
    if (mFlush->realBits < 64) raw &= (uint64_t{1} << mFlush->realBits) - 1;
    return raw != 0;
}

int64_t IioDevice::timestamp(const uint8_t* record) const {
    if (!mTimestamp) return 0;
    return static_cast<int64_t>(
            loadRaw(record + mTimestamp->byteOffset, mTimestamp->storageBits, mTimestamp->bigEndian));
}

}  // namespace dragon::sensors
