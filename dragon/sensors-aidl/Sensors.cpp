// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: ISensors over the Chrome EC sensor hub. See Sensors.h.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#define LOG_TAG "sensors-dragon"

#include "Sensors.h"

#include <android-base/logging.h>
#include <android-base/parsedouble.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <cutils/ashmem.h>
#include <fcntl.h>
#include <hardware_legacy/power.h>
#include <linux/iio/events.h>
#include <linux/iio/types.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>

namespace dragon::sensors {

using ::aidl::android::hardware::sensors::SensorStatus;
using ::android::hardware::EventFlag;
using Payload = Event::EventPayload;

namespace {

constexpr char kWakeLockName[] = "SensorsHAL_WAKEUP";
// Without the kernel's flush marker: the EC pushes its FIFO as soon as hwfifo_timeout is
// written; the samples reach the buffer within a few ms. A flush completes once the buffers
// are drained after this long.
constexpr int64_t kFlushDrainNs = 30'000'000;
// With the marker, a flush completes when the marker record is read; this only bounds the
// wait if a marker is ever lost.
constexpr int64_t kFlushMarkerTimeoutNs = 1'000'000'000;

Event flushComplete(int32_t handle) {
    Event e;
    e.timestamp = 0;
    e.sensorHandle = handle;
    e.sensorType = SensorType::META_DATA;
    Payload::MetaData meta;
    meta.what = Payload::MetaData::MetaDataEventType::META_DATA_FLUSH_COMPLETE;
    e.payload.set<Payload::Tag::meta>(meta);
    return e;
}
constexpr int64_t kWakeLockTimeoutNs = int64_t{ISensors::WAKE_LOCK_TIMEOUT_SECONDS} * 1'000'000'000;
constexpr float kGaussToMicroTesla = 100.0f;
constexpr float kProxNearCm = 0.0f, kProxFarCm = 5.0f;
constexpr uint32_t kTagKick = 0xffff0001u, kTagActivity = 0xffff0002u;

// Direct reports: Android's sensors_event_t layout, 104 bytes (hardware/sensors.h):
// version, sensor (the report token), type, atomic counter, timestamp, 16 data words,
// flags, 3 reserved words.
constexpr size_t kDirectEventSize = 104;
constexpr size_t kDirectOffCounter = 12, kDirectOffTimestamp = 16, kDirectOffData = 24;
// nominal rates of ISensors::RateLevel NORMAL, FAST, VERY_FAST (ISensors.aidl)
constexpr double kDirectRateHz[] = {0, 50, 200, 800};

int32_t directMaxRate(double maxHz) {
    int32_t level = 0;
    for (int32_t l = 1; l <= 3; l++) {
        if (maxHz >= kDirectRateHz[l]) level = l;
    }
    return level;
}

int64_t boottimeNs() {
    timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return int64_t{ts.tv_sec} * 1'000'000'000 + ts.tv_nsec;
}

ndk::ScopedAStatus badValue() {
    return ndk::ScopedAStatus::fromServiceSpecificError(ISensors::ERROR_BAD_VALUE);
}

ndk::ScopedAStatus unsupported() {
    return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

int32_t reportingMode(const SensorInfo& info) {
    return info.flags & SensorInfo::SENSOR_FLAG_BITS_MASK_REPORTING_MODE;
}

// "a,b,c,d,e,f,g,h,i" (row-major, device axes -> Android axes); the identity otherwise
void readMatrix(const char* key, float m[9]) {
    std::string s = android::base::GetProperty(
            std::string("ro.vendor.sensors.dragon.") + key + ".matrix", "");
    if (s.empty()) return;
    auto parts = android::base::Split(s, ",");
    float v[9];
    bool ok = parts.size() == 9;
    for (size_t i = 0; ok && i < 9; i++) {
        double d;
        ok = android::base::ParseDouble(android::base::Trim(parts[i]), &d);
        v[i] = static_cast<float>(d);
    }
    if (!ok) {
        LOG(ERROR) << key << ": bad matrix '" << s << "', using the identity";
        return;
    }
    std::copy(v, v + 9, m);
}

Payload::Vec3 vec3(float x, float y, float z, SensorStatus status) {
    Payload::Vec3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    v.status = status;
    return v;
}

Payload::Uncal uncal(const float raw[3], const float bias[3]) {
    Payload::Uncal u;
    u.x = raw[0];
    u.y = raw[1];
    u.z = raw[2];
    u.xBias = bias[0];
    u.yBias = bias[1];
    u.zBias = bias[2];
    return u;
}

}  // namespace

Sensors::Sensors() {
    mEpollFd = epoll_create1(EPOLL_CLOEXEC);
    mKickFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    epoll_event ev{.events = EPOLLIN, .data = {.u32 = kTagKick}};
    epoll_ctl(mEpollFd, EPOLL_CTL_ADD, mKickFd, &ev);
    mProxNear = android::base::GetIntProperty("ro.vendor.sensors.dragon.prox.near", 1000);
    mProxFar = android::base::GetIntProperty("ro.vendor.sensors.dragon.prox.far", 800);
    mProxNearLow = android::base::GetIntProperty("ro.vendor.sensors.dragon.prox.near_low", 20);
    mProxFarLow = android::base::GetIntProperty("ro.vendor.sensors.dragon.prox.far_low", 30);
    discover();
    mReader = std::thread(&Sensors::readerLoop, this);
}

Sensors::~Sensors() {
    mRunning = false;
    kick();
    if (mReader.joinable()) mReader.join();
    stopWakeLockThread();
    if (mEventFlag) EventFlag::deleteEventFlag(&mEventFlag);
}

int Sensors::addDevice(const char* name, const char* matrixKey,
                       const std::vector<std::string>& channels) {
    auto iio = IioDevice::find(name);
    if (!iio) {
        LOG(WARNING) << "no IIO device " << name;
        return -1;
    }
    iio->writeAttr("buffer/enable", "0");
    if (!iio->setupScan(channels) || iio->bufferFd() < 0) {
        LOG(ERROR) << name << ": cannot set up its buffer";
        return -1;
    }
    Device d;
    auto freqs = iio->availableFrequencies();
    if (freqs.empty()) {
        LOG(ERROR) << name << ": no sampling frequencies";
        return -1;
    }
    d.minHz = freqs.front();
    d.maxHz = freqs.back();
    iio->setFrequency(0);
    if (matrixKey) readMatrix(matrixKey, d.matrix);
    d.buf.resize(iio->recordSize() * 64);
    int index = static_cast<int>(mDevices.size());
    epoll_event ev{.events = EPOLLIN, .data = {.u32 = static_cast<uint32_t>(index)}};
    if (epoll_ctl(mEpollFd, EPOLL_CTL_ADD, iio->bufferFd(), &ev) != 0) {
        PLOG(ERROR) << name << ": epoll";
        return -1;
    }
    LOG(INFO) << name << " is iio:device" << iio->number() << ", " << d.minHz << "-" << d.maxHz
              << " Hz, record " << iio->recordSize() << " bytes, FIFO " << iio->fifoMax()
              << ", flush marker " << (iio->hasFlushMarker() ? "yes" : "no");
    d.iio = std::move(iio);
    mDevices.push_back(std::move(d));
    return index;
}

void Sensors::addSensor(Kind kind, int dev, SensorType type, const char* name,
                        const char* vendor, float maxRange, float resolution, float powerMa,
                        int32_t flags) {
    Sensor s;
    s.kind = kind;
    s.dev = dev;
    SensorInfo& i = s.info;
    i.sensorHandle = static_cast<int32_t>(mSensors.size()) + 1;
    i.name = name;
    i.vendor = vendor;
    i.version = 1;
    i.type = type;
    i.maxRange = maxRange;
    i.resolution = resolution;
    i.power = powerMa;
    i.flags = flags;
    if (dev >= 0) {
        const Device& d = mDevices[dev];
        i.minDelayUs = static_cast<int32_t>(std::ceil(1e6 / d.maxHz));
        i.maxDelayUs = static_cast<int32_t>(std::floor(1e6 / d.minHz));
        // the EC has one FIFO shared by all its sensors
        i.fifoMaxEventCount = d.iio->fifoMax();
        i.fifoReservedEventCount = 0;
        s.periodNs = int64_t{i.minDelayUs} * 1000 * 4;
        if (reportingMode(i) == SensorInfo::SENSOR_FLAG_BITS_CONTINUOUS_MODE &&
            (kind == Kind::kAccel || kind == Kind::kGyro || kind == Kind::kGyroUncal ||
             kind == Kind::kMag || kind == Kind::kMagUncal)) {
            s.directMaxRate = directMaxRate(d.maxHz);
            if (s.directMaxRate > 0) {
                i.flags |= SensorInfo::SENSOR_FLAG_BITS_DIRECT_CHANNEL_ASHMEM |
                           (s.directMaxRate << SensorInfo::SENSOR_FLAG_SHIFT_DIRECT_REPORT);
            }
        }
    } else {
        i.minDelayUs = -1;  // one-shot
        i.maxDelayUs = 0;
    }
    mSensors.push_back(s);
}

void Sensors::discover() {
    using F = SensorInfo;
    constexpr int32_t kContinuous = F::SENSOR_FLAG_BITS_CONTINUOUS_MODE;
    constexpr int32_t kOnChange = F::SENSOR_FLAG_BITS_ON_CHANGE_MODE;
    // 16-bit samples: full scale is 32768 steps of the reported scale
    int accel = addDevice("cros-ec-accel", "accel", {"in_accel_x", "in_accel_y", "in_accel_z"});
    if (accel >= 0) {
        float step = mDevices[accel].iio->channels()[0].scale;
        addSensor(Kind::kAccel, accel, SensorType::ACCELEROMETER, "BMI160 Accelerometer",
                  "Bosch", step * 32768, step, 0.18f, kContinuous);
    }
    int gyro = addDevice("cros-ec-gyro", "anglvel",
                         {"in_anglvel_x", "in_anglvel_y", "in_anglvel_z"});
    if (gyro >= 0) {
        float step = mDevices[gyro].iio->channels()[0].scale;
        addSensor(Kind::kGyro, gyro, SensorType::GYROSCOPE, "BMI160 Gyroscope", "Bosch",
                  step * 32768, step, 0.85f, kContinuous);
        addSensor(Kind::kGyroUncal, gyro, SensorType::GYROSCOPE_UNCALIBRATED,
                  "BMI160 Gyroscope (uncalibrated)", "Bosch", step * 32768, step, 0.85f,
                  kContinuous);
    }
    int mag = addDevice("cros-ec-mag", "magn", {"in_magn_x", "in_magn_y", "in_magn_z"});
    if (mag >= 0) {
        float step = mDevices[mag].iio->channels()[0].scale * kGaussToMicroTesla;
        addSensor(Kind::kMag, mag, SensorType::MAGNETIC_FIELD, "BMM150 Magnetometer", "Bosch",
                  step * 32768, step, 0.5f, kContinuous);
        addSensor(Kind::kMagUncal, mag, SensorType::MAGNETIC_FIELD_UNCALIBRATED,
                  "BMM150 Magnetometer (uncalibrated)", "Bosch", step * 32768, step, 0.5f,
                  kContinuous);
    }
    int light = addDevice("cros-ec-light", nullptr, {"in_illuminance"});
    if (light >= 0) {
        addSensor(Kind::kLight, light, SensorType::LIGHT, "Si1141 Light", "SiLabs", 65535.0f,
                  1.0f, 0.06f, kOnChange);
    }
    int prox = addDevice("cros-ec-prox", nullptr, {"in_proximity"});
    if (prox >= 0) {
        // binary, as Android's proximity sensors are: 0 cm near, 5 cm far (see the thresholds
        // in dragon-sensors.mk; the Si1141 only sees touch range through the window)
        addSensor(Kind::kProx, prox, SensorType::PROXIMITY, "Si1141 Proximity", "SiLabs",
                  kProxFarCm, kProxFarCm, 0.49f, kOnChange);
    }
    // significant motion: the EC's own still -> moving detector (cros-ec-activity)
    mActivity = IioDevice::find("cros-ec-activity");
    if (mActivity && mActivity->readAttr("events/in_activity_still_change_falling_en")) {
        std::string dev = "/dev/iio:device" + std::to_string(mActivity->number());
        int fd = open(dev.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd >= 0 && ioctl(fd, IIO_GET_EVENT_FD_IOCTL, &mActivityFd) == 0) {
            fcntl(mActivityFd, F_SETFL, O_NONBLOCK);
            fcntl(mActivityFd, F_SETFD, FD_CLOEXEC);
            epoll_event ev{.events = EPOLLIN, .data = {.u32 = kTagActivity}};
            epoll_ctl(mEpollFd, EPOLL_CTL_ADD, mActivityFd, &ev);
            mActivity->writeAttr("events/in_activity_still_change_falling_en", "0");
            addSensor(Kind::kSigMotion, -1, SensorType::SIGNIFICANT_MOTION,
                      "Significant motion", "Google", 1.0f, 1.0f, 0.18f,
                      F::SENSOR_FLAG_BITS_ONE_SHOT_MODE | F::SENSOR_FLAG_BITS_WAKE_UP);
        } else {
            PLOG(ERROR) << "cros-ec-activity: no event fd";
            mActivityFd = -1;
        }
        if (fd >= 0) close(fd);  // the event fd stays valid on its own
    } else {
        LOG(INFO) << "no cros-ec-activity device: no significant motion sensor";
    }
    LOG(INFO) << mSensors.size() << " sensors";
}

Sensor* Sensors::find(int32_t handle) {
    if (handle < 1 || handle > static_cast<int32_t>(mSensors.size())) return nullptr;
    return &mSensors[handle - 1];
}

void Sensors::applyDevice(int dev) {
    Device& d = mDevices[dev];
    int64_t period = INT64_MAX, latency = INT64_MAX;
    for (const auto& s : mSensors) {
        if (s.dev != dev) continue;
        if (s.active) {
            period = std::min(period, s.periodNs);
            latency = std::min(latency, s.latencyNs);
        }
        for (const auto& [ch, r] : s.direct) {
            period = std::min(period, r.periodNs);
            latency = 0;  // a direct client reads its memory at its own pace: no batching
        }
    }
    if (period == INT64_MAX) {
        // no client: buffer off and the EC stops sampling the sensor; no queued flush
        // marker can arrive any more
        d.iio->enableBuffer(false);
        d.flushQueue.clear();
        if (d.appliedHz != 0) d.iio->setFrequency(0);
        d.appliedHz = 0;
        d.appliedLatencyNs = -1;
        return;
    }
    double hz = std::clamp(1e9 / static_cast<double>(period), d.minHz, d.maxHz);
    if (hz != d.appliedHz && d.iio->setFrequency(hz)) d.appliedHz = hz;
    if (latency != d.appliedLatencyNs &&
        d.iio->setFifoTimeout(static_cast<double>(latency) / 1e9)) {
        d.appliedLatencyNs = latency;
    }
    d.iio->enableBuffer(true);
}

bool Sensors::setSigMotion(bool on) {
    return mActivity && mActivity->writeAttr("events/in_activity_still_change_falling_en",
                                             on ? "1" : "0");
}

void Sensors::kick() {
    uint64_t one = 1;
    if (write(mKickFd, &one, sizeof(one)) < 0 && errno != EAGAIN) PLOG(WARNING) << "kick";
}

ndk::ScopedAStatus Sensors::getSensorsList(std::vector<SensorInfo>* ret) {
    std::lock_guard l(mLock);
    ret->clear();
    for (const auto& s : mSensors) ret->push_back(s.info);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::activate(int32_t handle, bool enabled) {
    std::lock_guard l(mLock);
    Sensor* s = find(handle);
    if (!s) return badValue();
    if (s->active == enabled) return ndk::ScopedAStatus::ok();
    if (s->kind == Kind::kSigMotion) {
        if (!setSigMotion(enabled)) return badValue();
        s->active = enabled;
        return ndk::ScopedAStatus::ok();
    }
    s->active = enabled;
    s->haveLast = false;  // on-change: the first value after activation is always reported
    if (!enabled) {
        s->pendingFlushes = 0;
        s->flushDeadlineNs = 0;
        // its markers may still arrive: they must not complete another sensor's flush
        mDevices[s->dev].flushQueue.cancel(handle);
    }
    if (s->kind == Kind::kProx) mProxIsNear = false;
    applyDevice(s->dev);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::batch(int32_t handle, int64_t samplingPeriodNs,
                                  int64_t maxReportLatencyNs) {
    std::lock_guard l(mLock);
    Sensor* s = find(handle);
    if (!s || samplingPeriodNs < 0 || maxReportLatencyNs < 0) return badValue();
    if (s->dev < 0) return ndk::ScopedAStatus::ok();  // one-shot: nothing to configure
    s->periodNs = std::clamp(samplingPeriodNs, int64_t{s->info.minDelayUs} * 1000,
                             int64_t{s->info.maxDelayUs} * 1000);
    s->latencyNs = s->info.fifoMaxEventCount > 0 ? maxReportLatencyNs : 0;
    if (s->active) applyDevice(s->dev);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::flush(int32_t handle) {
    std::lock_guard l(mLock);
    Sensor* s = find(handle);
    if (!s || !s->active || s->dev < 0 ||
        reportingMode(s->info) == SensorInfo::SENSOR_FLAG_BITS_ONE_SHOT_MODE) {
        return badValue();
    }
    Device& d = mDevices[s->dev];
    int64_t deadline;
    bool marker = d.iio->hasFlushMarker() && d.flushQueue.push(handle);
    if (marker && !d.iio->requestFlush()) {
        d.flushQueue.popLast();  // no marker was requested for it
        LOG(WARNING) << "flush request failed for sensor " << handle << ": drain path";
        marker = false;
    }
    if (marker) {
        // the EC's flush marker reaches the buffer after every sample queued before it
        deadline = boottimeNs() + kFlushMarkerTimeoutNs;
    } else {
        // rewriting hwfifo_timeout makes the EC send its FIFO now (cros_ec_sensors_core);
        // the flush is complete when the buffers have been drained after kFlushDrainNs
        d.iio->setFifoTimeout(static_cast<double>(std::max<int64_t>(d.appliedLatencyNs, 0)) /
                              1e9);
        deadline = boottimeNs() + kFlushDrainNs;
    }
    s->pendingFlushes++;
    if (s->flushDeadlineNs == 0) s->flushDeadlineNs = deadline;
    if (mFlushDeadlineNs == 0 || s->flushDeadlineNs < mFlushDeadlineNs) {
        mFlushDeadlineNs = s->flushDeadlineNs;
        kick();
    }
    return ndk::ScopedAStatus::ok();
}

void Sensors::readDevice(int dev, std::vector<Event>* out) {
    Device& d = mDevices[dev];
    const size_t rec = d.iio->recordSize();
    bool any = false;
    for (const auto& s : mSensors) any |= s.dev == dev && (s.active || !s.direct.empty());
    for (;;) {
        ssize_t n = read(d.iio->bufferFd(), d.buf.data(), d.buf.size());
        if (n <= 0) {
            if (n < 0 && errno != EAGAIN && errno != EINTR) PLOG(WARNING) << "read";
            break;
        }
        if (!any) {  // left over from before the last client went away
            d.flushQueue.clear();
            continue;
        }
        for (size_t o = 0; o + rec <= static_cast<size_t>(n); o += rec) {
            const uint8_t* r = d.buf.data() + o;
            if (d.iio->isFlushRecord(r)) {
                // every sample queued before this flush has been read above
                // (a tombstone or an unrequested marker gives kNone: no completion)
                int32_t h = d.flushQueue.onMarker();
                Sensor* fs = h != FlushQueue::kNone ? find(h) : nullptr;
                if (fs && fs->pendingFlushes > 0) {
                    fs->pendingFlushes--;
                    out->push_back(flushComplete(h));
                    if (fs->pendingFlushes == 0) fs->flushDeadlineNs = 0;
                }
                continue;
            }
            int64_t ts = d.iio->timestamp(r);
            if (ts <= 0) ts = boottimeNs();
            float v[3] = {};
            size_t nch = d.iio->channels().size();
            if (nch == 3) {
                float raw[3];
                for (int c = 0; c < 3; c++) raw[c] = static_cast<float>(d.iio->value(r, c));
                const float* m = d.matrix;
                for (int c = 0; c < 3; c++)
                    v[c] = m[3 * c] * raw[0] + m[3 * c + 1] * raw[1] + m[3 * c + 2] * raw[2];
            } else {
                v[0] = static_cast<float>(d.iio->value(r, 0));
            }
            bool magCalUpdated = false, gyroCalUpdated = false;
            for (auto& s : mSensors) {
                if (s.dev != dev || (!s.active && s.direct.empty())) continue;
                Event e;
                e.timestamp = ts;
                e.sensorHandle = s.info.sensorHandle;
                e.sensorType = s.info.type;
                switch (s.kind) {
                    case Kind::kAccel:
                        mGyroCal.addAccel(v);  // stillness check for the gyro bias
                        e.payload.set<Payload::Tag::vec3>(
                                vec3(v[0], v[1], v[2], SensorStatus::ACCURACY_HIGH));
                        break;
                    case Kind::kGyro:
                    case Kind::kGyroUncal: {
                        // the EC applies no gyro offset: the bias is estimated here while
                        // the tablet is still (GyroCalibration.h)
                        if (!gyroCalUpdated) {
                            mGyroCal.add(v, ts);
                            gyroCalUpdated = true;
                        }
                        const float* b = mGyroCal.bias();
                        if (s.kind == Kind::kGyro) {
                            e.payload.set<Payload::Tag::vec3>(vec3(
                                    v[0] - b[0], v[1] - b[1], v[2] - b[2],
                                    mGyroCal.valid() ? SensorStatus::ACCURACY_HIGH
                                                     : SensorStatus::ACCURACY_MEDIUM));
                        } else {
                            e.payload.set<Payload::Tag::uncal>(uncal(v, b));
                        }
                        break;
                    }
                    case Kind::kMag:
                    case Kind::kMagUncal: {
                        float ut[3] = {v[0] * kGaussToMicroTesla, v[1] * kGaussToMicroTesla,
                                       v[2] * kGaussToMicroTesla};
                        if (!magCalUpdated) {
                            mMagCal.add(ut);
                            magCalUpdated = true;
                        }
                        const float* b = mMagCal.bias();
                        if (s.kind == Kind::kMag) {
                            e.payload.set<Payload::Tag::vec3>(vec3(
                                    ut[0] - b[0], ut[1] - b[1], ut[2] - b[2],
                                    mMagCal.valid() ? SensorStatus::ACCURACY_MEDIUM
                                                    : SensorStatus::UNRELIABLE));
                        } else {
                            e.payload.set<Payload::Tag::uncal>(uncal(ut, b));
                        }
                        break;
                    }
                    case Kind::kLight:
                        if (s.haveLast && s.last == v[0]) continue;
                        e.payload.set<Payload::Tag::scalar>(v[0]);
                        break;
                    case Kind::kProx: {
                        // near on a saturated or a blocked reading, with hysteresis
                        bool near = mProxIsNear
                                ? (v[0] >= mProxFar || v[0] <= mProxFarLow)
                                : (v[0] >= mProxNear || v[0] <= mProxNearLow);
                        float cm = near ? kProxNearCm : kProxFarCm;
                        mProxIsNear = near;
                        if (s.haveLast && s.last == cm) continue;
                        e.payload.set<Payload::Tag::scalar>(cm);
                        v[0] = cm;
                        break;
                    }
                    case Kind::kSigMotion:
                        continue;
                }
                if (s.kind == Kind::kLight || s.kind == Kind::kProx) {
                    s.haveLast = true;
                    s.last = v[0];
                }
                if (!s.direct.empty()) writeDirect(s, e);
                if (s.active) out->push_back(std::move(e));
            }
        }
    }
}

void Sensors::readActivity(std::vector<Event>* out) {
    iio_event_data ev;
    while (read(mActivityFd, &ev, sizeof(ev)) == sizeof(ev)) {
        if (IIO_EVENT_CODE_EXTRACT_CHAN_TYPE(ev.id) != IIO_ACTIVITY ||
            IIO_EVENT_CODE_EXTRACT_MODIFIER(ev.id) != IIO_MOD_STILL ||
            IIO_EVENT_CODE_EXTRACT_DIR(ev.id) != IIO_EV_DIR_FALLING) {
            continue;
        }
        for (auto& s : mSensors) {
            if (s.kind != Kind::kSigMotion || !s.active) continue;
            Event e;
            e.timestamp = ev.timestamp > 0 ? ev.timestamp : boottimeNs();
            e.sensorHandle = s.info.sensorHandle;
            e.sensorType = s.info.type;
            e.payload.set<Payload::Tag::scalar>(1.0f);
            out->push_back(std::move(e));
            // one-shot: off after its event
            s.active = false;
            setSigMotion(false);
        }
    }
}

void Sensors::post(std::vector<Event>& events) {
    if (events.empty() || !mEventQueue || !mEventFlag) return;
    int64_t wakeups = 0;
    for (const auto& e : events) {
        Sensor* s = find(e.sensorHandle);
        if (e.sensorType != SensorType::META_DATA && s &&
            (s->info.flags & SensorInfo::SENSOR_FLAG_BITS_WAKE_UP)) {
            wakeups++;
        }
    }
    if (wakeups > 0) {
        std::lock_guard w(mWakeLock);
        if (!mWakeLockHeld) {
            acquire_wake_lock(PARTIAL_WAKE_LOCK, kWakeLockName);
            mWakeLockHeld = true;
        }
        mOutstandingWake += wakeups;
        mLastWakeWriteNs = boottimeNs();
    }
    size_t n = std::min(events.size(), mEventQueue->availableToWrite());
    if (n < events.size()) {
        LOG(WARNING) << "event queue full: dropped " << events.size() - n << " events";
    }
    if (n > 0 && mEventQueue->write(events.data(), n)) {
        mEventFlag->wake(static_cast<uint32_t>(ISensors::EVENT_QUEUE_FLAG_BITS_READ_AND_PROCESS));
    }
}

void Sensors::readerLoop() {
    epoll_event evs[8];
    while (mRunning) {
        int timeoutMs = -1;
        {
            std::lock_guard l(mLock);
            if (mFlushDeadlineNs != 0) {
                int64_t left = mFlushDeadlineNs - boottimeNs();
                timeoutMs = left > 0 ? static_cast<int>(left / 1'000'000) + 1 : 0;
            }
        }
        int n = epoll_wait(mEpollFd, evs, 8, timeoutMs);
        if (n < 0 && errno != EINTR) {
            PLOG(ERROR) << "epoll_wait";
            usleep(100'000);
            continue;
        }
        std::vector<Event> out;
        std::lock_guard l(mLock);
        for (int i = 0; i < n; i++) {
            uint32_t tag = evs[i].data.u32;
            if (tag == kTagKick) {
                uint64_t v;
                while (read(mKickFd, &v, sizeof(v)) > 0) {
                }
            } else if (tag == kTagActivity) {
                readActivity(&out);
            } else if (tag < mDevices.size()) {
                readDevice(static_cast<int>(tag), &out);
            }
        }
        int64_t now = boottimeNs();
        if (mFlushDeadlineNs != 0 && now >= mFlushDeadlineNs) {
            for (size_t dv = 0; dv < mDevices.size(); dv++) readDevice(static_cast<int>(dv), &out);
            mFlushDeadlineNs = 0;
            for (auto& s : mSensors) {
                if (s.pendingFlushes > 0 && s.flushDeadlineNs != 0 && now >= s.flushDeadlineNs) {
                    if (s.dev >= 0 && mDevices[s.dev].iio->hasFlushMarker()) {
                        mFlushMarkerFallbacks += s.pendingFlushes;
                        LOG(WARNING) << "flush marker missing for sensor " << s.info.sensorHandle
                                     << ": " << mFlushMarkerFallbacks << " fallback(s) so far";
                        // completed here: a late marker pops its tombstone silently
                        mDevices[s.dev].flushQueue.cancel(s.info.sensorHandle);
                    }
                    for (; s.pendingFlushes > 0; s.pendingFlushes--)
                        out.push_back(flushComplete(s.info.sensorHandle));
                    s.flushDeadlineNs = 0;
                }
                if (s.pendingFlushes > 0 && s.flushDeadlineNs != 0 &&
                    (mFlushDeadlineNs == 0 || s.flushDeadlineNs < mFlushDeadlineNs)) {
                    mFlushDeadlineNs = s.flushDeadlineNs;
                }
            }
        }
        post(out);
    }
}

void Sensors::wakeLockLoop() {
    while (mWakeRunning) {
        int32_t handled = 0;
        bool got = mWakeLockQueue->readBlocking(
                &handled, 1, 0,
                static_cast<uint32_t>(ISensors::WAKE_LOCK_QUEUE_FLAG_BITS_DATA_WRITTEN),
                500'000'000 /* ns */);
        std::lock_guard w(mWakeLock);
        if (got) mOutstandingWake = std::max<int64_t>(0, mOutstandingWake - handled);
        if (mWakeLockHeld &&
            (mOutstandingWake == 0 || boottimeNs() - mLastWakeWriteNs > kWakeLockTimeoutNs)) {
            release_wake_lock(kWakeLockName);
            mWakeLockHeld = false;
            mOutstandingWake = 0;
        }
    }
}

void Sensors::stopWakeLockThread() {
    mWakeRunning = false;
    if (mWakeLockThread.joinable()) mWakeLockThread.join();
    std::lock_guard w(mWakeLock);
    if (mWakeLockHeld) release_wake_lock(kWakeLockName);
    mWakeLockHeld = false;
    mOutstandingWake = 0;
}

ndk::ScopedAStatus Sensors::initialize(
        const MQDescriptor<Event, SynchronizedReadWrite>& eventQueue,
        const MQDescriptor<int32_t, SynchronizedReadWrite>& wakeLockQueue,
        const std::shared_ptr<ISensorsCallback>& callback) {
    // a new framework connection: everything off, old queues dropped
    stopWakeLockThread();
    std::lock_guard l(mLock);
    for (auto& s : mSensors) {
        s.active = false;
        s.pendingFlushes = 0;
        s.flushDeadlineNs = 0;
    }
    for (auto& d : mDevices) d.flushQueue.clear();
    while (!mDirectChannels.empty()) {
        int32_t ch = mDirectChannels.begin()->first;
        stopDirect(ch);
        munmap(mDirectChannels.begin()->second.base, mDirectChannels.begin()->second.size);
        mDirectChannels.erase(mDirectChannels.begin());
    }
    setSigMotion(false);
    for (size_t d = 0; d < mDevices.size(); d++) applyDevice(static_cast<int>(d));
    mFlushDeadlineNs = 0;

    if (mEventFlag) EventFlag::deleteEventFlag(&mEventFlag);
    mEventQueue = std::make_unique<EventQueue>(eventQueue, true /* resetPointers */);
    mWakeLockQueue = std::make_unique<WakeLockQueue>(wakeLockQueue, true);
    mCallback = callback;
    if (!mEventQueue->isValid() || !mWakeLockQueue->isValid() ||
        EventFlag::createEventFlag(mEventQueue->getEventFlagWord(), &mEventFlag) !=
                ::android::OK) {
        LOG(ERROR) << "initialize: unusable queues";
        mEventQueue.reset();
        mWakeLockQueue.reset();
        mEventFlag = nullptr;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    mWakeRunning = true;
    mWakeLockThread = std::thread(&Sensors::wakeLockLoop, this);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::setOperationMode(ISensors::OperationMode mode) {
    // no sensor takes injected data
    return mode == ISensors::OperationMode::NORMAL ? ndk::ScopedAStatus::ok() : unsupported();
}

ndk::ScopedAStatus Sensors::injectSensorData(const Event& event) {
    // NORMAL mode takes only operating information (AINFO); nothing here uses it
    return event.sensorType == SensorType::ADDITIONAL_INFO ? ndk::ScopedAStatus::ok()
                                                           : unsupported();
}

// One event into a direct channel's ring: payload first, then the atomic counter with release
// order, so a reader that sees the new counter sees the whole record.
void Sensors::writeDirect(Sensor& s, const Event& e) {
    for (auto& [handle, r] : s.direct) {
        // the EC may run faster for another client: keep this report near its own rate
        if (r.lastNs != 0 && e.timestamp - r.lastNs < r.periodNs * 9 / 10) continue;
        auto it = mDirectChannels.find(handle);
        if (it == mDirectChannels.end()) continue;
        DirectChannel& c = it->second;
        size_t n = c.size / kDirectEventSize;
        uint32_t counter = c.counter + 1;
        if (counter == 0) counter = 1;  // 0 means "never written"
        uint8_t* p = c.base + ((counter - 1) % n) * kDirectEventSize;
        int32_t head[3] = {static_cast<int32_t>(kDirectEventSize), s.info.sensorHandle,
                           static_cast<int32_t>(s.info.type)};
        memcpy(p, head, sizeof(head));
        memcpy(p + kDirectOffTimestamp, &e.timestamp, sizeof(e.timestamp));
        float data[16] = {};
        if (e.payload.getTag() == Payload::Tag::vec3) {
            const auto& v = e.payload.get<Payload::Tag::vec3>();
            data[0] = v.x;
            data[1] = v.y;
            data[2] = v.z;
            int8_t status = static_cast<int8_t>(v.status);
            memcpy(&data[3], &status, 1);
        } else if (e.payload.getTag() == Payload::Tag::uncal) {
            const auto& u = e.payload.get<Payload::Tag::uncal>();
            float f[6] = {u.x, u.y, u.z, u.xBias, u.yBias, u.zBias};
            memcpy(data, f, sizeof(f));
        } else {
            continue;
        }
        memcpy(p + kDirectOffData, data, sizeof(data));
        memset(p + kDirectOffData + sizeof(data), 0, kDirectEventSize - kDirectOffData - sizeof(data));
        __atomic_store_n(reinterpret_cast<uint32_t*>(p + kDirectOffCounter), counter,
                         __ATOMIC_RELEASE);
        c.counter = counter;
        r.lastNs = e.timestamp;
    }
}

void Sensors::stopDirect(int32_t channel) {
    for (auto& s : mSensors) {
        if (s.direct.erase(channel) > 0) applyDevice(s.dev);
    }
}

ndk::ScopedAStatus Sensors::registerDirectChannel(const ISensors::SharedMemInfo& mem,
                                                  int32_t* ret) {
    *ret = -1;
    // ashmem only (the flags advertise no gralloc channel); validated before anything is mapped
    if (mem.type != ISensors::SharedMemInfo::SharedMemType::ASHMEM ||
        mem.format != ISensors::SharedMemInfo::SharedMemFormat::SENSORS_EVENT ||
        mem.size < static_cast<int32_t>(kDirectEventSize) || mem.memoryHandle.fds.empty() ||
        mem.memoryHandle.fds[0].get() < 0) {
        return badValue();
    }
    // a size beyond the real region would map, then SIGBUS on the first write past its end
    int region = ashmem_get_size_region(mem.memoryHandle.fds[0].get());
    if (region < mem.size) {
        LOG(WARNING) << "direct channel: size " << mem.size << " > region " << region;
        return badValue();
    }
    void* base = mmap(nullptr, static_cast<size_t>(mem.size), PROT_READ | PROT_WRITE, MAP_SHARED,
                      mem.memoryHandle.fds[0].get(), 0);
    if (base == MAP_FAILED) {
        PLOG(WARNING) << "direct channel: mmap " << mem.size << " bytes";
        return badValue();
    }
    std::lock_guard l(mLock);
    DirectChannel c;
    c.base = static_cast<uint8_t*>(base);
    c.size = static_cast<size_t>(mem.size);
    int32_t handle = mNextDirectChannel++;
    mDirectChannels.emplace(handle, c);
    *ret = handle;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::unregisterDirectChannel(int32_t channel) {
    std::lock_guard l(mLock);
    auto it = mDirectChannels.find(channel);
    if (it == mDirectChannels.end()) return ndk::ScopedAStatus::ok();
    stopDirect(channel);
    munmap(it->second.base, it->second.size);
    mDirectChannels.erase(it);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Sensors::configDirectReport(int32_t handle, int32_t channel,
                                               ISensors::RateLevel rate, int32_t* ret) {
    *ret = -1;
    std::lock_guard l(mLock);
    if (mDirectChannels.find(channel) == mDirectChannels.end()) return badValue();
    int32_t level = static_cast<int32_t>(rate);
    if (handle == -1) {
        // -1: every sensor on this channel, only to stop
        if (rate != ISensors::RateLevel::STOP) return badValue();
        stopDirect(channel);
        *ret = 0;
        return ndk::ScopedAStatus::ok();
    }
    Sensor* s = find(handle);
    if (!s || s->dev < 0 || level < 0 || level > s->directMaxRate) return badValue();
    if (rate == ISensors::RateLevel::STOP) {
        if (s->direct.erase(channel) > 0) applyDevice(s->dev);
        *ret = 0;
        return ndk::ScopedAStatus::ok();
    }
    Sensor::DirectReport r;
    r.periodNs = static_cast<int64_t>(1e9 / kDirectRateHz[level]);
    s->direct[channel] = r;
    applyDevice(s->dev);
    *ret = handle;  // the report token: the sensor handle, unique within a channel
    return ndk::ScopedAStatus::ok();
}

}  // namespace dragon::sensors
