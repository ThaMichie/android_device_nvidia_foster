# SPDX-FileCopyrightText: 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
# Pixel C (dragon) sensors: what the IIO sub-HAL reports for the EC's sensors
# (tegra-x1-lineage). full_foster_tab.mk includes this
# file when hardware/intel/sensors-iio is present and selects TARGET_SENSORS_HAL there.
#
# The sub-HAL takes each sensor type's vendor and power (mA) from
# ro.vendor.iio.<type>.*; without them every sensor reports an empty vendor and 0 mA.
#
# Vendor: the maker of the part behind the EC, from the EC firmware's sensor table
# (Chromium EC board/ryu/board.c, release-R47-7520.B: MOTIONSENSE_CHIP_BMI160 for the
# accelerometer, gyroscope and the compass on its aux bus, MOTIONSENSE_CHIP_SI1141 for
# light and proximity). A BMI160 with a BMM150 is Bosch Sensortec; the Si1141 is
# Silicon Labs. PRODUCT_VENDOR_PROPERTIES splits on spaces, so the values are the
# makers' one-word names, Bosch and SiLabs.
#
# Power (mA): each part's typical datasheet current in the mode the EC firmware sets.
# - accel 0.18, anglvel 0.85: BMI160 datasheet (BST-BMI160-DS000-09, rev 1.0),
#   section 2.2, Table 7: accelerometer normal mode 180 uA, gyroscope normal mode
#   850 uA (each with the other in suspend).
# - magn 0.5: BMM150 datasheet (BST-BMM150-DS001-05, rev 1.4), section 4.2.4, Table 3:
#   Regular preset, 0.5 mA at 10 Hz. The EC sets exactly that preset (Chromium EC
#   driver/mag_bmm150.c, release-R47-7520.B: 9 XY / 15 Z repetitions). Google's stock
#   5.0 mA was the high-accuracy preset (4.9 mA), which the EC does not use.
# - illuminance 0.06, proximity 0.49: Si1141/42/43 datasheet rev 1.41, section 1.1,
#   Table 2: Iactive 4.3 mA (VDD 3.3 V) for 285 us per ALS VIS+IR reading and 155 us
#   per proximity reading, standby 1.4 uA. Averaged at the highest rate the tablet
#   offers (cros-ec-light/-prox sampling_frequency_available up to 50 Hz, read on
#   build 21): ALS 4.3 mA x 285 us x 50 + 1.4 uA = 0.06 mA. Proximity adds one LED
#   pulse per reading, 25.6 us (Table 2, tPS). The EC sets the LED to its maximum
#   (Chromium EC driver/als_si114x.c, firmware-smaug-7900.B, one LED on ryu: PS_LED21 =
#   0x0f), LED1_I code 0xF = 359 mA in the datasheet's LED current table, so
#   4.3 mA x 155 us x 50 + 359 mA x 25.6 us x 50 + 1.4 uA = 0.49 mA.
#   Stock (device/google/dragon sensor_hub/sensors.cpp) had 0.12 for both.
PRODUCT_VENDOR_PROPERTIES += \
    ro.vendor.iio.accel.vendor=Bosch \
    ro.vendor.iio.accel.power=0.18 \
    ro.vendor.iio.anglvel.vendor=Bosch \
    ro.vendor.iio.anglvel.power=0.85 \
    ro.vendor.iio.magn.vendor=Bosch \
    ro.vendor.iio.magn.power=0.5 \
    ro.vendor.iio.illuminance.vendor=SiLabs \
    ro.vendor.iio.illuminance.power=0.06 \
    ro.vendor.iio.proximity.vendor=SiLabs \
    ro.vendor.iio.proximity.power=0.49

# Proximity: the Si1141's proximity channel is real hardware (the EC firmware's sensor
# table has it, and its IR LED lights while it samples). It reports reflected IR
# counts. Measured on the tablet: 57 to 182 with nothing in front of the window; a
# finger on the window holds it at 65535 (saturated) or at 1 to 8 (probably the
# reflection off the cover glass blocked). A hand at 5 cm stays inside the idle range,
# so it detects touch range only. Sub-HAL patch 0006 reports it as Android's binary
# proximity sensors do (0 cm near, 5 cm far): near at 1000 and above (far again below
# 800) or at 20 and below (far again above 30), both well clear of the idle range. CTS
# SystemFeaturesTest wants the feature declared when a proximity sensor exists.
TARGET_SENSOR_HAL_FEATURES += proximity
PRODUCT_VENDOR_PROPERTIES += \
    ro.vendor.iio.proximity.near_level=1000 \
    ro.vendor.iio.proximity.near_low_level=20

# EC sensor FIFO: the sub-HAL drains the cros-ec sensor FIFO every half sampling period
# (patches 0004, 0007), about 29 times a second with the accelerometer running; each
# drain is an EC interrupt and several host commands on the EC's I2C bus. Sub-HAL patch
# 0009 lets the device set a floor for that timeout, so the EC batches samples and is
# drained less often; samples arrive up to the floor late.
DRAGON_IIO_FIFO_TIMEOUT_MIN ?= 0.25
PRODUCT_VENDOR_PROPERTIES += \
    ro.vendor.iio.fifo_timeout_min=$(DRAGON_IIO_FIFO_TIMEOUT_MIN)
