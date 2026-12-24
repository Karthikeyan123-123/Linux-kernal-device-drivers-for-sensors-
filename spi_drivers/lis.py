import spidev
import time

spi = spidev.SpiDev()

# Open SPI controller 1, chip select 0
spi.open(1, 0)

# LIS3DSH configuration
spi.mode = 0b11
spi.max_speed_hz = 100000
spi.bits_per_word = 8

time.sleep(0.1)

# Read WHO_AM_I register (0x0F)
rx = spi.xfer2([0x8F, 0x00])

print("Received:", [hex(x) for x in rx])
print("WHO_AM_I:", hex(rx[1]))

if rx[1] == 0x3F:
    print("LIS3DSH detected successfully!")
else:
    print("Communication failed!")

spi.close()
