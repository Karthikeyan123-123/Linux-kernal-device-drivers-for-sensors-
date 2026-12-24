
import spidev
import time

# Register addresses
WHO_AM_I   = 0x0F
CTRL_REG4  = 0x20
CTRL_REG6  = 0x25
OUT_X_L    = 0x28

spi = spidev.SpiDev()

# Open SPI1, CS0
spi.open(1, 0)

spi.mode = 0b11
spi.max_speed_hz = 100000
spi.bits_per_word = 8


def read_register(reg):
    rx = spi.xfer2([reg | 0x80, 0x00])
    return rx[1]


def write_register(reg, value):
    spi.xfer2([reg & 0x7F, value])


def read_multiple(reg, length):
    tx = [reg | 0x80] + [0x00] * length
    rx = spi.xfer2(tx)
    return rx[1:]


def to_signed_16(low, high):
    value = (high << 8) | low

    if value & 0x8000:
        value -= 65536

    return value


try:
    # Verify sensor identity
    who = read_register(WHO_AM_I)
    print("WHO_AM_I:", hex(who))

    if who != 0x3F:
        raise RuntimeError("LIS3DSH not detected")

    # Configure 50 Hz, BDU enabled, XYZ enabled
    write_register(CTRL_REG4, 0x5F)

    # Enable automatic register address increment
    write_register(CTRL_REG6, 0x10)

    time.sleep(0.1)

    # Verify configuration
    print("CTRL_REG4:", hex(read_register(CTRL_REG4)))
    print("CTRL_REG6:", hex(read_register(CTRL_REG6)))

    print("\nReading accelerometer... Press Ctrl+C to stop\n")

    while True:
        data = read_multiple(OUT_X_L, 6)

        x = to_signed_16(data[0], data[1])
        y = to_signed_16(data[2], data[3])
        z = to_signed_16(data[4], data[5])

        print(f"X: {x:7d}  Y: {y:7d}  Z: {z:7d}")

        time.sleep(0.1)

except KeyboardInterrupt:
    print("\nStopped")

finally:
    spi.close()
