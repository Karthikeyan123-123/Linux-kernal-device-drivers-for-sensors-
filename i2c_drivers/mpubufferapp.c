
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <endian.h>
#include <inttypes.h>

#define DEVICE "/dev/iio:device0"
#define SCALE 0.000598550

struct mpu6500_scan
{
    int16_t x;
    int16_t y;
    int16_t z;
    uint16_t padding;
    int64_t timestamp;
};

int main(void)
{
    int fd;
    ssize_t bytes;

    struct mpu6500_scan scan;

    fd = open(DEVICE, O_RDONLY);

    if (fd < 0)
    {
        perror("open");
        return 1;
    }

    printf("MPU6500 Continuous Buffered Data\n");

    while (1)
    {
        bytes = read(fd, &scan, sizeof(scan));

        if (bytes < 0)
        {
            if (errno == EINTR)
                continue;

            perror("read");
            break;
        }

        if (bytes == 0)
            break;

        if (bytes != sizeof(scan))
        {
            fprintf(stderr, "Incomplete scan: %zd bytes\n", bytes);
            break;
        }

        /* Convert little-endian scan values */
        int16_t x = (int16_t)le16toh((uint16_t)scan.x);
        int16_t y = (int16_t)le16toh((uint16_t)scan.y);
        int16_t z = (int16_t)le16toh((uint16_t)scan.z);

        /* Convert raw values to m/s^2 */
        double ax = x * SCALE;
        double ay = y * SCALE;
        double az = z * SCALE;

        printf("Raw: X=%6d Y=%6d Z=%6d | ",
               x, y, z);

        printf("Acceleration: X=%8.4f Y=%8.4f Z=%8.4f m/s^2 | ",
               ax, ay, az);

        printf("Timestamp: %" PRId64 "\n",
               scan.timestamp);
    }

    close(fd);

    return 0;
}
