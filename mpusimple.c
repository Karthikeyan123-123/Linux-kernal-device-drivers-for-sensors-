
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>

#define I2C_DEVICE  "/dev/i2c-1"
#define MPU6500_ADDR  0x27
#define WHO_AM_I_REG  0x75

int main(void)
{
    int fd;
    uint8_t reg;
    uint8_t data;

    // Step 1: Open the I2C adapter
    fd = open(I2C_DEVICE, O_RDWR);

    if (fd < 0)
    {
        perror("Failed to open I2C device");
        return 1;
    }

    // Step 2: Select the MPU6500 slave address
    if (ioctl(fd, I2C_SLAVE, MPU6500_ADDR) < 0)
    {
        perror("Failed to select I2C slave");
        close(fd);
        return 1;
    }

    // Step 3: Select WHO_AM_I register
    reg = WHO_AM_I_REG;

    if (write(fd, &reg, 1) != 1)
    {
        perror("Failed to write register address");
        close(fd);
        return 1;
    }

    // Step 4: Read one byte from the selected register
    if (read(fd, &data, 1) != 1)
    {
        perror("Failed to read register");
        close(fd);
        return 1;
    }

    // Step 5: Display the result
    printf("MPU6500 WHO_AM_I = 0x%02X\n", data);

    if (data == 0x70)
    {
        printf("MPU6500 detected successfully!\n");
    }
    else
    {
        printf("Unexpected device identity.\n");
    }

    // Step 6: Close the I2C device
    close(fd);

    return 0;
}
