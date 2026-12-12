# SPDX-License-Identifier: MIT
# Tablet build of the unified Tegra X1 tree: the same foster device (kernel, vendor,
# runtime model detection in init_foster) on AOSP's handheld base instead of
# Android TV's atv_base. For the Pixel C (dragon); any foster model boots it.
# From the tegra-x1-lineage project (lineage/device-foster).

# Sensors the Pixel C has: the EC firmware drives a BMI160 (accelerometer, gyroscope),
# a BMM150 behind it (compass) and a Si114x (light; Chromium EC board/ryu/board.h,
# branch release-R47-7520.B: CONFIG_ACCELGYRO_BMI160, CONFIG_MAG_BMI160_BMM150,
# CONFIG_ALS_SI114X 0x41), and each shows up as a cros-ec IIO device on the tablet
# (cros-ec-accel, -gyro, -mag, -light). tegra.mk turns these into
# android.hardware.sensor.*.xml; the Shield TV default is accelerometer and
# gyroscope. The EC also reports a proximity channel, which stock
# Android never declared and which read 0 on the boot test: a declared feature must
# work, so proximity is added only once it reacts.
TARGET_SENSOR_HAL_FEATURES := accelerometer compass gyroscope light

# Codec2: LineageOS's FFmpeg Codec2 service (device/mainline media-c2-hal_ffmpeg), which
# decodes on the Tegra X1's NVDEC through envideo. Pinned here, before device.mk and
# tegra.mk are inherited, so their `?= ffmpeg` defaults can switch upstream without
# changing this build.
TARGET_MEDIA_C2_HAL := ffmpeg

# The EC's real sensors through Intel's IIO sub-HAL when setup/lineage-sensors-deps.sh
# has added it. Without it there is no sensors HAL and no
# sensor feature: tegra-common disables the sensors service by default (f440161).
ifneq ($(wildcard hardware/intel/sensors-iio/Android.bp),)
TARGET_SENSORS_HAL := iio
# Vendor and power of each sensor: the sensors area file (dragon/dragon-sensors.mk).
include device/nvidia/foster/dragon/dragon-sensors.mk
endif

# No HDMI-CEC: the Pixel C has no HDMI port. tegra-common's default (?= baylibre)
# installs the TV HDMI-CEC and HDMI-connection services and declares
# android.hardware.hdmi.cec; a declared feature must exist (CDD 7/C-0-7).
# Empty selects no CEC HAL.
TARGET_TV_HDMI_CEC_HAL :=

# No dEQP level declared until a dEQP run on the Pixel C shows which one holds
# (CDD 7.1.4.1/C-2-5; tegra-common's TARGET_TEGRA_DEQP_LEVEL, compliance row 15).
TARGET_TEGRA_DEQP_LEVEL :=

# No AVF: GKI's kvm-arm.mode=protected cannot run on the Tegra X1's GICv2, so there is
# no /dev/kvm (tegra-common's TARGET_TEGRA_AVF, compliance gap 3).
TARGET_TEGRA_AVF := false

# No android.hardware.audio.low_latency yet (foster's TARGET_TEGRA_AUDIO_LOW_LATENCY,
# foster patch 0011): a declared feature must meet CDD 5.6's latency limits.
# Back to true once the mainline HAL's low-latency output is measured on the
# tablet against those limits.
TARGET_TEGRA_AUDIO_LOW_LATENCY := false

# LineageOS's mainline audio HAL, tegra-common's default, with the Pixel C's UCM profile
# (dragon-audio.mk): speakers, headphones and the built-in mics work with it, and it leaves
# the RT5677 DSP to the sound trigger HAL.
# Only the Pixel C's card (tegra-ape). No tegra-hda profile: the HDA (DisplayPort audio)
# card doesn't exist while USB-C DisplayPort out is off; add it with DP.
TARGET_AUDIO_HAL := mainline
TARGET_AUDIO_MAINLINE_UCM_PROFILES := base

# The card's front end offers 8-192 kHz, but the RT5677 runs from a fixed 12.288 MHz MCLK
# shared with its 48 kHz-only speaker and headphone links, so only 48 kHz works.
# The mainline HAL takes the rates a card can do from this board property. The
# kernel side (the card fixed at 48 kHz in the DT) makes it redundant once it is in.
PRODUCT_VENDOR_PROPERTIES += \
    vendor.audio.mainline.card.C.rates=48000

# boot.img and recovery.img are the Pixel C's vboot-signed images (dragon-bootimage.mk;
# foster's TARGET_TEGRA_DEVICE_BOOTIMG, foster patch 0012): depthcharge boots only
# ChromeOS verified-boot kernels from the eMMC, and the target files, the install
# package and LineageOS's recovery updater all take these two images.
TARGET_TEGRA_DEVICE_BOOTIMG := true

# Graphics buffers in the GPU's own layout.
# tegra-common's default allocator is minigbm-upstream with platform "nouveau", minigbm's
# generic dumb driver: every window and display buffer is pitch-linear. nouveau renders
# into those slowly (a full-screen pass 19-24 ms vs 1-3 ms tiled, ui-perf) and nvc0 turns
# depth and stencil off with a pitch-linear colour buffer (nvc0_validate_fb). GloDroid's
# gbm_mesa backend lets Mesa allocate instead: on the nouveau render node nvc0 picks
# block-linear (kind 0xfe, Tegra sector layout) unless the buffer has CPU usage, and
# reports the modifier, which drm_hwcomposer passes to AddFB2; kernel patch 0011 lets the
# display accept it. Buffers with CPU usage stay linear. Measured on build 20: launcher
# swipes 92 % -> 20 % janky, p50 97 -> 32 ms.
TARGET_MINIGBM_PLATFORM := gbm_mesa

$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)
$(call inherit-product, device/nvidia/foster/device.mk)

# Wi-Fi: the Pixel C's board-specific stock firmware as a module that replaces
# linux-firmware's Cypress 4354 package, whose CLM blob the stock firmware refuses
# (no Wi-Fi on build 15). Written by lineage/apply.sh when the stock firmware is
# staged; dragon-firmware.mk then leaves that one file to the module.
ifneq ($(wildcard vendor/tegra-x1-lineage/dragon-firmware/Android.bp),)
PRODUCT_PACKAGES += dragon_bcm4354
endif

# The tablet's core features (touchscreen and multitouch, screen orientations,
# home screen, input methods, backup, print, device admin, picture-in-picture...).
# The TV product gets tv_core_hardware.xml from atv_base; full_base.mk brings no
# such file, so without this the tablet declares none of them (CDD 2.6 and
# 7/C-0-7; AOSP's tablet devices install the same file).
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/tablet_core_hardware.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/tablet_core_hardware.xml

# The touchscreen (Synaptics 06CB:3370 over HID-I2C) tracks 10 contacts (ABS_MT_SLOT
# 0-9 on build 20), so it qualifies for jazzhand (5 or more independent points). The
# file also declares the faketouch features a touchscreen implies; without them
# CTS SystemFeaturesTest#testTouchScreenFeatures fails (build 20, compliance smoke set).
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.touchscreen.multitouch.jazzhand.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.touchscreen.multitouch.jazzhand.xml

# Cameras: libcamera and its HAL (dragon-camera.mk, from lineage/apply.sh; it does
# nothing without external/libcamera-upstream)
$(call inherit-product-if-exists, device/nvidia/foster/dragon/dragon-camera.mk)

# Metadata encryption of /data (fstab.dragon): the current dm-default-key interface, as
# source.android.com/docs/security/features/encryption/metadata asks for devices on
# Android 11 or later. vold would pick it from the API level as well; set it explicitly.
PRODUCT_VENDOR_PROPERTIES += ro.crypto.dm_default_key.options_format.version=2

# KeyMint runs in software here (no TEE KeyMint for the Pixel C):
# withdraw android.hardware.hardware_keystore, which its APEX declares.
ifneq ($(TARGET_SUPPORTS_HARDWARE_BACKED_SECURITY),true)
PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/dragon-no-hardware-keystore.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/dragon-no-hardware-keystore.xml
endif

PRODUCT_NAME := full_foster_tab
PRODUCT_DEVICE := foster
PRODUCT_BRAND := NVIDIA
PRODUCT_MANUFACTURER := NVIDIA
# init_foster sets the real model at boot (Pixel C: "Pixel C", product "ryu")
PRODUCT_MODEL := Tegra X1 tablet
