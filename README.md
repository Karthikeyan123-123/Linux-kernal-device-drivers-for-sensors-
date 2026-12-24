# Linux Kernel Sensor Drivers – IIO Framework

A hands-on Embedded Linux kernel driver development project using Raspberry Pi 5. This repository demonstrates how to develop sensor drivers using the Linux **Industrial I/O (IIO) subsystem**, with SPI and I²C communication interfaces.

The project focuses on understanding Linux kernel driver architecture, sensor register communication, IIO channels, raw data acquisition, scaling, triggers, and buffered data acquisition.

## Hardware Platform

- **Host:** Raspberry Pi 5
- **Operating System:** Raspberry Pi OS
- **Kernel:** Linux 6.18
- **Language:** C
- **Subsystem:** Linux Industrial I/O (IIO)

## Sensors Implemented

### 1. LIS3DSH – SPI Accelerometer

**Sensor:** STMicroelectronics LIS3DSH  
**Interface:** SPI  
**Microcontroller board:** STM32F407G-DISC1 (onboard accelerometer)

Features:
- SPI communication using Linux SPI APIs.
- WHO_AM_I register verification (`0x3F`).
- SPI mode 3 configuration.
- X, Y and Z accelerometer channel implementation.
- Raw sensor data acquisition.
- Acceleration scale reporting.
- Multi-byte SPI burst reading.
- IIO triggered-buffer support.
- Timestamped XYZ data acquisition.
- Hrtimer-based periodic triggering.

### 2. MPU6500 – I²C Accelerometer

**Sensor:** InvenSense MPU6500  
**Interface:** I²C  
**I²C address:** `0x68`

Features:
- I²C communication using `i2c_transfer()`.
- WHO_AM_I register verification (`0x70`).
- Sensor initialization and power management.
- X, Y and Z accelerometer channel implementation.
- Raw sensor data acquisition.
- Acceleration scale reporting.
- Six-byte consecutive I²C burst reading.
- IIO triggered-buffer support.
- Timestamped XYZ data acquisition.
- Hrtimer-based periodic triggering.

## Linux IIO Architecture

Both drivers use the Linux IIO framework to provide a standardized interface for sensor data acquisition.

```text
                 Userspace Application
                          |
                          |
                   /dev/iio:deviceX
                          |
                          |
                    IIO Subsystem
                          |
                 IIO Buffer / Trigger
                          |
                          |
                 Sensor Client Driver
                     /         \
                    /           \
                 SPI             I2C
                  |               |
              LIS3DSH          MPU6500
```

## IIO Features Explored

| IIO Feature | Description |
|---|---|
| `struct iio_dev` | Represents the sensor in the IIO subsystem |
| `iio_chan_spec` | Defines X, Y and Z measurement channels |
| `read_raw()` | Reads individual sensor measurements |
| `IIO_CHAN_INFO_SCALE` | Exposes physical measurement scale |
| Scan elements | Selects channels included in buffered scans |
| IIO trigger | Requests periodic data acquisition |
| Trigger handler | Reads sensor data when triggered |
| IIO buffer | Stores successive sensor scans |
| Timestamp | Records acquisition trigger timestamps |

## Project Directory Structure

```text
Linux-kernel-device-drivers-for-sensors/
│
├── README.md
│
├── SPI/
│   └── |
│       ├── spiiio.c
│       ├── Makefile
│       └── lis3dsh-overlay.dts
│
├── I2C/
│   └── |
│       ├── mpu6500_iio.c
│       ├── Makefile
│       └── mpu6500-overlay.dts

```

*The directory structure above is the recommended organization for this repository.*

## Building the Kernel Modules

The following commands assume the matching Raspberry Pi kernel headers are installed.

### Build LIS3DSH SPI Driver

```bash
cd SPI/LIS3DSH
make
```

### Build MPU6500 I²C Driver

```bash
cd I2C/MPU6500
make
```

## Loading the Drivers

Load the IIO core and triggered-buffer support:

```bash
sudo modprobe industrialio
sudo modprobe industrialio-triggered-buffer
```

For hrtimer-based triggering:

```bash
sudo modprobe iio-trig-hrtimer
```

Load the appropriate sensor module:

```bash
sudo insmod spiiio.ko
```

Or:

```bash
sudo insmod mpu6500_iio.ko
```

## Checking IIO Devices

List registered IIO devices:

```bash
ls /sys/bus/iio/devices/
```

Identify the sensor:

```bash
for d in /sys/bus/iio/devices/iio:device*; do
    echo "$d : $(cat "$d/name")"
done
```

Read individual accelerometer values:

```bash
cat /sys/bus/iio/devices/iio:deviceX/in_accel_x_raw
cat /sys/bus/iio/devices/iio:deviceX/in_accel_y_raw
cat /sys/bus/iio/devices/iio:deviceX/in_accel_z_raw
cat /sys/bus/iio/devices/iio:deviceX/in_accel_scale
```

Replace `X` with the actual IIO device number.

## Buffered Data Acquisition

Both drivers demonstrate IIO triggered-buffer acquisition.

The acquisition process:

1. Configure the desired scan channels.
2. Create and configure an IIO trigger.
3. Attach the trigger to the sensor.
4. Configure buffer capacity.
5. Enable buffered acquisition.
6. Read collected scans through `/dev/iio:deviceX`.

Example channel configuration:

```bash
echo 1 | sudo tee scan_elements/in_accel_x_en
echo 1 | sudo tee scan_elements/in_accel_y_en
echo 1 | sudo tee scan_elements/in_accel_z_en
echo 1 | sudo tee scan_elements/in_timestamp_en
```

Configure buffer capacity and enable acquisition:

```bash
echo 256 | sudo tee buffer/length
echo 1 | sudo tee buffer/enable
```

Read buffered data using a userspace application:

```bash
sudo ./read_sensor
```

Stop acquisition:

```bash
echo 0 | sudo tee buffer/enable
```

## Learning Outcomes

Through this project, I explored:

- Linux device model and kernel driver architecture.
- SPI controller and SPI client driver concepts.
- I²C adapter and I²C client driver concepts.
- Device Tree matching and driver binding.
- Linux IIO subsystem architecture.
- Sensor channel definitions and raw data acquisition.
- Physical measurement scaling.
- Triggered-buffer implementation.
- Timestamped sensor data acquisition.
- Communication between kernel drivers and userspace applications.

## Future Improvements

- Implement hardware data-ready interrupt triggering.
- Add gyroscope channels for MPU6500.
- Implement FIFO-based sensor acquisition.
- Explore DMA-based data transfers where supported.
- Add sensor calibration and improved measurement accuracy.
- Develop userspace applications for real-time sensor visualization.

## Repository Purpose

This project is part of my Embedded Linux and Linux kernel driver development journey, focusing on practical sensor integration and understanding how Linux provides standardized hardware interfaces through its kernel subsystems.

**Technologies:** C | Linux Kernel | Embedded Linux | Raspberry Pi 5 | SPI | I²C | Device Tree | Linux IIO | Kernel Modules
