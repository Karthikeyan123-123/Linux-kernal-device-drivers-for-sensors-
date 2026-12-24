
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <inttypes.h>

#define DEVICE "/dev/iio:device0"

#define SCAN_SIZE 16

#define SCALE 0.000588399

struct lis3dsh_scan
{
    int16_t x;
    int16_t y;
    int16_t z;

    uint8_t padding[2];

    int64_t timestamp;
};

int main(void)
{
    int fd;
    ssize_t bytes;

    struct lis3dsh_scan scan;

    fd = open(DEVICE, O_RDONLY);

    if (fd < 0)
    {
        perror("open");
        return 1;
    }

    printf("LIS3DSH buffered data\n");

    while (1)
    {
        bytes = read(fd, &scan, SCAN_SIZE);

        if (bytes < 0)
        {
            if (errno == EINTR)
                continue;

            perror("read");
            break;
        }

        if (bytes == 0)
            break;

        if (bytes != SCAN_SIZE)
        {
            fprintf(stderr, "Incomplete scan: %zd bytes\n", bytes);
            continue;
        }

        double ax = scan.x * SCALE;
        double ay = scan.y * SCALE;
        double az = scan.z * SCALE;

        printf("Raw: X=%6d Y=%6d Z=%6d | ",
               scan.x, scan.y, scan.z);

        printf("Acceleration: X=%8.4f Y=%8.4f Z=%8.4f m/s^2 | ",
               ax, ay, az);

        printf("Timestamp: %" PRId64 "\n",
               scan.timestamp);
    }

    close(fd);

    return 0;
}
