// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: android.hardware.sensors ISensors (AIDL V3, NDK backend) over
// the Chrome EC sensor hub's IIO devices.
// - Each IIO device runs at the fastest rate its active sensors ask for and batches in the
//   EC FIFO for the shortest latency they allow (hwfifo_timeout). With no active sensor its
//   buffer is off and its sampling_frequency is 0, so the EC does not sample it at all.
// - One reader thread: epoll on the device buffers, the activity driver's event fd and an
//   eventfd that wakes it for a new flush deadline or for shutdown.
// - Significant motion: the upstream cros-ec-activity driver's still -> moving event,
//   one-shot and wake-up, listed only when that driver is bound.
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#pragma once

#include <aidl/android/hardware/sensors/BnSensors.h>
#include <fmq/AidlMessageQueue.h>
#include <fmq/EventFlag.h>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "FlushQueue.h"
#include "GyroCalibration.h"
#include "IioDevice.h"
#include "MagCalibration.h"

namespace dragon::sensors {

using ::aidl::android::hardware::common::fmq::MQDescriptor;
using ::aidl::android::hardware::common::fmq::SynchronizedReadWrite;
using ::aidl::android::hardware::sensors::BnSensors;
using ::aidl::android::hardware::sensors::Event;
using ::aidl::android::hardware::sensors::ISensors;
using ::aidl::android::hardware::sensors::ISensorsCallback;
using ::aidl::android::hardware::sensors::SensorInfo;
using ::aidl::android::hardware::sensors::SensorType;

enum class Kind { kAccel, kGyro, kGyroUncal, kMag, kMagUncal, kLight, kProx, kSigMotion };

struct Sensor {
    SensorInfo info;
    Kind kind;
    int dev = -1;              // index into Sensors::mDevices; -1 for significant motion
    bool active = false;
    int64_t periodNs = 200'000'000;
    int64_t latencyNs = 0;
    int pendingFlushes = 0;
    int64_t flushDeadlineNs = 0;  // when its pending flushes complete without a marker
    int32_t directMaxRate = 0;    // highest ISensors::RateLevel for direct reports, 0: none
    struct DirectReport {
        int64_t periodNs;
        int64_t lastNs = 0;
    };
    std::map<int32_t, DirectReport> direct;  // direct channel handle -> its report
    bool haveLast = false;     // on-change sensors: a value was reported since activation
    float last = 0;
};

// A client's shared memory for direct reports: a ring of 104-byte sensors_event_t records.
struct DirectChannel {
    uint8_t* base = nullptr;
    size_t size = 0;
    uint32_t counter = 0;  // the last atomic counter written; records are counter - 1 mod n
};

struct Device {
    std::unique_ptr<IioDevice> iio;
    double minHz = 0, maxHz = 0;
    double appliedHz = 0;
    int64_t appliedLatencyNs = -1;
    float matrix[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // device axes -> Android axes
    std::vector<uint8_t> buf;
    // one entry per flush marker requested (FlushQueue.h); guarded by Sensors::mLock (binder
    // threads in flush/activate/initialize, the reader thread in readDevice/readerLoop)
    FlushQueue flushQueue;
};

class Sensors : public BnSensors {
  public:
    Sensors();
    ~Sensors() override;

    ndk::ScopedAStatus activate(int32_t handle, bool enabled) override;
    ndk::ScopedAStatus batch(int32_t handle, int64_t samplingPeriodNs,
                             int64_t maxReportLatencyNs) override;
    ndk::ScopedAStatus configDirectReport(int32_t handle, int32_t channel,
                                          ISensors::RateLevel rate, int32_t* ret) override;
    ndk::ScopedAStatus flush(int32_t handle) override;
    ndk::ScopedAStatus getSensorsList(std::vector<SensorInfo>* ret) override;
    ndk::ScopedAStatus initialize(
            const MQDescriptor<Event, SynchronizedReadWrite>& eventQueue,
            const MQDescriptor<int32_t, SynchronizedReadWrite>& wakeLockQueue,
            const std::shared_ptr<ISensorsCallback>& callback) override;
    ndk::ScopedAStatus injectSensorData(const Event& event) override;
    ndk::ScopedAStatus registerDirectChannel(const ISensors::SharedMemInfo& mem,
                                             int32_t* ret) override;
    ndk::ScopedAStatus setOperationMode(ISensors::OperationMode mode) override;
    ndk::ScopedAStatus unregisterDirectChannel(int32_t channel) override;

  private:
    using EventQueue = ::android::AidlMessageQueue<Event, SynchronizedReadWrite>;
    using WakeLockQueue = ::android::AidlMessageQueue<int32_t, SynchronizedReadWrite>;

    void discover();
    int addDevice(const char* name, const char* matrixKey, const std::vector<std::string>& ch);
    void addSensor(Kind kind, int dev, SensorType type, const char* name, const char* vendor,
                   float maxRange, float resolution, float powerMa, int32_t flags);
    Sensor* find(int32_t handle);
    void applyDevice(int dev);           // mLock held
    void writeDirect(Sensor& s, const Event& e);  // mLock held
    void stopDirect(int32_t channel);    // mLock held
    bool setSigMotion(bool on);          // mLock held
    void kick();                         // wakes the reader thread
    void readerLoop();
    void readDevice(int dev, std::vector<Event>* out);   // mLock held
    void readActivity(std::vector<Event>* out);          // mLock held
    void post(std::vector<Event>& events);               // mLock held
    void wakeLockLoop();
    void stopWakeLockThread();

    std::mutex mLock;
    std::vector<Sensor> mSensors;
    std::vector<Device> mDevices;
    std::unique_ptr<IioDevice> mActivity;
    int mActivityFd = -1;
    int mEpollFd = -1;
    int mKickFd = -1;
    int64_t mFlushDeadlineNs = 0;        // earliest Sensor::flushDeadlineNs, 0: none
    uint64_t mFlushMarkerFallbacks = 0;  // flushes completed by the 1 s bound, not a marker
    std::map<int32_t, DirectChannel> mDirectChannels;
    int32_t mNextDirectChannel = 1;
    MagCalibration mMagCal;
    GyroCalibration mGyroCal;
    int mProxNear = 1000, mProxFar = 800, mProxNearLow = 20, mProxFarLow = 30;
    bool mProxIsNear = false;

    std::unique_ptr<EventQueue> mEventQueue;
    std::unique_ptr<WakeLockQueue> mWakeLockQueue;
    ::android::hardware::EventFlag* mEventFlag = nullptr;
    std::shared_ptr<ISensorsCallback> mCallback;

    std::atomic<bool> mRunning{true};
    std::thread mReader;
    std::atomic<bool> mWakeRunning{false};
    std::thread mWakeLockThread;
    std::mutex mWakeLock;                // the three below
    int64_t mOutstandingWake = 0;
    int64_t mLastWakeWriteNs = 0;
    bool mWakeLockHeld = false;
};

}  // namespace dragon::sensors
