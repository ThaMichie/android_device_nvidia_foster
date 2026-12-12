# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Vulkan for the Pixel C: Mesa's NVK on the GM20B.
# From the tegra-x1-lineage project (lineage/device-foster).
#
# DRAGON_VULKAN (set when building, read by BoardConfig.mk and here):
#   nvk  (default since build 23) build /vendor/lib{,64}/hw/vulkan.nouveau.so
#        (BoardConfig.mk adds nouveau to
#        BOARD_MESA3D_VULKAN_DRIVERS) and select it. Apps that ask for Vulkan through the
#        loader get NVK; nothing in the platform picks Vulkan unless the feature XMLs
#        below are installed too.
#   off  no Vulkan driver; GLES through gallium nouveau (builds up to 22).
# DRAGON_VULKAN_FEATURES (only with nvk): the android.hardware.vulkan.* feature level
#   version to declare, e.g. "1_3" for 1.3 (with level 1, compute 0). Default with nvk:
#   1_3 (NVK reports 1.3 on the GM20B). Empty: none declared, so HWUI, ANGLE and
#   Play-filtered apps keep to GLES. Declare only
#   what dEQP-VK passes (CDD).
#   An empty value with nvk (driver present, no level/version declared) is for test
#   builds only. CDD 7.1.4.2 wants a device with a Vulkan driver to report its level
#   and version, so a shipped nvk build must set this to exactly the level and
#   version dEQP-VK passes, with the Android Baseline 2021 profile as the minimum
#   (7.1.4.2/H-1-1, which tablets inherit).
# DRAGON_VULKAN_DEQP_LEVEL (with DRAGON_VULKAN_FEATURES): the dEQP-VK list date the
#   driver passes in full, e.g. "2022-03-01" (android.software.vulkan.deqp.level,
#   7.1.4.2 [C-1-14]). Required when features are declared. Default with nvk:
#   2025-03-01, the newest list build 23's driver passes in full on the CTS 17_r3 dEQP
#   (mesa/patches/0020 keeps NVK_SOC_DEQP_LEVEL at the same date). A release may
#   declare it only after the release candidate passes the AHardwareBuffer cases.
# android.hardware.vulkan.level is 1: NVK on the GM20B meets hardware level 1, and CTS
#   (VulkanFeaturesTest#testVulkanHardwareFeatures) wants the declared level to equal the
#   device's, so 0 fails.
# HWUI keeps GL (ro.hwui.use_vulkan is unset, default false) and ANGLE is not the
# system GLES, so declaring Vulkan does not move the UI onto NVK.

DRAGON_VULKAN ?= nvk

ifeq ($(DRAGON_VULKAN),nvk)

DRAGON_VULKAN_FEATURES ?= 1_3
DRAGON_VULKAN_DEQP_LEVEL ?= 2025-03-01

PRODUCT_VENDOR_PROPERTIES += \
    ro.hardware.vulkan=nouveau

# NVK offers the GM20B by itself (Mesa patch 0020, not marked conformant): no
# NVK_I_WANT_A_BROKEN_VULKAN_DRIVER property.

ifneq ($(DRAGON_VULKAN_FEATURES),)
ifeq ($(DRAGON_VULKAN_DEQP_LEVEL),)
$(error DRAGON_VULKAN_FEATURES needs DRAGON_VULKAN_DEQP_LEVEL, the dEQP-VK list it passes)
endif
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.vulkan.level-1.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.level.xml \
    frameworks/native/data/etc/android.hardware.vulkan.version-$(DRAGON_VULKAN_FEATURES).xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.version.xml \
    frameworks/native/data/etc/android.hardware.vulkan.compute-0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.compute.xml \
    frameworks/native/data/etc/android.software.vulkan.deqp.level-$(DRAGON_VULKAN_DEQP_LEVEL).xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.vulkan.deqp.level.xml
endif

endif # DRAGON_VULKAN
