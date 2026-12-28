# SPDX-License-Identifier: MIT
# Tegra X1 (every foster model): additions to LineageOS's FFmpeg Codec2 codec list.
# Android reads /vendor/etc/media_codecs_c2.xml (the FFmpeg service list) and then
# media_codecs_performance_c2.xml; its update="true" entries mark the codecs without
# hardware as software and carry the performance points. The software marks follow the
# Tegra X1 (NVDEC and the FFmpeg hwaccels), the same on every foster model; the
# performance points were measured on the Pixel C, not on the Shield TV.
# From the tegra-x1-lineage project (lineage/device-foster/tegra-x1-media).
PRODUCT_COPY_FILES += \
    device/nvidia/foster/tegra-x1-media/media_codecs_performance_c2.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_codecs_performance_c2.xml
