
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spi/spi.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/bitops.h>
#include <linux/string.h>

#include <linux/iio/iio.h>
#include <linux/iio/buffer.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/iio/trigger_consumer.h>

/* LIS3DSH registers */
#define LIS3DSH_WHO_AM_I       0x8F
#define LIS3DSH_CTRL_REG4      0x20
#define LIS3DSH_CTRL_REG5      0x24
#define LIS3DSH_CTRL_REG6      0x25

#define LIS3DSH_OUT_X_L        0x28
#define LIS3DSH_OUT_Y_L        0x2A
#define LIS3DSH_OUT_Z_L        0x2C

#define LIS3DSH_DEVICE_ID      0x3F

/* LIS3DSH CTRL_REG6: enable address increment */
#define LIS3DSH_ADD_INC        BIT(4)

/* Private driver data */
struct lis3dsh_data {
    struct spi_device *spi;
    struct mutex lock;
};

/*
 * Scan layout:
 *
 * X:         16 bits
 * Y:         16 bits
 * Z:         16 bits
 * Padding:    16 bits (for timestamp alignment)
 * Timestamp:  64 bits
 */
struct lis3dsh_scan {
    __le16 x;
    __le16 y;
    __le16 z;
    s64 timestamp __aligned(8);
};

/* Read consecutive registers using SPI */
static int lis3dsh_read_block(struct spi_device *spi,
                              u8 reg,
                              u8 *rx,
                              size_t len)
{
    u8 tx = reg | 0x80;

    return spi_write_then_read(spi, &tx, 1, rx, len);
}

/* Read one register */
static int lis3dsh_read_reg(struct spi_device *spi,
                            u8 reg,
                            u8 *value)
{
    return lis3dsh_read_block(spi, reg, value, 1);
}

/* Write one register */
static int lis3dsh_write_reg(struct spi_device *spi,
                             u8 reg,
                             u8 value)
{
    u8 tx[2] = { reg, value };

    return spi_write(spi, tx, sizeof(tx));
}

/* Read one axis as a signed 16-bit value */
static int lis3dsh_read_axis(struct spi_device *spi,
                             u8 reg,
                             s16 *value)
{
    u8 raw[2];
    int ret;

    ret = lis3dsh_read_block(spi, reg, raw, sizeof(raw));
    if (ret < 0)
        return ret;

    *value = (s16)((u16)raw[1] << 8 | raw[0]);

    return 0;
}

/* IIO read_raw callback */
static int lis3dsh_read_raw(struct iio_dev *indio_dev,
                            const struct iio_chan_spec *chan,
                            int *val,
                            int *val2,
                            long mask)
{
    struct lis3dsh_data *data = iio_priv(indio_dev);
    s16 sample;
    int ret;

    switch (mask) {

    case IIO_CHAN_INFO_RAW:

        mutex_lock(&data->lock);

        ret = lis3dsh_read_axis(data->spi,
                                (u8)chan->address,
                                &sample);

        mutex_unlock(&data->lock);

        if (ret < 0)
            return ret;

        *val = sample;

        return IIO_VAL_INT;

    case IIO_CHAN_INFO_SCALE:

        *val = 0;
        *val2 = 588399;

        return IIO_VAL_INT_PLUS_NANO;

    default:
        return -EINVAL;
    }
}

/* IIO operations */
static const struct iio_info lis3dsh_info = {
    .read_raw = lis3dsh_read_raw,
};

/* X, Y and Z channels */
static const struct iio_chan_spec lis3dsh_channels[] = {

    {
        .type = IIO_ACCEL,
        .modified = 1,
        .channel2 = IIO_MOD_X,
        .address = LIS3DSH_OUT_X_L,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE),
        .scan_index = 0,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_LE,
        },
    },

    {
        .type = IIO_ACCEL,
        .modified = 1,
        .channel2 = IIO_MOD_Y,
        .address = LIS3DSH_OUT_Y_L,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE),
        .scan_index = 1,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_LE,
        },
    },

    {
        .type = IIO_ACCEL,
        .modified = 1,
        .channel2 = IIO_MOD_Z,
        .address = LIS3DSH_OUT_Z_L,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE),
        .scan_index = 2,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_LE,
        },
    },

    IIO_CHAN_SOFT_TIMESTAMP(3),
};

/*
 * Require all three acceleration channels together.
 * Timestamp can independently be enabled or disabled.
 */
static const unsigned long lis3dsh_scan_masks[] = {
    BIT(0) | BIT(1) | BIT(2),
    0,
};

/*
 * Trigger handler:
 * Runs in threaded context after the trigger fires.
 */
static irqreturn_t lis3dsh_trigger_handler(int irq, void *p)
{
    struct iio_poll_func *pf = p;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct lis3dsh_data *data = iio_priv(indio_dev);

    struct lis3dsh_scan scan = { };
    u8 raw[6];
    int ret;

    /* Read X, Y and Z together */
    mutex_lock(&data->lock);

    ret = lis3dsh_read_block(data->spi,
                             LIS3DSH_OUT_X_L,
                             raw,
                             sizeof(raw));

    mutex_unlock(&data->lock);

    if (ret < 0) {
        dev_err_ratelimited(&data->spi->dev,
                            "SPI accelerometer read failed: %d\n",
                            ret);
        goto done;
    }

    /* Sensor output is little-endian */
    memcpy(&scan.x, raw, sizeof(raw));

    /* Use the timestamp recorded by the poll function */
    scan.timestamp = pf->timestamp;

    /* Push one complete scan into the IIO buffer */
    ret = iio_push_to_buffers(indio_dev, &scan);

    if (ret < 0)
        dev_err_ratelimited(&data->spi->dev,
                            "IIO buffer push failed: %d\n",
                            ret);

done:
    iio_trigger_notify_done(indio_dev->trig);

    return IRQ_HANDLED;
}

/* Device Tree matching */
static const struct of_device_id lis3dsh_of_match[] = {
    { .compatible = "demo,lis3dsh" },
    { }
};

MODULE_DEVICE_TABLE(of, lis3dsh_of_match);

/* SPI probe */
static int lis3dsh_probe(struct spi_device *spi)
{
    struct iio_dev *indio_dev;
    struct lis3dsh_data *data;

    u8 whoami;
    int ret;

    dev_info(&spi->dev, "LIS3DSH IIO buffered driver probing\n");

    /* Configure SPI */
    spi->mode = SPI_MODE_3;
    spi->bits_per_word = 8;
    spi->max_speed_hz = 100000;

    ret = spi_setup(spi);
    if (ret < 0)
        return ret;

    /* Allocate IIO device and private memory */
    indio_dev = devm_iio_device_alloc(&spi->dev,
                                      sizeof(*data));
    if (!indio_dev)
        return -ENOMEM;

    data = iio_priv(indio_dev);

    data->spi = spi;
    mutex_init(&data->lock);

    /* Verify sensor identity */

    for(int i=0; i<=2; i++){
    ret = lis3dsh_read_reg(spi, LIS3DSH_WHO_AM_I, &whoami);
    if (ret < 0)
        return ret;
    }

    dev_info(&spi->dev, "WHO_AM_I = 0x%02X\n", whoami);

    if (whoami != LIS3DSH_DEVICE_ID)
        return -ENODEV;

    /* Configure full scale: +/-2g */
    ret = lis3dsh_write_reg(spi, LIS3DSH_CTRL_REG5, 0x00);
    if (ret < 0)
        return ret;

    /* Enable address increment for multi-byte SPI access */
    ret = lis3dsh_write_reg(spi, LIS3DSH_CTRL_REG6,
                            LIS3DSH_ADD_INC);
    if (ret < 0)
        return ret;

    /* 50 Hz, BDU enabled, X/Y/Z enabled */
    ret = lis3dsh_write_reg(spi, LIS3DSH_CTRL_REG4, 0x5F);
    if (ret < 0)
        return ret;

    msleep(30);

    /* Configure IIO device */
    indio_dev->name = "lis3dsh";
    indio_dev->info = &lis3dsh_info;
    indio_dev->modes = INDIO_DIRECT_MODE;

    indio_dev->channels = lis3dsh_channels;
    indio_dev->num_channels = ARRAY_SIZE(lis3dsh_channels);

    indio_dev->available_scan_masks = lis3dsh_scan_masks;

    /*
     * Configure triggered buffer.
     * iio_pollfunc_store_time records trigger timestamp.
     */
    ret = devm_iio_triggered_buffer_setup(
                &spi->dev,
                indio_dev,
                iio_pollfunc_store_time,
                lis3dsh_trigger_handler,
                NULL);

    if (ret < 0) {
        dev_err(&spi->dev, "Failed to setup IIO buffer\n");
        return ret;
    }

    /* Register with IIO core */
    ret = devm_iio_device_register(&spi->dev, indio_dev);
    if (ret < 0)
        return ret;

    dev_info(&spi->dev,
             "LIS3DSH registered with IIO buffered acquisition\n");

    return 0;
}

/* SPI driver */
static struct spi_driver lis3dsh_driver = {
    .driver = {
        .name = "lis3dsh_driver",
        .of_match_table = lis3dsh_of_match,
    },
    .probe = lis3dsh_probe,
};

module_spi_driver(lis3dsh_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("LIS3DSH SPI IIO buffered accelerometer driver");



