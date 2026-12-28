# SPDX-License-Identifier: MIT
# Pixel C (dragon) common init file (tegra-x1-lineage):
# init.dragon.rc imports it instead of the Shield's init.loki_e_common.rc. Tablet
# product only, so the Shields' vendor images stay unchanged.
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/init.dragon.common.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.dragon.common.rc \
    device/nvidia/foster/dragon/ueventd.dragon.rc:$(TARGET_COPY_OUT_ODM)/etc/ueventd.rc
endif

# foster's lkm.rc loads hci_uart, r8152 and cdc_* from /system/lib/modules. The tablet
# product installs the GKI modules on /vendor/lib/modules and loads those from the vendor
# list (dragon-modules.mk, compliance gap 13), so on the tablet its execs would only fail
# at every boot: leave it out there. This file is included at the end of foster's
# device.mk, after its lkm.rc copy line; the Shields keep it.
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
PRODUCT_COPY_FILES := $(filter-out %:$(TARGET_COPY_OUT_VENDOR)/etc/init/lkm.rc,$(PRODUCT_COPY_FILES))
endif
