# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Pixel C (dragon) power HAL configuration (tegra-x1-lineage).
# foster's powerhint.nouveau.json carries the Shield TV's frequency tables (up to
# 2218.5 MHz, a T210B01 value) and only CPU and GPU minimums. The Pixel C's own file
# adds the memory clock (ACTMON devfreq) as a boost node, maximum caps for
# SUSTAINED_PERFORMANCE / LOW_POWER / DISPLAY_INACTIVE, and ADPF hint sessions
# (source.android.com/docs/core/power, developer.android.com/games/optimize/adpf).
# init.dragon.rc selects it, so other foster models keep the default file.
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/powerhint.dragon.json:$(TARGET_COPY_OUT_VENDOR)/etc/powerhint.dragon.json
