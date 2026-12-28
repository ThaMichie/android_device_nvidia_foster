# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Pixel C cameras: upstream libcamera with its simple pipeline handler
# and software ISP as the camera HAL3 module camera.libcamera, served by LineageOS's
# AIDL camera provider (hardware/lineage/interfaces/camera). libcamera comes from
# external/libcamera-upstream (setup/lineage-camera-deps.sh, lineage/apply.sh); without
# it the tablet builds without cameras.
# From the tegra-x1-lineage project (lineage/device-foster).

ifneq ($(wildcard external/libcamera-upstream/Android.bp),)

PRODUCT_SOONG_NAMESPACES += external/libcamera-upstream

PRODUCT_PACKAGES += \
    android.hardware.camera.provider-service.lineage \
    camera.libcamera \
    ipa_softisp \
    libcamera_softisp_imx219.yaml \
    libcamera_softisp_uncalibrated.yaml

# cam, libcamera's capture tool, as /vendor/bin/cam
PRODUCT_PACKAGES_DEBUG += \
    libcamera-cam

# hw_get_module() picks camera.libcamera.so. The FMQ sizes are the provider's own
# defaults (1 MiB, CameraDeviceSession.cpp): set, they keep the provider from
# falling back to the platform names ro.camera.*.fmq.size
PRODUCT_VENDOR_PROPERTIES += \
    ro.hardware.camera=libcamera \
    ro.vendor.camera.req.fmq.size=1048576 \
    ro.vendor.camera.res.fmq.size=1048576

PRODUCT_COPY_FILES += \
    device/nvidia/foster/dragon/camera/camera_hal.yaml:$(TARGET_COPY_OUT_VENDOR)/etc/libcamera/camera_hal.yaml \
    device/nvidia/foster/dragon/camera/configuration.yaml:$(TARGET_COPY_OUT_VENDOR)/etc/libcamera/configuration.yaml \
    device/nvidia/foster/dragon/camera/media_profiles_dragon.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_profiles_dragon.xml

# Camcorder profiles for both cameras: Android reads media_profiles<variant>.xml, so
# the Tegra devices' media_profiles_V1_0.xml (camera 0 only) stays for the others
PRODUCT_VENDOR_PROPERTIES += \
    ro.media.xml_variant.profiles=_dragon

# Camera features: the back (android.hardware.camera) and front
# (android.hardware.camera.front) cameras, each with android.hardware.camera.any.
# Declared once apps stream from both cameras and the camera CTS passes on the
# installed build (CDD 7/C-0-7: no declared feature that doesn't work).
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.camera.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.xml \
    frameworks/native/data/etc/android.hardware.camera.front.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.front.xml

endif
