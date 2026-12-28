# SPDX-License-Identifier: MIT
# LineageOS tablet build of the unified Tegra X1 tree (Pixel C first): Lineage's
# Wi-Fi-only tablet layer instead of common_full_tv. Build: breakfast foster_tab.
# From the tegra-x1-lineage project (lineage/device-foster).

# Inherit some common lineage stuff.
$(call inherit-product, vendor/lineage/config/common_full_tablet_wifionly.mk)

# Inherit device configuration for foster.
include device/nvidia/foster/lineage.mk
$(call inherit-product, device/nvidia/foster/full_foster_tab.mk)

# Boot animation size: the Pixel C's panel scans out landscape, 2560 x 1800, which
# is also Android's natural orientation there (Google's device/google/dragon sets no
# rotation; the touch axes match)
TARGET_SCREEN_HEIGHT := 1800
TARGET_SCREEN_WIDTH  := 2560

PRODUCT_NAME := lineage_foster_tab
PRODUCT_DEVICE := foster
