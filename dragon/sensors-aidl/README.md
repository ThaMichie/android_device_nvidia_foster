# Pixel C sensors HAL (AIDL)

`android.hardware.sensors-service.dragon` is a native `android.hardware.sensors`
ISensors V3 service (NDK backend) over the Chrome EC sensor hub's IIO devices. It
replaces the libhardware `sensors-iio` sub-HAL under the multihal.

| Sensor | IIO device | Mode |
|---|---|---|
| Accelerometer (BMI160) | cros-ec-accel | continuous |
| Gyroscope + uncalibrated | cros-ec-gyro | continuous; zero-rate bias in the HAL |
| Magnetometer + uncalibrated (BMM150) | cros-ec-mag | continuous; hard-iron bias in the HAL |
| Light (Si1141) | cros-ec-light | on-change |
| Proximity (Si1141), binary 0/5 cm | cros-ec-prox | on-change |
| Significant motion | cros-ec-activity (events) | one-shot, wake-up |

## Power

A device with no active sensor has its buffer off and `sampling_frequency` 0, so the EC
does not sample it. Rates follow the fastest request on the device. Batching uses the
EC FIFO through `hwfifo_timeout`, so the EC interrupts once per batch instead of once per
sample.

## Properties

These are all optional:

- `ro.vendor.sensors.dragon.<accel|anglvel|magn>.matrix` takes 9 numbers, row-major. It
  maps device axes to Android axes; the default is the identity.
- `ro.vendor.sensors.dragon.prox.{near,far,near_low,far_low}` default to 1000, 800, 20
  and 30, the measured thresholds in `dragon-sensors.mk`.

## Selecting it

Set `DRAGON_SENSORS_AIDL := true` (see `full_foster_tab.mk`). This is for test builds
only, until VTS (`VtsAidlHalSensorsTargetTest`) and `CtsSensorTestCases` pass at least as
well as the b29 sub-HAL baseline, with equal or lower screen-off EC interrupts and
current.

## Open items, checked on the first test build

- **Flush.** With the kernel patch "ANDROID: iio: cros_ec_sensors: opt-in flush marker in
  the buffer", the HAL enables the `in_<type>_flush` scan element, writes `flush` and
  reports FLUSH_COMPLETE when the EC's marker record arrives (1 s bound if it never does,
  counted in the log). Without the patch it rewrites `hwfifo_timeout` and drains for 30 ms.
- **Direct channel.** Ashmem only, for accel, gyro (both) and mag (both), at the highest
  RateLevel (NORMAL 50, FAST 200, VERY_FAST 800 Hz) the device's top
  `sampling_frequency_available` reaches. Direct reports are written as 104-byte
  sensors_event_t records, counter last, kept near their own rate when the EC runs faster
  for another client, and turn batching off for the device while they run. Check
  SensorDirectReportTest and the measured rates on the first test build; lower a sensor's
  advertised level if its measured rate misses.
- **Axes.** The default is the identity, which is what the sub-HAL reports today. Check
  it against the CTS orientation tests.
- **SELinux.** The IIO event fd ioctl (`IIO_GET_EVENT_FD_IOCTL`) on `/dev/iio:device*`
  may need an `allowxperm` rule. Add it only if the test build logs the denial.
- **Gyro bias.** The EC applies no gyro offset, so the HAL estimates the bias while the
  tablet is still: gyro steady and accelerometer still (`GyroCalibration.h`). Without an
  accelerometer client nothing is estimated. Check that it converges: after 5 s still, the
  calibrated gyro's mean should be within 0.01 rad/s.
- **device/mainline.** It must accept `TARGET_SENSORS_HAL := dragon` without adding its
  own HAL.
