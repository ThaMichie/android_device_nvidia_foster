/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#define LOG_TAG "android.hardware.usb-service.dragon"

#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "Usb.h"

using aidl::android::hardware::usb::Usb;

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto usb = ndk::SharedRefBase::make<Usb>();
    const std::string instance = std::string(Usb::descriptor) + "/default";
    if (AServiceManager_addService(usb->asBinder().get(), instance.c_str()) != STATUS_OK) {
        LOG(FATAL) << "could not register " << instance;
    }
    ABinderProcess_joinThreadPool();
    return 1;  // not reached
}
