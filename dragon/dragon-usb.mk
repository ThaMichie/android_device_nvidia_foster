# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Pixel C (dragon) USB: the Type-C AIDL USB HAL (IUsb V4) on the kernel Type-C class
# (cros-ec-typec), in place of LineageOS's basic HAL (its Android.bp overrides it).
# full_foster_tab.mk includes this file. Sources: device/nvidia/foster/dragon/usb/.
PRODUCT_PACKAGES += \
    android.hardware.usb-service.dragon
