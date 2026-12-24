
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/bitops.h>
#include <linux/byteorder/generic.h>

#include <linux/iio/iio.h>
#include <linux/iio/buffer.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/iio/trigger_consumer.h>

/* MPU6500 registers */
#define MPU6500_WHO_AM_I          0x75
#define MPU6500_PWR_MGMT_1        0x6B
#define MPU6500_SMPLRT_DIV        0x19
#define MPU6500_CONFIG            0x1A
#define MPU6500_ACCEL_CONFIG      0x1C
#define MPU6500_ACCEL_CONFIG2     0x1D

#define MPU6500_ACCEL_XOUT_H      0x3B
#define MPU6500_ACCEL_YOUT_H      0x3D
#define MPU6500_ACCEL_ZOUT_H      0x3F

#define MPU6500_DEVICE_ID         0x70

/* MPU6500 configured sensitivity: +/-2g */
#define MPU6500_SCALE_NANO        598550

/* Private driver data */
struct mpu6500_data {
    struct i2c_client *client;
    struct mutex lock;
};

/*
 * Buffered scan layout:
 *
 * X:         16 bits
 * Y:         16 bits
 * Z:         16 bits
 * Padding:   16 bits
 * Timestamp: 64 bits
 *
 * Total: 16 bytes when timestamp is enabled.
 */
struct mpu6500_scan {
    __le16 x;
    __le16 y;
    __le16 z;
    s64 timestamp __aligned(8);
};

/*
 * Read consecutive registers using a combined I2C transaction.
 *
 * Message 1: write register address.
 * Message 2: read requested bytes.
 */
static int mpu6500_read_regs(struct i2c_client *client,
                             u8 reg,
                             u8 *buffer,
                             u16 length)
{
    struct i2c_msg msgs[2];
    int ret;

    msgs[0].addr = client->addr;
    msgs[0].flags = 0;
    msgs[0].len = 1;
    msgs[0].buf = &reg;

    msgs[1].addr = client->addr;
    msgs[1].flags = I2C_M_RD;
    msgs[1].len = length;
    msgs[1].buf = buffer;

    ret = i2c_transfer(client->adapter, msgs, 2);

    if (ret < 0)
        return ret;

    if (ret != 2)
        return -EIO;

    return 0;
}

/* Write one register */
static int mpu6500_write_reg(struct i2c_client *client,
                             u8 reg,
                             u8 value)
{
    u8 buffer[2] = { reg, value };
    struct i2c_msg msg;
    int ret;

    msg.addr = client->addr;
    msg.flags = 0;
    msg.len = sizeof(buffer);
    msg.buf = buffer;

    ret = i2c_transfer(client->adapter, &msg, 1);

    if (ret < 0)
        return ret;

    if (ret != 1)
        return -EIO;

    return 0;
}

/* Read one signed 16-bit accelerometer axis */
static int mpu6500_read_axis(struct i2c_client *client,
                             u8 reg,
                             s16 *value)
{
    u8 raw[2];
    int ret;

    ret = mpu6500_read_regs(client, reg, raw, sizeof(raw));
    if (ret < 0)
        return ret;

    /* MPU6500 output format is big-endian */
    *value = (s16)(((u16)raw[0] << 8) | raw[1]);

    return 0;
}

/* Read X, Y and Z together in one I2C transaction */
static int mpu6500_read_xyz(struct i2c_client *client,
                            s16 *x,
                            s16 *y,
                            s16 *z)
{
    u8 raw[6];
    int ret;

    ret = mpu6500_read_regs(client,
                            MPU6500_ACCEL_XOUT_H,
                            raw,
                            sizeof(raw));
    if (ret < 0)
        return ret;

    /* Sensor sends high byte first */
    *x = (s16)(((u16)raw[0] << 8) | raw[1]);
    *y = (s16)(((u16)raw[2] << 8) | raw[3]);
    *z = (s16)(((u16)raw[4] << 8) | raw[5]);

    return 0;
}

/* IIO read_raw callback */
static int mpu6500_read_raw(struct iio_dev *indio_dev,
                            const struct iio_chan_spec *chan,
                            int *val,
                            int *val2,
                            long mask)
{
    struct mpu6500_data *data = iio_priv(indio_dev);
    s16 sample;
    int ret;

    switch (mask) {

    case IIO_CHAN_INFO_RAW:

        mutex_lock(&data->lock);

        ret = mpu6500_read_axis(data->client,
                                (u8)chan->address,
                                &sample);

        mutex_unlock(&data->lock);

        if (ret < 0)
            return ret;

        *val = sample;

        return IIO_VAL_INT;

    case IIO_CHAN_INFO_SCALE:

        *val = 0;
        *val2 = MPU6500_SCALE_NANO;

        return IIO_VAL_INT_PLUS_NANO;

    default:
        return -EINVAL;
    }
}

/* IIO operations */
static const struct iio_info mpu6500_iio_info = {
    .read_raw = mpu6500_read_raw,
};

/* X, Y and Z channel definitions */
static const struct iio_chan_spec mpu6500_channels[] = {

    {
        .type = IIO_ACCEL,
        .modified = 1,
        .channel2 = IIO_MOD_X,
        .address = MPU6500_ACCEL_XOUT_H,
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
        .address = MPU6500_ACCEL_YOUT_H,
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
        .address = MPU6500_ACCEL_ZOUT_H,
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

/* X, Y and Z must be selected together */
static const unsigned long mpu6500_scan_masks[] = {
    BIT(0) | BIT(1) | BIT(2),
    0,
};

/*
 * Triggered buffer handler.
 * Called in threaded context when the trigger fires.
 */
static irqreturn_t mpu6500_trigger_handler(int irq, void *p)
{
    struct iio_poll_func *pf = p;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct mpu6500_data *data = iio_priv(indio_dev);

    struct mpu6500_scan scan = { };
    s16 x, y, z;
    int ret;

    /* Read all three axes together */
    mutex_lock(&data->lock);

    ret = mpu6500_read_xyz(data->client, &x, &y, &z);

    mutex_unlock(&data->lock);

    if (ret < 0) {
        dev_err_ratelimited(&data->client->dev,
                            "Failed to read accelerometer: %d\n",
                            ret);
        goto done;
    }

    /*
     * IIO scan format is little-endian.
     * Convert sensor values to little-endian for the buffer.
     */
    scan.x = cpu_to_le16((u16)x);
    scan.y = cpu_to_le16((u16)y);
    scan.z = cpu_to_le16((u16)z);

    /*
     * Add the trigger timestamp and push one scan.
     * The helper places the timestamp at the IIO-computed offset.
     */
    ret = iio_push_to_buffers_with_ts(indio_dev,
                                      &scan,
                                      sizeof(scan),
                                      pf->timestamp);

    if (ret < 0)
        dev_err_ratelimited(&data->client->dev,
                            "Failed to push IIO scan: %d\n",
                            ret);

done:
    iio_trigger_notify_done(indio_dev->trig);

    return IRQ_HANDLED;
}

/* Device Tree matching */
static const struct of_device_id mpu6500_of_match[] = {
    { .compatible = "sense,mpu600" },
    { }
};

MODULE_DEVICE_TABLE(of, mpu6500_of_match);

/* I2C ID table */
static const struct i2c_device_id mpu6500_id[] = {
    { "mpu6500_demo", 0 },
    { }
};

MODULE_DEVICE_TABLE(i2c, mpu6500_id);

/* Configure MPU6500 */
static int mpu6500_hw_init(struct i2c_client *client)
{
    int ret;

    /* Wake sensor and select clock source */
    ret = mpu6500_write_reg(client, MPU6500_PWR_MGMT_1, 0x01);
    if (ret < 0)
        return ret;

    msleep(100);

    /* Gyroscope DLPF enabled, configuration 3 */
    ret = mpu6500_write_reg(client, MPU6500_CONFIG, 0x03);
    if (ret < 0)
        return ret;

    /* 1000 Hz / (1 + 19) = 50 Hz */
    ret = mpu6500_write_reg(client, MPU6500_SMPLRT_DIV, 19);
    if (ret < 0)
        return ret;

    /* Accelerometer full-scale: +/-2g */
    ret = mpu6500_write_reg(client, MPU6500_ACCEL_CONFIG, 0x00);
    if (ret < 0)
        return ret;

    /* Accelerometer DLPF configuration 3 */
    ret = mpu6500_write_reg(client, MPU6500_ACCEL_CONFIG2, 0x03);
    if (ret < 0)
        return ret;

    msleep(30);

    return 0;
}

/* I2C probe */
static int mpu6500_probe(struct i2c_client *client)
{
    struct iio_dev *indio_dev;
    struct mpu6500_data *data;
    u8 id;
    int ret;

    dev_info(&client->dev, "MPU6500 IIO probe started\n");

    if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C)) {
        dev_err(&client->dev, "Full I2C transfers not supported\n");
        return -EOPNOTSUPP;
    }

    /* Allocate IIO device and private data */
    indio_dev = devm_iio_device_alloc(&client->dev, sizeof(*data));
    if (!indio_dev)
        return -ENOMEM;

    data = iio_priv(indio_dev);
    data->client = client;
    mutex_init(&data->lock);

    i2c_set_clientdata(client, indio_dev);

    /* Verify WHO_AM_I */
    ret = mpu6500_read_regs(client, MPU6500_WHO_AM_I, &id, 1);
    if (ret < 0) {
        dev_err(&client->dev, "WHO_AM_I read failed: %d\n", ret);
        return ret;
    }

    dev_info(&client->dev, "WHO_AM_I = 0x%02X\n", id);

    if (id != MPU6500_DEVICE_ID) {
        dev_err(&client->dev, "Unexpected MPU6500 ID\n");
        return -ENODEV;
    }

    /* Configure sensor */
    ret = mpu6500_hw_init(client);
    if (ret < 0) {
        dev_err(&client->dev, "Sensor initialization failed: %d\n",
                ret);
        return ret;
    }

    /* Configure IIO device */
    indio_dev->name = "mpu6500";
    indio_dev->info = &mpu6500_iio_info;
    indio_dev->modes = INDIO_DIRECT_MODE;

    indio_dev->channels = mpu6500_channels;
    indio_dev->num_channels = ARRAY_SIZE(mpu6500_channels);
    indio_dev->available_scan_masks = mpu6500_scan_masks;

    /* Setup triggered buffer */
    ret = devm_iio_triggered_buffer_setup(
                &client->dev,
                indio_dev,
                iio_pollfunc_store_time,
                mpu6500_trigger_handler,
                NULL);

    if (ret < 0) {
        dev_err(&client->dev, "IIO buffer setup failed: %d\n", ret);
        return ret;
    }

    /* Register with IIO core */
    ret = devm_iio_device_register(&client->dev, indio_dev);
    if (ret < 0) {
        dev_err(&client->dev, "IIO registration failed: %d\n", ret);
        return ret;
    }

    dev_info(&client->dev,
             "MPU6500 registered with IIO successfully\n");

    return 0;
}

/* I2C driver */
static struct i2c_driver mpu6500_driver = {
    .driver = {
        .name = "mpu600_demo",
        .of_match_table = mpu6500_of_match,
    },

    .probe = mpu6500_probe,
    .id_table = mpu6500_id,
};

module_i2c_driver(mpu6500_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("MPU6500 I2C IIO accelerometer driver with buffer");
