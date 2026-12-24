
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spi/spi.h>
#include <linux/of.h>
#include <linux/iio/iio.h>
#include <linux/mutex.h>
#include <linux/delay.h>

/* LIS3DSH registers */
#define LIS3DSH_WHO_AM_I       0x8F
#define LIS3DSH_CTRL_REG4      0x20
#define LIS3DSH_CTRL_REG5      0x24

#define LIS3DSH_OUT_X_L        0x28
#define LIS3DSH_OUT_Y_L        0x2A
#define LIS3DSH_OUT_Z_L        0x2C

#define LIS3DSH_DEVICE_ID      0x3F

/* Driver private data */
struct lis3dsh_data {
    struct spi_device *spi;
    struct mutex lock;
};

/* Read one register */
static int lis3dsh_read_reg(struct spi_device *spi,
                            u8 reg, u8 *value)
{
    u8 tx = reg | 0x80;

    return spi_write_then_read(spi, &tx, 1, value, 1);
}

/* Write one register */
static int lis3dsh_write_reg(struct spi_device *spi,
                             u8 reg, u8 value)
{
    u8 tx[2] = { reg, value };

    return spi_write(spi, tx, sizeof(tx));
}

/* Read one axis: two bytes, little-endian */
static int lis3dsh_read_axis(struct spi_device *spi,
                             u8 reg, s16 *value)
{
    u8 low, high;
    int ret;

    ret = lis3dsh_read_reg(spi, reg, &low);
    if (ret < 0)
        return ret;

    ret = lis3dsh_read_reg(spi, reg + 1, &high);
    if (ret < 0)
        return ret;

    *value = (s16)(((u16)high << 8) | low);

    return 0;
}

/* IIO read_raw callback */
static int lis3dsh_read_raw(struct iio_dev *indio_dev,
                            const struct iio_chan_spec *chan,
                            int *val, int *val2, long mask)
{
    struct lis3dsh_data *data = iio_priv(indio_dev);
    s16 sample;
    int ret;

    switch (mask)
    {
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

/* X, Y and Z channel definitions */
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
          
        .scan_index = 2,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_LE,
        },
    },
};

/* SPI probe */
static int lis3dsh_probe(struct spi_device *spi)
{
    struct iio_dev *indio_dev;
    struct lis3dsh_data *data;
    u8 whoami;
    int ret;

    dev_info(&spi->dev, "LIS3DSH IIO driver probing\n");

    /* Configure SPI */
    spi->mode = SPI_MODE_3;
    spi->bits_per_word = 8;
    spi->max_speed_hz = 100000;

    ret = spi_setup(spi);
    if (ret < 0)
        return ret;

    /* Allocate IIO device and private data */
    indio_dev = devm_iio_device_alloc(&spi->dev,
                                      sizeof(*data));
    if (!indio_dev)
        return -ENOMEM;

    data = iio_priv(indio_dev);
    data->spi = spi;
    mutex_init(&data->lock);

    /* Check sensor identity */

    for(int i=0; i<=2; i++){
    ret = lis3dsh_read_reg(spi, LIS3DSH_WHO_AM_I, &whoami);
    if (ret < 0)
        return ret;

    dev_info(&spi->dev, "WHO_AM_I = 0x%02X\n", whoami);
}
    if (whoami != LIS3DSH_DEVICE_ID) {
        dev_err(&spi->dev, "LIS3DSH not detected\n");
        return -ENODEV;
    }

    /* Configure sensor: +/-2g, 50Hz, XYZ enabled, BDU */
    ret = lis3dsh_write_reg(spi, LIS3DSH_CTRL_REG5, 0x00);
    if (ret < 0)
        return ret;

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

    /* Register sensor with IIO core */
    ret = devm_iio_device_register(&spi->dev, indio_dev);
    if (ret < 0)
        return ret;

    dev_info(&spi->dev, "LIS3DSH registered with IIO successfully\n");

    return 0;
}

/* Device Tree matching */
static const struct of_device_id lis3dsh_of_match[] = {
    { .compatible = "demo,lis3dsh" },
    { }
};

MODULE_DEVICE_TABLE(of, lis3dsh_of_match);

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
MODULE_DESCRIPTION("LIS3DSH SPI IIO driver");
