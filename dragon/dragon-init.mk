# SPDX-License-Identifier: MIT
# Pixel C (dragon) common init file (tegra-x1-lineage):
# init.dragon.rc imports it instead of the Shield's init.loki_e_common.rc. Tablet
# product only, so the Shields' vendor images stay unchanged.
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/init.dragon.common.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.dragon.common.rc
endif
