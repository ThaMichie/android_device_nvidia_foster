# SPDX-License-Identifier: MIT
# Pixel C (dragon): device-specific Codec2 codec list additions (tegra-x1-lineage).
# Android reads /vendor/etc/media_codecs_c2.xml (LineageOS's FFmpeg service list) and
# then media_codecs_performance_c2.xml; this file's update="true" entries mark the codecs
# without hardware as software and will carry the measured performance points.
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/media_codecs_performance_c2.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_codecs_performance_c2.xml
