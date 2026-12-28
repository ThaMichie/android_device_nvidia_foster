/*
 * SPDX-FileCopyrightText: 2026 The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Health HAL for the Pixel C (dragon): AOSP's libhealth_aidl_impl, with the
 * battery state of health filled in. The bq27742 gauge driver (bq27xxx)
 * exposes charge_full and charge_full_design but no state-of-health node,
 * so the default service reports none. Here it is charge_full as a percent
 * of charge_full_design, which is how Android defines it (the remaining
 * capacity relative to the design capacity), clamped to 0..100.
 * Health AIDL V5 (Android 17) adds batteryVoltageMinDesignUv: filled from the
 * gauge's voltage_min_design node when the kernel has one (a DT
 * monitored-battery); batteryManufacturer comes from the default
 * implementation (the gauge's maker, "Texas Instruments" on dragon) and
 * batteryModelName stays empty: the gauge driver does not know the cell.
 * Everything else is the default service (main.cpp of
 * hardware/interfaces/health/aidl/default), charger mode included.
 */
#include <algorithm>
#include <string>

#include <android-base/file.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>

#include <android-base/logging.h>
#include <android/binder_interface_utils.h>
#include <health-impl/ChargerUtils.h>
#include <health-impl/Health.h>
#include <health/utils.h>

using aidl::android::hardware::health::BatteryHealthData;
using aidl::android::hardware::health::HalHealthLoop;
using aidl::android::hardware::health::Health;
using aidl::android::hardware::health::HealthInfo;
using aidl::android::hardware::health::charger::ChargerCallback;
using aidl::android::hardware::health::charger::ChargerModeMain;

namespace {

constexpr const char *kInstanceName = "default";
constexpr std::string_view kChargerArg{"--charger"};
constexpr const char *kVoltageMinDesign = "/sys/class/power_supply/bq27742-0/voltage_min_design";

// The design minimum voltage in uV, or 0 when the kernel does not expose it.
int32_t readVoltageMinDesignUv() {
    std::string text;
    int32_t uv = 0;
    if (!android::base::ReadFileToString(kVoltageMinDesign, &text))
        return 0;
    if (!android::base::ParseInt(android::base::Trim(text), &uv, 1))
        return 0;
    return uv;
}

class DragonHealth : public Health {
  public:
    using Health::Health;

    ndk::ScopedAStatus getBatteryHealthData(BatteryHealthData *out) override {
        auto status = Health::getBatteryHealthData(out);
        if (!status.isOk())
            return status;
        if (out->batteryVoltageMinDesignUv <= 0)
            out->batteryVoltageMinDesignUv = readVoltageMinDesignUv();
        if (out->batteryStateOfHealth > 0)
            return status;

        HealthInfo info;
        if (auto res = getHealthInfo(&info); !res.isOk()) {
            LOG(WARNING) << "No health info for the state of health: " << res.getDescription();
            return status;
        }
        if (info.batteryFullChargeUah > 0 && info.batteryFullChargeDesignCapacityUah > 0) {
            int64_t soh = (int64_t)info.batteryFullChargeUah * 100 /
                          info.batteryFullChargeDesignCapacityUah;
            // a ratio < 1 % is a bad gauge read, not a worn battery: leave the field unset
            if (soh >= 1)
                out->batteryStateOfHealth = std::min<int64_t>(soh, 100);
            else
                LOG(WARNING) << "State of health not set: full " << info.batteryFullChargeUah
                             << " uAh vs design " << info.batteryFullChargeDesignCapacityUah << " uAh";
        }
        return status;
    }

};

}  // namespace

int main(int argc, char **argv) {
    auto config = std::make_unique<healthd_config>();
    ::android::hardware::health::InitHealthdConfig(config.get());
    auto binder = ndk::SharedRefBase::make<DragonHealth>(kInstanceName, std::move(config));

    if (argc >= 2 && argv[1] == kChargerArg)
        return ChargerModeMain(binder, std::make_shared<ChargerCallback>(binder));

    LOG(INFO) << "Starting health HAL (dragon).";
    auto hal_health_loop = std::make_shared<HalHealthLoop>(binder, binder);
    return hal_health_loop->StartLoop();
}
