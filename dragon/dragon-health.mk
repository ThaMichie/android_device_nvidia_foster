# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Pixel C (dragon) health: the AIDL health HAL (IHealth V5) with the battery state of
# health (charge_full as a percent of charge_full_design; the bq27742 gauge driver has no
# state-of-health node), in place of AOSP's example service (its Android.bp overrides it).
# Charger mode as in the example. full_foster_tab.mk includes this file.
# Sources: device/nvidia/foster/dragon/health/.
PRODUCT_PACKAGES += \
    android.hardware.health-service.dragon
