# SPDX-License-Identifier: Apache-2.0
# Pixel C (dragon) kernel modules to load at boot, appended to device/nvidia/foster
# modules.mk. Built by android_kernel_nvidia_tegra-build with the Pixel C fragment
# (tegra-x1-lineage lineage/kernel-tegra-build). On the Shield nothing in its device
# tree matches them, so loading them there is harmless.
BOARD_VENDOR_KERNEL_MODULES_LOAD += \
    cros_ec_i2c \
    cros_ec_dev \
    cros_ec_chardev \
    cros_ec_sysfs \
    cros_ec_lightbar \
    cros-ec-sensorhub \
    cros_ec_sensors \
    cros_ec_lid_angle \
    cros_ec_light_prox \
    cros_ec_hwmon \
    i2c-cros-ec-tunnel \
    extcon-usbc-cros-ec \
    rtc-cros-ec \
    panel-jdi-lpm102a188a \
    lp855x_bl \
    i2c-hid-of \
    snd-soc-rt5677 \
    snd-soc-rt5677-spi \
    snd-soc-max98357a \
    snd-soc-nau8825 \
    tpm \
    tpm_i2c_infineon \
    v4l2-cci \
    tegra-video \
    imx219 \
    imx208 \
    ad5823 \
    tegra_wdt \
    cros_usbpd_notify \
    cros_usbpd-charger \
    cros-ec-typec \
    gpio-cros-ec \
    brcmfmac-cyw \
    lm90

# lm90: the TMP451 (board and SoC-diode temperatures). Its thermal zones (kernel patch
# "arm64: tegra: smaug: Thermal zones for the TMP451") register only when it probes,
# and the board zone is the thermal HAL's skin (SKIN) sensor. It is built already;
# without this line it stayed unloaded (seen in a thermal run, 2026-12-03).

# cros_ec_debugfs is not built: it only adds the EC's console log and panic info
# under debugfs, which Android never mounts on user builds
# (source.android.com/docs/core/architecture/kernel/using-debugfs-12). For EC
# debugging, build a test kernel with CONFIG_CROS_EC_DEBUGFS=m (ktest.sh).

# brcmfmac-cyw: kernel patch 0063 drives the BCM4354 with the Cypress vendor ops (the
# sae_ext handlers WPA3 needs); brcmfmac asks for that module at probe time, and
# Android has no modprobe helper, so it has to be loaded up front.

# Recovery runs from its own ramdisk: give it the Pixel C's display (JDI panel, LP8557
# backlight), touch (I2C HID) and the EC with its I2C tunnel to the battery gauge, or
# LineageOS Recovery stays dark on the Pixel C. With a Kleaf kernel vendor/lineage's
# kernel.mk doesn't collect dependencies, so they're listed too, before their users
# (from modinfo: i2c-hid-of needs i2c-hid, the EC modules cros-ec-proto).
DRAGON_RECOVERY_MODULES := \
    panel-jdi-lpm102a188a \
    lp855x_bl \
    i2c-hid \
    i2c-hid-of \
    cros-ec-proto \
    cros_ec \
    cros_ec_i2c \
    cros_ec_dev \
    i2c-cros-ec-tunnel
# Only in the tablet product: the Shields' recovery stays as LineageOS builds it (and
# within their 25.5 MiB recovery partition).
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
RECOVERY_KERNEL_MODULES += $(addsuffix .ko,$(DRAGON_RECOVERY_MODULES))
BOARD_RECOVERY_KERNEL_MODULES_LOAD += $(DRAGON_RECOVERY_MODULES)
# foster's recovery list carries Shield hardware the Pixel C does not have or recovery never
# uses: SATA/AHCI (no SATA port), the PCIe host (no controller node in the Pixel C DTB),
# MTD/SPI NOR (the QSPI firmware flash: recovery never reads or writes it), the Shield
# controller HID drivers, and pwm-fan (recovery runs no fan control). None of the modules
# recovery keeps depends on them (b27 modules.dep). The recovery partition is 32 MiB and was
# at 98.90 % in build 27 (CheckSize fails at 99 %); these save about 0.31 MB compressed.
# Android's own module lists are unchanged.
DRAGON_RECOVERY_DROP := libata libahci libahci_platform ahci_tegra pci-tegra \
    spi-nor mtd mtd_blkdevs mtdblock hid-nvidia-shield hid-nvidia-shield-oot pwm-fan
RECOVERY_KERNEL_MODULES := $(filter-out $(addsuffix .ko,$(DRAGON_RECOVERY_DROP)),$(RECOVERY_KERNEL_MODULES))
BOARD_RECOVERY_KERNEL_MODULES_LOAD := $(filter-out $(DRAGON_RECOVERY_DROP),$(BOARD_RECOVERY_KERNEL_MODULES_LOAD))
endif

# GKI modules on /vendor (compliance gap 13, workarounds W15). The Tegra X1 has no
# system_dlkm partition, so LineageOS's mixed kernel build puts the 83 GKI modules on
# /system/lib/modules, where nothing loads their modules.load and which the platform's
# SELinux test only accepts with an exemption. Without a system_dlkm partition the
# documented place for them is the vendor module directory
# (source.android.com/docs/core/architecture/partitions/vendor-odm-dlkm-partition): turn
# mixed mode off for the tablet product and kernel.mk (with apply.sh's fix for the Kleaf
# path) installs every module, GKI ones included, on /vendor/lib/modules. Kleaf ships them
# stripped and signed, and kernel.mk copies them as they are (13.0 MiB; build 20's vendor
# image used 228 of 304 MiB). Load the GKI modules that loaded from /system before: zram
# (swap; init.dragon.common.rc), and foster lkm.rc's hci_uart, r8152 and cdc_*; modprobe
# pulls in zsmalloc, bluetooth, btbcm, usbnet and mii.
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
TARGET_KERNEL_MIXED_MODE := false
BOARD_VENDOR_KERNEL_MODULES_LOAD += \
    zram \
    hci_uart \
    r8152 \
    cdc_eem \
    cdc_ether \
    cdc_ncm
# btsdio: the same Bluetooth core as the UART path (hci_uart above); keep it built, never load it.
BOARD_VENDOR_KERNEL_MODULES_BLOCKLIST_FILE := device/nvidia/foster/dragon/dragon-modules.blocklist
endif

# foster's modules.mk lists four modules that LineageOS's 6.18 kernel doesn't build
# (in no branch of android_kernel_nvidia_kernel or tegra-build as of 2026-11-30): the
# MAX77620 restart driver, a Switch panel and the Switch's rm31080a touchscreen. The
# kernel step stops copying them. Leave out each one the kernel's module list doesn't
# name; once LineageOS adds it to tegra-build, it is kept again. hwmon: built into the
# core on ACK android17-6.18-2026-12 and later (apply.sh drops it from the list there).
DRAGON_TEGRA_BUILD := kernel/platform/kernel-$(TARGET_KERNEL_VERSION)/vendor/nvidia/tegra/BUILD.bazel
DRAGON_UNBUILT_MODULES := $(foreach m,max77620-restart panel-jdi-58-1440-810 rm31080a_ctrl rm31080a_ts hwmon,\
    $(if $(shell grep -s -l '/$(m)\.ko"' $(DRAGON_TEGRA_BUILD)),,$(m)))
ifneq ($(DRAGON_UNBUILT_MODULES),)
BOOT_KERNEL_MODULES := $(filter-out $(addsuffix .ko,$(DRAGON_UNBUILT_MODULES)),$(BOOT_KERNEL_MODULES))
RECOVERY_KERNEL_MODULES := $(filter-out $(addsuffix .ko,$(DRAGON_UNBUILT_MODULES)),$(RECOVERY_KERNEL_MODULES))
BOARD_VENDOR_RAMDISK_KERNEL_MODULES_LOAD := $(filter-out $(DRAGON_UNBUILT_MODULES),$(BOARD_VENDOR_RAMDISK_KERNEL_MODULES_LOAD))
BOARD_VENDOR_KERNEL_MODULES_LOAD := $(filter-out $(DRAGON_UNBUILT_MODULES),$(BOARD_VENDOR_KERNEL_MODULES_LOAD))
BOARD_RECOVERY_KERNEL_MODULES_LOAD := $(filter-out $(DRAGON_UNBUILT_MODULES),$(BOARD_RECOVERY_KERNEL_MODULES_LOAD))
endif
