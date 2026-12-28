# SPDX-License-Identifier: MIT
# Pixel C (dragon) audio in the unified foster build: LineageOS's mainline audio HAL builds its
# configuration from the card and routes through ALSA UCM, so the Pixel C's part is its UCM
# profile (audio/ucm2/Android.bp), installed with alsa-ucm-conf's base files.
# From the tegra-x1-lineage project (lineage/device-foster).

PRODUCT_PACKAGES += \
    dragon-ucm-conf-card-tegra-ape

# Headphone detection from the jack's input device (ro.hardware=dragon only).
PRODUCT_PACKAGES += \
    DragonAudioOverlay
