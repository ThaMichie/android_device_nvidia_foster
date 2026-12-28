/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#define LOG_TAG "android.hardware.usb-service.dragon"

#include "Usb.h"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <unistd.h>

// USB data on/off, the same switch and values as the LineageOS basic HAL (aidl-basic) so its feature stays:
// writing CONTROL_DENY blocks new USB devices. Used only if the kernel has it (checked per call).
#ifndef USB_CONTROL_PATH
#define USB_CONTROL_PATH "/proc/sys/kernel/deny_new_usb"
#endif
#define USB_CONTROL_DENY "1"
#define USB_CONTROL_ALLOW "0"

namespace aidl::android::hardware::usb {
namespace {

PortDataRole toAidl(typec::DataRole r) {
    switch (r) {
        case typec::DataRole::HOST: return PortDataRole::HOST;
        case typec::DataRole::DEVICE: return PortDataRole::DEVICE;
        default: return PortDataRole::NONE;
    }
}

PortPowerRole toAidl(typec::PowerRole r) {
    switch (r) {
        case typec::PowerRole::SOURCE: return PortPowerRole::SOURCE;
        case typec::PowerRole::SINK: return PortPowerRole::SINK;
        default: return PortPowerRole::NONE;
    }
}

// powerBrickStatus stays UNKNOWN: the charger (CROS_USBPD_CHARGER0) belongs to the Health HAL, and reading it here
// would widen this HAL's sepolicy beyond the typec class (a narrow policy on purpose).

// True only for a port the Type-C class lists right now ("port0", ...): binder callers pass port names, and only these
// may be used in a sysfs path.
bool isKnownPort(const std::string& name) {
    for (const auto& p : typec::readPorts())
        if (p.name == name) return true;
    return false;
}

// Supported roles from a sysfs choice file ("host [device]" lists both).
template <typename T>
std::vector<T> rolesIn(const std::string& file, const char* a, T ta, const char* b, T tb) {
    std::string s;
    std::vector<T> out;
    if (!::android::base::ReadFileToString(file, &s)) return out;
    if (s.find(a) != std::string::npos) out.push_back(ta);
    if (s.find(b) != std::string::npos) out.push_back(tb);
    return out;
}

}  // namespace

Usb::Usb() : watcher_([this] { onTypecChange(); }) {
    std::string deny;  // a deny set before we started (boot, a previous HAL instance) must show in the status
    if (::android::base::ReadFileToString(USB_CONTROL_PATH, &deny)) usbDataEnabled_ = deny.rfind(USB_CONTROL_DENY, 0) != 0;
    if (!watcher_.start()) LOG(ERROR) << "uevent socket failed: port changes will only show on query";
}

Usb::~Usb() { watcher_.stop(); }

std::vector<PortStatus> Usb::currentStatus() {
    std::vector<PortStatus> out;
    for (const auto& p : typec::readPorts()) {
        PortStatus s;
        s.portName = p.name;
        s.currentDataRole = toAidl(p.dataRole);
        s.currentPowerRole = toAidl(p.powerRole);
        s.currentMode = p.dataRole == typec::DataRole::HOST     ? PortMode::DFP
                        : p.dataRole == typec::DataRole::DEVICE ? PortMode::UFP
                                                                : PortMode::NONE;
        s.canChangeMode = false;  // port_type writes need the driver's port_type_set: not in cros-ec-typec
        s.canChangeDataRole = false;   // switchRole is NOT_SUPPORTED (the EC owns the roles): never advertise a swap
        s.canChangePowerRole = false;
        s.supportedModes = {PortMode::DRP};
        s.supportsEnableContaminantPresenceProtection = false;
        s.supportsEnableContaminantPresenceDetection = false;
        s.contaminantProtectionStatus = ContaminantProtectionStatus::NONE;
        s.contaminantDetectionStatus = ContaminantDetectionStatus::NOT_SUPPORTED;
        s.usbDataStatus = {usbDataEnabled_ ? UsbDataStatus::ENABLED : UsbDataStatus::DISABLED_FORCE};
        s.powerTransferLimited = false;
        s.powerBrickStatus = PowerBrickStatus::UNKNOWN;
        // Orientation from the class attribute when the driver exposes it (absent on b29.1, typec-read1b 12-16).
        s.plugOrientation = !p.partnerPresent                                 ? PlugOrientation::UNPLUGGED
                            : p.orientation == typec::Orientation::NORMAL    ? PlugOrientation::PLUGGED_NORMAL
                            : p.orientation == typec::Orientation::REVERSE   ? PlugOrientation::PLUGGED_FLIPPED
                                                                             : PlugOrientation::PLUGGED_UNKNOWN;
        if (p.partnerPresent) {
            PortPartnerStatus ps;
            ps.activeDataRole = s.currentDataRole;
            ps.activePowerRole = s.currentPowerRole;
            s.partnerStatus = ps;
        }
        out.push_back(s);
    }
    return out;
}

void Usb::onTypecChange() {
    LOG(INFO) << "typec change " << ++changes_;  // one line per handled uevent: the test counts these
    std::lock_guard<std::mutex> l(lock_);
    auto status = currentStatus();
    if (callback_) callback_->notifyPortStatusChange(status, Status::SUCCESS);
}

ndk::ScopedAStatus Usb::queryPortStatus(int64_t in_transactionId) {
    std::lock_guard<std::mutex> l(lock_);
    auto status = currentStatus();
    if (callback_) {
        callback_->notifyPortStatusChange(status, status.empty() ? Status::ERROR : Status::SUCCESS);
        for (const auto& s : status) callback_->notifyQueryPortStatus(s.portName, Status::SUCCESS, in_transactionId);
        if (status.empty()) callback_->notifyQueryPortStatus("all", Status::ERROR, in_transactionId);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::setCallback(const std::shared_ptr<IUsbCallback>& in_callback) {
    std::lock_guard<std::mutex> l(lock_);
    callback_ = in_callback;
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::switchRole(const std::string& in_portName, const PortRole& in_role,
                                   int64_t in_transactionId) {
    // The EC's PD stack owns the roles: this HAL never writes sysfs (its policy grants no write on the typec class),
    // so a role swap is NOT_SUPPORTED and the framework shows it as unavailable. The port name is not used in any path.
    std::lock_guard<std::mutex> l(lock_);
    if (callback_) callback_->notifyRoleSwitchStatus(in_portName, in_role, Status::NOT_SUPPORTED, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::enableContaminantPresenceDetection(const std::string& in_portName, bool in_enable,
                                                           int64_t in_transactionId) {
    std::lock_guard<std::mutex> l(lock_);
    if (callback_)
        callback_->notifyContaminantEnabledStatus(in_portName, in_enable, Status::NOT_SUPPORTED, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::enableUsbData(const std::string& in_portName, bool in_enable, int64_t in_transactionId) {
    // Same behaviour as the LineageOS basic HAL: deny new USB devices while data is "disabled". Without the
    // kernel switch this is NOT_SUPPORTED, never a silent SUCCESS.
    Status st = Status::NOT_SUPPORTED;
    if (access(USB_CONTROL_PATH, F_OK) == 0) {
        st = ::android::base::WriteStringToFile(in_enable ? USB_CONTROL_ALLOW : USB_CONTROL_DENY, USB_CONTROL_PATH)
                     ? Status::SUCCESS
                     : Status::ERROR;
    }
    std::lock_guard<std::mutex> l(lock_);
    if (st == Status::SUCCESS) usbDataEnabled_ = in_enable;
    if (callback_) {
        callback_->notifyEnableUsbDataStatus(in_portName, in_enable, st, in_transactionId);
        if (st == Status::SUCCESS) callback_->notifyPortStatusChange(currentStatus(), Status::SUCCESS);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::enableUsbDataWhileDocked(const std::string& in_portName, int64_t in_transactionId) {
    std::lock_guard<std::mutex> l(lock_);
    if (callback_)
        callback_->notifyEnableUsbDataWhileDockedStatus(in_portName, Status::NOT_SUPPORTED, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::limitPowerTransfer(const std::string& in_portName, bool /*in_limit*/,
                                           int64_t in_transactionId) {
    std::lock_guard<std::mutex> l(lock_);
    if (callback_) callback_->notifyLimitPowerTransferStatus(in_portName, false, Status::NOT_SUPPORTED, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::resetUsbPort(const std::string& in_portName, int64_t in_transactionId) {
    std::lock_guard<std::mutex> l(lock_);
    if (callback_) callback_->notifyResetUsbPortStatus(in_portName, Status::NOT_SUPPORTED, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Usb::queryStaticPortInformation(const std::string& in_portName, int64_t in_transactionId) {
    // As AOSP's android17 default HAL: Type-C connector, host + device capable, roles from the choice files.
    StaticPortInformation info;
    info.portName = in_portName;
    info.sysfsPath = "/sys/class/typec/" + in_portName;
    Status st = Status::ERROR;
    if (isKnownPort(in_portName)) {  // only a name from the class listing ever reaches a path
        info.connectorType = ConnectorType::C;
        info.capabilities = {Capability::HOST_MODE, Capability::DEVICE_MODE};
        auto dr = rolesIn(info.sysfsPath + "/data_role", "host", PortDataRole::HOST, "device", PortDataRole::DEVICE);
        auto pr = rolesIn(info.sysfsPath + "/power_role", "source", PortPowerRole::SOURCE, "sink", PortPowerRole::SINK);
        if (!dr.empty()) info.dataRolesSupported = dr;
        if (!pr.empty()) info.powerRolesSupported = pr;
        st = Status::SUCCESS;
    }
    std::lock_guard<std::mutex> l(lock_);
    if (callback_) callback_->notifyQueryStaticPortInformation(in_portName, info, st, in_transactionId);
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::usb
