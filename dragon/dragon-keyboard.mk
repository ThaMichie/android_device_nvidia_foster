# SPDX-License-Identifier: MIT
# Pixel C keyboard: its key layouts (DragonKeyboard, from Google's
# device/google/dragon) and the overlay that lets SystemUI pair it over Bluetooth
# when it's attached (only on the Pixel C, ro.hardware=dragon).
# From the tegra-x1-lineage project (lineage/device-foster).

PRODUCT_PACKAGES += \
    DragonKeyboard \
    DragonKeyboardOverlay
