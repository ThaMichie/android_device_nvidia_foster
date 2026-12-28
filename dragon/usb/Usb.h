/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * AIDL USB HAL for the Pixel C: port status from the kernel Type-C class (cros-ec-typec), change events from
 * uevents. Roles are owned by the EC's PD stack, so role swaps are reported as not supported unless the class
 * makes the role file writable. Interface: IUsb V4 (android17-release aidl_api/android.hardware.usb/4, frozen),
 * the version LineageOS 24's basic HAL links (android.hardware.usb-V4-ndk).
 */
#pragma once

#include <aidl/android/hardware/usb/BnUsb.h>
#include <aidl/android/hardware/usb/IUsbCallback.h>

#include <atomic>
#include <mutex>

#include "TypecPort.h"

namespace aidl::android::hardware::usb {

class Usb : public BnUsb {
  public:
    Usb();
    ~Usb() override;

    ndk::ScopedAStatus enableContaminantPresenceDetection(const std::string& in_portName, bool in_enable,
                                                          int64_t in_transactionId) override;
    ndk::ScopedAStatus enableUsbData(const std::string& in_portName, bool in_enable,
                                     int64_t in_transactionId) override;
    ndk::ScopedAStatus enableUsbDataWhileDocked(const std::string& in_portName,
                                                int64_t in_transactionId) override;
    ndk::ScopedAStatus queryPortStatus(int64_t in_transactionId) override;
    ndk::ScopedAStatus setCallback(const std::shared_ptr<IUsbCallback>& in_callback) override;
    ndk::ScopedAStatus switchRole(const std::string& in_portName, const PortRole& in_role,
                                  int64_t in_transactionId) override;
    ndk::ScopedAStatus limitPowerTransfer(const std::string& in_portName, bool in_limit,
                                          int64_t in_transactionId) override;
    ndk::ScopedAStatus resetUsbPort(const std::string& in_portName, int64_t in_transactionId) override;
    ndk::ScopedAStatus queryStaticPortInformation(const std::string& in_portName,
                                                  int64_t in_transactionId) override;

  private:
    std::vector<PortStatus> currentStatus();
    void onTypecChange();

    std::mutex lock_;                         // guards callback_ and usbDataEnabled_
    std::shared_ptr<IUsbCallback> callback_;
    bool usbDataEnabled_ = true;              // enableUsbData state, as the LineageOS basic HAL keeps it
    std::atomic<uint64_t> changes_{0};        // typec uevents handled (logged: the runner counts them)
    typec::UeventWatcher watcher_;
};

}  // namespace aidl::android::hardware::usb
