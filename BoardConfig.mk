#
# Copyright (C) 2018 The LineageOS Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

BOARD_FLASH_BLOCK_SIZE             := 4096
BOARD_BOOTIMAGE_PARTITION_SIZE     := 26738688
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 26767360
BOARD_CACHEIMAGE_PARTITION_SIZE    := 268435456
BOARD_USERDATAIMAGE_PARTITION_SIZE := 10099646976
BOARD_SYSTEMIMAGE_PARTITION_SIZE   := 2147483648
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
# Pixel C: launched with Android 6.0 (ro.board.first_api_level)
BOARD_SHIPPING_API_LEVEL := 23
# Pixel C: system and vendor are logical partitions in a super pool spread over APP
# (3584 MiB, GPT: 7340032 sectors; it also holds the LP metadata) and VNR (304 MiB,
# 622592 sectors). The images get no fixed size: each is built to its content
# plus the reserved headroom below.
BOARD_SYSTEMIMAGE_PARTITION_SIZE   :=
BOARD_VENDORIMAGE_PARTITION_SIZE   :=
# room for add-ons: the smaller of the two sizes LineageOS reserves for them
BOARD_SYSTEMIMAGE_PARTITION_RESERVED_SIZE ?= 1188036608
BOARD_SYSTEMIMAGE_EXTFS_INODE_COUNT ?= -1
BOARD_VENDORIMAGE_PARTITION_RESERVED_SIZE := 33554432
BOARD_SUPER_PARTITION_BLOCK_DEVICES   := APP VNR
BOARD_SUPER_PARTITION_METADATA_DEVICE := APP
BOARD_SUPER_PARTITION_APP_DEVICE_SIZE := 3758096384
BOARD_SUPER_PARTITION_VNR_DEVICE_SIZE := 318767104
BOARD_SUPER_PARTITION_SIZE            := 4076863488
BOARD_SUPER_PARTITION_GROUPS          := dragon_dynamic_partitions
# super minus 4 MiB for the LP metadata (2 slots x 64 KiB, primary + backup, geometry)
BOARD_DRAGON_DYNAMIC_PARTITIONS_SIZE  := 4072669184
BOARD_DRAGON_DYNAMIC_PARTITIONS_PARTITION_LIST := system vendor
# Pixel C: KERN-A and recovery are 32 MiB each (the Shields' 25.5 MiB)
BOARD_BOOTIMAGE_PARTITION_SIZE     := 33554432
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 33554432
else
BOARD_VENDORIMAGE_PARTITION_SIZE   := 566231040
endif
TARGET_USERIMAGES_USE_EXT4         := true
BOARD_CACHEIMAGE_FILE_SYSTEM_TYPE  := ext4
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_COPY_OUT_VENDOR             := vendor
BOARD_USES_METADATA_PARTITION      := true

# Assert
TARGET_OTA_ASSERT_DEVICE := foster,darcy,jetson,loki,mdarcy,nx,dragon

# Boot image
BOARD_CUSTOM_BOOTIMG    := true
BOARD_CUSTOM_BOOTIMG_MK := device/nvidia/foster/mkbootimg.mk
BOARD_MKBOOTIMG_ARGS    := --header_version 1
BOARD_RAMDISK_USE_XZ    := true

# Bootloader versions
TARGET_BOARD_INFO_FILE := device/nvidia/foster/board-info.txt

# Bluetooth
TARGET_VENDOR_PROP += device/nvidia/foster/bluetooth.prop

# Charger
WITH_LINEAGE_CHARGER := false

# Kernel
ifeq ($(TARGET_PREBUILT_KERNEL),)
TARGET_KERNEL_PLATFORM_TARGET := tegra
TARGET_KERNEL_SOURCE          := vendor/nvidia/$(TARGET_KERNEL_PLATFORM_TARGET)
BOARD_KERNEL_IMAGE_NAME       := Image.gz
endif

BOARD_KERNEL_CMDLINE          := firmware_class.path=/vendor/firmware cpufreq.default_governor=performance cma=512MB nouveau.atomic=1
include device/nvidia/foster/modules.mk

# Recovery
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
# Pixel C: its own partition names (VNR, MD1) and /data encryption flags
TARGET_RECOVERY_FSTAB        := device/nvidia/foster/initfiles/fstab.dragon
else
TARGET_RECOVERY_FSTAB        := device/nvidia/foster/initfiles/fstab.emmc
endif
TARGET_RECOVERY_UPDATER_LIBS := librecoveryupdater_tegra
TARGET_RECOVERY_PIXEL_FORMAT := BGRA_8888

# Releasetools
TARGET_RELEASETOOLS_EXTENSIONS := device/nvidia/foster/releasetools

# Security Patch Level
VENDOR_SECURITY_PATCH := 2024-12-05

# SELinux
BOARD_VENDOR_SEPOLICY_DIRS += device/nvidia/foster/sepolicy/vendor

# Verity
# Only needed for signing
BOARD_AVB_ENABLE := false

include device/nvidia/t210-common/BoardConfigCommon.mk

# Pixel C (dragon): three client-target buffers, as on the Pixel Tablet (tegra-x1-lineage);
# tablet product only, a Shield TV build keeps the default
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
NUM_FRAMEBUFFER_SURFACE_BUFFERS := 3
endif

# Pixel C (dragon): Vulkan through Mesa NVK, only with DRAGON_VULKAN=nvk
# (tegra-x1-lineage, tegra-x1-vulkan/tegra-x1-vulkan.mk)
DRAGON_VULKAN ?= nvk
ifeq ($(DRAGON_VULKAN),nvk)
ifeq ($(filter nouveau,$(BOARD_MESA3D_VULKAN_DRIVERS)),)
BOARD_MESA3D_VULKAN_DRIVERS += nouveau
endif
else
BOARD_MESA3D_VULKAN_DRIVERS := $(filter-out nouveau,$(BOARD_MESA3D_VULKAN_DRIVERS))
endif

# Pixel C (dragon): SELinux additions for the tablet's own sysfs paths (tegra-x1-lineage);
# tablet product only, so a Shield TV build keeps its own policy
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
BOARD_VENDOR_SEPOLICY_DIRS += device/nvidia/foster/dragon/sepolicy
endif

# Private overlay of the tegra-x1-lineage project, optional (untracked)
-include vendor/tegra-x1-lineage/private/board.mk
