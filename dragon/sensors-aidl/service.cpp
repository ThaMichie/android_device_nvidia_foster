// SPDX-FileCopyrightText: 2026 The LineageOS Project
// SPDX-License-Identifier: Apache-2.0
// Pixel C (dragon) sensors HAL: service entry point (android.hardware.sensors.ISensors/default).
// From the tegra-x1-lineage project (lineage/device-foster/sensors-aidl).
#define LOG_TAG "sensors-dragon"

#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "Sensors.h"

int main() {
    android::base::InitLogging(nullptr, android::base::LogdLogger(android::base::SYSTEM));
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto sensors = ndk::SharedRefBase::make<dragon::sensors::Sensors>();
    const std::string instance = std::string(dragon::sensors::Sensors::descriptor) + "/default";
    binder_status_t status =
            AServiceManager_addService(sensors->asBinder().get(), instance.c_str());
    CHECK_EQ(status, STATUS_OK) << "cannot register " << instance;
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;  // joinThreadPool does not return
}
