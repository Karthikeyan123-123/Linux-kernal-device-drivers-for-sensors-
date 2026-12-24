import spidev
import time

spi = spidev.SpiDev()
spi.open(1, 0)

spi.mode = 0b11
spi.max_speed_hz = 100000
spi.bits_per_word = 8

def read_register(reg):
    rx = spi.xfer2([reg | 0x80, 0x00])
    return rx[1]

try:
    while True:
        status = read_register(0x27)

        x_l = read_register(0x28)
        x_h = read_register(0x29)

        y_l = read_register(0x2A)
        y_h = read_register(0x2B)

        z_l = read_register(0x2C)
        z_h = read_register(0x2D)

        print(
            f"STATUS={status:#04x} | "
            f"X_L={x_l:#04x} X_H={x_h:#04x} | "
            f"Y_L={y_l:#04x} Y_H={y_h:#04x} | "
            f"Z_L={z_l:#04x} Z_H={z_h:#04x}"
        )

        time.sleep(0.2)

except KeyboardInterrupt:
    print("Stopped")

finally:
    spi.close()
