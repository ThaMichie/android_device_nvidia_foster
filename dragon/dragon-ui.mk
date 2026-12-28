#
# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#
# Pixel C user interface, only on the Pixel C (ro.hardware=dragon): the system navigation
# (framework overlay), the status bar spacing (SystemUI overlay, square corners) and the
# lightbar as an RGB notification light (lineage-sdk overlay). Also three client-target
# buffers and the frame-timing durations for SurfaceFlinger, as on the Pixel Tablet (gs201 device.mk).
#

PRODUCT_PACKAGES += \
    DragonFrameworkOverlay \
    DragonLineageSdkOverlay \
    DragonSystemUIOverlay

# SurfaceFlinger keeps up to three client-target buffers (default two), like the Pixel Tablet,
# so GPU composition does not wait for the display to release the previous target.
PRODUCT_VENDOR_PROPERTIES += \
    ro.surface_flinger.max_frame_buffer_acquired_buffers=3

# Frame timing as durations, from the Pixel Tablet values: SurfaceFlinger wakes 10.5 ms before
# the frame is due (default here 15.67 ms at 60 Hz), apps keep 16.6 ms. Unlike the Pixel Tablet,
# SurfaceFlinger keeps 10.5 ms in the earlyGl (touch) config too: measured on the Pixel C, 16.6 ms
# there makes the composite finish 6 ms earlier than needed, so each frame waits that long for scanout.
# Only the early config, which announced animations such as app switching use, gets 16.6 ms: the GPU
# composes up to six layers there and often needs more than 10.5 ms. Page swipes use earlyGl.
PRODUCT_VENDOR_PROPERTIES += \
    debug.sf.use_phase_offsets_as_durations=1 \
    debug.sf.late.sf.duration=10500000 \
    debug.sf.late.app.duration=16600000 \
    debug.sf.early.sf.duration=16600000 \
    debug.sf.early.app.duration=16600000 \
    debug.sf.earlyGl.sf.duration=10500000 \
    debug.sf.earlyGl.app.duration=16600000
