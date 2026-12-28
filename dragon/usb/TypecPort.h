/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reads the kernel Type-C class (/sys/class/typec) for the AIDL USB HAL. Pure sysfs + uevent: no polling,
 * no writes. On the Pixel C the EC runs the PD stack (cros-ec-typec), so roles are reported, never set.
 */
#pragma once

#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace typec {

enum class DataRole { NONE, HOST, DEVICE };
enum class PowerRole { NONE, SOURCE, SINK };
enum class PortType { UNKNOWN, SOURCE, SINK, DUAL };
enum class Orientation { UNKNOWN, NORMAL, REVERSE };   // the port's "orientation" attribute, if the driver sets it

struct PortInfo {
    std::string name;           // "port0"
    bool partnerPresent = false;
    DataRole dataRole = DataRole::NONE;
    PowerRole powerRole = PowerRole::NONE;
    PortType portType = PortType::UNKNOWN;
    Orientation orientation = Orientation::UNKNOWN;
    bool canChangeDataRole = false;   // the class exposes writability; cros-ec-typec: false
    bool canChangePowerRole = false;
};

// Reads every /sys/class/typec/portN (not partners/cables/plugs). Empty if the class is missing.
std::vector<PortInfo> readPorts(const std::string& root = "/sys/class/typec");

// The selected value of a sysfs choice file such as "[host] device" -> "host"; a plain value is returned as is.
std::string selectedChoice(const std::string& content);

// Listens to kernel uevents (NETLINK_KOBJECT_UEVENT) and calls onChange for every event whose DEVPATH is under the
// typec class (port add/remove/change, partner add/remove). One thread, blocking recv: no timers, no polling.
class UeventWatcher {
  public:
    explicit UeventWatcher(std::function<void()> onChange);
    ~UeventWatcher();
    bool start();               // false if the netlink socket cannot be opened
    void stop();

  private:
    void loop();
    std::function<void()> onChange_;
    int fd_ = -1;
    int stopFd_ = -1;           // eventfd to wake the loop on stop()
    std::thread thread_;
};

}  // namespace typec
