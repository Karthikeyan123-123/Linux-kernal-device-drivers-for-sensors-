
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spi/spi.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/sysfs.h>
#include <linux/errno.h>

/* ==========================================
 * LIS3DSH REGISTER DEFINITIONS
 * ========================================== */

#define LIS3DSH_WHO_AM_I       0x8F

#define LIS3DSH_CTRL_REG4      0x20
#define LIS3DSH_CTRL_REG5      0x24
#define LIS3DSH_CTRL_REG6      0x25

#define LIS3DSH_OUT_X_L        0x28
#define LIS3DSH_OUT_X_H        0x29
#define LIS3DSH_OUT_Y_L        0x2A
#define LIS3DSH_OUT_Y_H        0x2B
#define LIS3DSH_OUT_Z_L        0x2C
#define LIS3DSH_OUT_Z_H        0x2D

#define LIS3DSH_ID             0x3F

/* 50 Hz, BDU enabled, XYZ enabled */
#define LIS3DSH_CTRL4_CONFIG   0x5F

/* ==========================================
 * PRIVATE DRIVER DATA
 * ========================================== */

struct lis3dsh_data
{
    struct spi_device *spi;

    /* Protect sensor register operations */
    struct mutex lock;
};

/* ==========================================
 * SPI REGISTER READ
 * ========================================== */

static int lis3dsh_read_reg(struct spi_device *spi,
                            u8 reg,
                            u8 *value)
{
    u8 tx_buf;
    int ret;

    /* Bit 7 = read operation */
    tx_buf = reg | 0x80;

    ret = spi_write_then_read(spi,
                              &tx_buf, 1,
                              value, 1);

    if (ret < 0)
        return ret;

    return 0;
}

/* ==========================================
 * SPI REGISTER WRITE
 * ========================================== */

static int lis3dsh_write_reg(struct spi_device *spi,
                             u8 reg,
                             u8 value)
{
    u8 tx_buf[2];

    /* Bit 7 = 0 for write operation */
    tx_buf[0] = reg & 0x7F;
    tx_buf[1] = value;

    return spi_write(spi, tx_buf, sizeof(tx_buf));
}

/* ==========================================
 * CONVERT TWO BYTES TO SIGNED 16-BIT VALUE
 * ========================================== */

static s16 lis3dsh_to_s16(u8 low, u8 high)
{
    u16 value;

    value = ((u16)high << 8) | low;

    return (s16)value;
}

/* ==========================================
 * READ ACCELEROMETER XYZ DATA
 * ========================================== */

static int lis3dsh_read_accel(struct spi_device *spi,
                              s16 *x,
                              s16 *y,
                              s16 *z)
{
    u8 xl, xh;
    u8 yl, yh;
    u8 zl, zh;

    int ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_X_L, &xl);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_X_H, &xh);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_Y_L, &yl);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_Y_H, &yh);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_Z_L, &zl);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, LIS3DSH_OUT_Z_H, &zh);
    if (ret < 0)
        return ret;

    /* Combine low and high bytes */

    *x = lis3dsh_to_s16(xl, xh);
    *y = lis3dsh_to_s16(yl, yh);
    *z = lis3dsh_to_s16(zl, zh);

    return 0;
}

/* ==========================================
 * SYSFS: WHO_AM_I ATTRIBUTE
 * ========================================== */

static ssize_t whoami_show(struct device *dev,
                           struct device_attribute *attr,
                           char *buf)
{
    struct lis3dsh_data *data;
    u8 who_am_i;
    int ret;

    data = dev_get_drvdata(dev);

    mutex_lock(&data->lock);

    ret = lis3dsh_read_reg(data->spi,
                           LIS3DSH_WHO_AM_I,
                           &who_am_i);

    mutex_unlock(&data->lock);

    if (ret < 0)
        return ret;

    return sysfs_emit(buf, "0x%02X\n", who_am_i);
}

static DEVICE_ATTR_RO(whoami);

/* ==========================================
 * SYSFS: ACCEL ATTRIBUTE
 * ========================================== */

static ssize_t accel_show(struct device *dev,
                          struct device_attribute *attr,
                          char *buf)
{
    struct lis3dsh_data *data;

    s16 x, y, z;
    int ret;

    data = dev_get_drvdata(dev);

    mutex_lock(&data->lock);

    ret = lis3dsh_read_accel(data->spi,
                             &x, &y, &z);

    mutex_unlock(&data->lock);

    if (ret < 0)
        return ret;

    return sysfs_emit(buf,
                      "X: %d Y: %d Z: %d\n",
                      x, y, z);
}

static DEVICE_ATTR_RO(accel);

/* ==========================================
 * SYSFS ATTRIBUTE GROUP
 * ========================================== */

static struct attribute *lis3dsh_attributes[] = {
    &dev_attr_whoami.attr,
    &dev_attr_accel.attr,
    NULL
};

static const struct attribute_group lis3dsh_attribute_group = {
    .attrs = lis3dsh_attributes,
};

/* ==========================================
 * SPI PROBE FUNCTION
 * ========================================== */

static int lis3dsh_probe(struct spi_device *spi)
{
    struct lis3dsh_data *data;

    u8 who_am_i;
    int ret;

    dev_info(&spi->dev, "LIS3DSH probe started\n");

    /* Allocate private driver memory */

    data = devm_kzalloc(&spi->dev,
                        sizeof(*data),
                        GFP_KERNEL);

    if (!data)
        return -ENOMEM;

    data->spi = spi;

    mutex_init(&data->lock);

    /* Store private data for later callbacks */

    spi_set_drvdata(spi, data);

    /* Configure SPI */

    spi->mode = SPI_MODE_3;
    spi->bits_per_word = 8;
    spi->max_speed_hz = 100000;

    ret = spi_setup(spi);

    if (ret < 0) {
        dev_err(&spi->dev,
                "SPI setup failed: %d\n", ret);
        return ret;
    }

    dev_info(&spi->dev, "SPI configuration successful\n");

    /* Verify sensor identity */

    ret = lis3dsh_read_reg(spi,
                           LIS3DSH_WHO_AM_I,
                           &who_am_i);

    if (ret < 0) {
        dev_err(&spi->dev,
                "WHO_AM_I read failed: %d\n", ret);
        return ret;
    }

    dev_info(&spi->dev,
             "WHO_AM_I = 0x%02X\n", who_am_i);

    if (who_am_i != LIS3DSH_ID) {
        dev_err(&spi->dev,
                "Unexpected sensor ID\n");
        return -ENODEV;
    }

    /* Configure full-scale range: +/- 2g */

    ret = lis3dsh_write_reg(spi,
                            LIS3DSH_CTRL_REG5,
                            0x00);

    if (ret < 0)
        return ret;

    /* Configure 50 Hz, BDU and XYZ axes */

    ret = lis3dsh_write_reg(spi,
                            LIS3DSH_CTRL_REG4,
                            LIS3DSH_CTRL4_CONFIG);

    if (ret < 0)
        return ret;

    /* Allow sensor output to stabilize */

    msleep(30);

    /* Create sysfs attributes */

    ret = devm_device_add_group(&spi->dev,
                                &lis3dsh_attribute_group);

    if (ret < 0) {
        dev_err(&spi->dev,
                "Failed to create sysfs attributes\n");
        return ret;
    }

    dev_info(&spi->dev,
             "LIS3DSH initialized successfully\n");

    return 0;
}

/* ==========================================
 * SPI REMOVE FUNCTION
 * ========================================== */

static void lis3dsh_remove(struct spi_device *spi)
{
    dev_info(&spi->dev,
             "LIS3DSH driver removed\n");
}

/* ==========================================
 * DEVICE TREE MATCHING
 * ========================================== */

static const struct of_device_id lis3dsh_of_match[] = {
    {
        .compatible = "demo,lis3dsh"
    },
    { }
};

MODULE_DEVICE_TABLE(of, lis3dsh_of_match);

/* ==========================================
 * SPI DRIVER STRUCTURE
 * ========================================== */

static struct spi_driver lis3dsh_driver = {
    .driver = {
        .name = "lis3dsh_driver",
        .of_match_table = lis3dsh_of_match,
    },

    .probe = lis3dsh_probe,
    .remove = lis3dsh_remove,
};

/* ==========================================
 * MODULE INITIALIZATION
 * ========================================== */

static int __init lis3dsh_init(void)
{
    pr_info("LIS3DSH: registering SPI driver\n");

    return spi_register_driver(&lis3dsh_driver);
}

/* ==========================================
 * MODULE CLEANUP
 * ========================================== */

static void __exit lis3dsh_exit(void)
{
    pr_info("LIS3DSH: unregistering SPI driver\n");

    spi_unregister_driver(&lis3dsh_driver);
}

module_init(lis3dsh_init);
module_exit(lis3dsh_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("LIS3DSH SPI accelerometer client driver");
