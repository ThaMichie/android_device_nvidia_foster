# SPDX-License-Identifier: MIT
# Pixel C (dragon) thermal HAL configuration (tegra-x1-lineage).
# t210-common's thermal-t210.json is the Shield TV's: a fan, CPU "Severe" at 70 °C and
# shutdown at 96 °C (below the kernel's own 98.5 °C hardware throttle), no skin sensor.
# The Pixel C's file: SoC thresholds above the normal load range and shutdown above the
# kernel throttle, the TMP451 board sensor as SKIN (needs the board-thermal zone from the
# device tree; optional until then), the battery gauge's zone, no fan. The SKIN values
# are provisional until measured under load, and SKIN has no shutdown threshold until then
# (source.android.com/docs/core/power/thermal-mitigation).
# init.dragon.rc selects it, so other foster models keep the default file.
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/thermal-dragon.json:$(TARGET_COPY_OUT_VENDOR)/etc/thermal-dragon.json
