/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */
#include "TypecPort.h"

#include <dirent.h>
#include <linux/netlink.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include <cutils/uevent.h>
#include <fstream>
#include <regex>
#include <sstream>

namespace typec {
namespace {

bool readFile(const std::string& path, std::string* out) {
    std::ifstream f(path);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    while (!out->empty() && (out->back() == '\n' || out->back() == ' ')) out->pop_back();
    return true;
}

bool isWritable(const std::string& path) { return access(path.c_str(), W_OK) == 0; }

bool exists(const std::string& path) { return access(path.c_str(), F_OK) == 0; }

}  // namespace

std::string selectedChoice(const std::string& content) {
    auto l = content.find('[');
    auto r = content.find(']', l == std::string::npos ? 0 : l);
    if (l != std::string::npos && r != std::string::npos && r > l) return content.substr(l + 1, r - l - 1);
    return content;
}

std::vector<PortInfo> readPorts(const std::string& root) {
    std::vector<PortInfo> ports;
    DIR* d = opendir(root.c_str());
    if (!d) return ports;
    static const std::regex kPort("^port[0-9]+$");
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (!std::regex_match(n, kPort)) continue;
        std::string base = root + "/" + n, v;
        PortInfo p;
        p.name = n;
        p.partnerPresent = exists(base + "/" + n + "-partner") || exists(root + "/" + n + "-partner");
        if (readFile(base + "/data_role", &v)) {
            v = selectedChoice(v);
            p.dataRole = v == "host" ? DataRole::HOST : v == "device" ? DataRole::DEVICE : DataRole::NONE;
        }
        if (readFile(base + "/power_role", &v)) {
            v = selectedChoice(v);
            p.powerRole = v == "source" ? PowerRole::SOURCE : v == "sink" ? PowerRole::SINK : PowerRole::NONE;
        }
        if (readFile(base + "/port_type", &v)) {
            v = selectedChoice(v);
            p.portType = v == "dual" ? PortType::DUAL : v == "source" ? PortType::SOURCE
                       : v == "sink" ? PortType::SINK : PortType::UNKNOWN;
        }
        // The class shows "orientation" only if the driver is orientation-aware (a cros-ec-typec change
        // for the legacy EC); before that it is absent and the HAL reports PLUGGED_UNKNOWN.
        if (readFile(base + "/orientation", &v)) {
            v = selectedChoice(v);
            p.orientation = v.rfind("normal", 0) == 0    ? Orientation::NORMAL
                            : v.rfind("reverse", 0) == 0 ? Orientation::REVERSE
                                                         : Orientation::UNKNOWN;
        }
        // Without a partner the roles are not meaningful (0173: data role none without a partner).
        if (!p.partnerPresent) {
            p.dataRole = DataRole::NONE;
            p.powerRole = PowerRole::NONE;
        }
        // The class makes data_role/power_role writable only when the driver has dr_set/pr_set.
        p.canChangeDataRole = isWritable(base + "/data_role");
        p.canChangePowerRole = isWritable(base + "/power_role");
        ports.push_back(p);
    }
    closedir(d);
    return ports;
}

UeventWatcher::UeventWatcher(std::function<void()> onChange) : onChange_(std::move(onChange)) {}

UeventWatcher::~UeventWatcher() { stop(); }

bool UeventWatcher::start() {
    fd_ = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
    if (fd_ < 0) return false;
    sockaddr_nl addr = {};
    addr.nl_family = AF_NETLINK;
    addr.nl_groups = 1;  // kernel uevent multicast group
    if (bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(fd_);
        fd_ = -1;
        return false;
    }
    // Credentials on every message, so uevent_kernel_multicast_recv can drop anything not sent by the kernel.
    int on = 1;
    stopFd_ = eventfd(0, EFD_CLOEXEC);
    if (stopFd_ < 0 || setsockopt(fd_, SOL_SOCKET, SO_PASSCRED, &on, sizeof(on)) < 0) {
        if (stopFd_ >= 0) close(stopFd_);
        close(fd_);
        fd_ = stopFd_ = -1;
        return false;  // no thread started: stop() has nothing to join
    }
    thread_ = std::thread(&UeventWatcher::loop, this);
    return true;
}

void UeventWatcher::stop() {
    if (stopFd_ >= 0) {
        uint64_t one = 1;
        (void)write(stopFd_, &one, sizeof(one));
    }
    if (thread_.joinable()) thread_.join();
    if (fd_ >= 0) close(fd_);
    if (stopFd_ >= 0) close(stopFd_);
    fd_ = stopFd_ = -1;
}

void UeventWatcher::loop() {
    char buf[4096];
    pollfd fds[2] = {{fd_, POLLIN, 0}, {stopFd_, POLLIN, 0}};
    for (;;) {
        if (poll(fds, 2, -1) < 0) continue;
        if (fds[1].revents) return;
        // libcutils: accepts only kernel multicast messages (sender pid 0, SCM_CREDENTIALS uid 0).
        ssize_t n = uevent_kernel_multicast_recv(fd_, buf, sizeof(buf) - 1);
        if (n < 0 && errno == ENOBUFS) {  // events were lost: re-read everything once
            if (onChange_) onChange_();
            continue;
        }
        if (n <= 0) continue;
        buf[n] = '\0';
        // The message is "action@devpath\0KEY=VALUE\0...". Only the typec class itself (not typec_mux etc.).
        bool typecEvent = false;
        for (ssize_t i = 0; i < n; i += strlen(buf + i) + 1) {
            if (!strcmp(buf + i, "SUBSYSTEM=typec")) typecEvent = true;
        }
        if (typecEvent && onChange_) onChange_();
    }
}

}  // namespace typec
