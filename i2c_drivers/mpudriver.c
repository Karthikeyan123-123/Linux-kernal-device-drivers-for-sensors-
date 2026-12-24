#include <linux/of.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/device.h>
#include <linux/errno.h>

/* MPU6500 register addresses */
#define MPU6500_WHO_AM_I       0x75
#define MPU6500_PWR_MGMT_1     0x6B
#define MPU6500_ACCEL_XOUT_H   0x3B

/* Expected identity value */
#define MPU6500_ID             0x70

struct mpu6500_data {
    struct i2c_client *client;
};

/*
 * Read consecutive registers using a combined I2C transaction.
 *
 * First message: write register address.
 * Second message: read the requested bytes.
 */
static int mpu6500_read_regs(struct i2c_client *client,
                             u8 reg, u8 *buffer, u16 length)
{
    struct i2c_msg msgs[2];
    int ret;

    msgs[0].addr  = client->addr;
    msgs[0].flags = 0;
    msgs[0].len   = 1;
    msgs[0].buf   = &reg;

    msgs[1].addr  = client->addr;
    msgs[1].flags = I2C_M_RD;
    msgs[1].len   = length;
    msgs[1].buf   = buffer;

    ret = i2c_transfer(client->adapter, msgs, 2);

    if (ret < 0)
        return ret;

    if (ret != 2)
        return -EIO;

    return 0;
}

/* Write one register */
static int mpu6500_write_reg(struct i2c_client *client,
                             u8 reg, u8 value)
{
    u8 buffer[2];
    struct i2c_msg msg;
    int ret;

    buffer[0] = reg;
    buffer[1] = value;

    msg.addr  = client->addr;
    msg.flags = 0;
    msg.len   = 2;
    msg.buf   = buffer;

    ret = i2c_transfer(client->adapter, &msg, 1);

    if (ret < 0)
        return ret;

    if (ret != 1)
        return -EIO;

    return 0;
}

/* Read WHO_AM_I */
static ssize_t whoami_show(struct device *dev,
                           struct device_attribute *attr,
                           char *buf)
{
    struct mpu6500_data *data = dev_get_drvdata(dev);
    u8 id;
    int ret;

    ret = mpu6500_read_regs(data->client,
                            MPU6500_WHO_AM_I, &id, 1);

    if (ret)
        return ret;

    return sysfs_emit(buf, "0x%02X\n", id);
}

/* Read raw accelerometer X, Y and Z values */
static ssize_t accel_show(struct device *dev,
                          struct device_attribute *attr,
                          char *buf)
{
    struct mpu6500_data *data = dev_get_drvdata(dev);
    u8 raw[6];
    s16 accel_x, accel_y, accel_z;
    int ret;

    ret = mpu6500_read_regs(data->client,
                            MPU6500_ACCEL_XOUT_H,
                            raw, sizeof(raw));

    if (ret)
        return ret;

    /* MPU6500 sends high byte first */
    accel_x = (s16)((raw[0] << 8) | raw[1]);
    accel_y = (s16)((raw[2] << 8) | raw[3]);
    accel_z = (s16)((raw[4] << 8) | raw[5]);

    return sysfs_emit(buf,
                      "X=%d Y=%d Z=%d\n",
                      accel_x, accel_y, accel_z);
}

static DEVICE_ATTR_RO(whoami);
static DEVICE_ATTR_RO(accel);

/* Attributes exposed under the device's sysfs directory */
static struct attribute *mpu6500_attrs[] = {
    &dev_attr_whoami.attr,
    &dev_attr_accel.attr,
    NULL,
};

static const struct attribute_group mpu6500_attr_group = {
    .attrs = mpu6500_attrs,
};

/*
 * Called when the I2C core matches this driver
 * with an I2C device.
 */
static int mpu6500_probe(struct i2c_client *client)
{
    struct mpu6500_data *data;
    u8 id;
    int ret;

    dev_info(&client->dev, "MPU6500 probe started\n");

    /* Check whether adapter supports normal I2C transfers */
    if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C)) {
        dev_err(&client->dev, "Adapter does not support I2C transfers\n");
        return -EOPNOTSUPP;
    }

    /* Allocate driver-private data */
    data = devm_kzalloc(&client->dev, sizeof(*data), GFP_KERNEL);
    if (!data)
        return -ENOMEM;

    data->client = client;

    /* Associate private data with this I2C client */
    i2c_set_clientdata(client, data);

    /* Read sensor identity */
    ret = mpu6500_read_regs(client, MPU6500_WHO_AM_I, &id, 1);
    if (ret) {
        dev_err(&client->dev, "WHO_AM_I read failed: %d\n", ret);
        return ret;
    }

    dev_info(&client->dev, "WHO_AM_I = 0x%02X\n", id);

    if (id != MPU6500_ID) {
        dev_err(&client->dev, "Unexpected sensor ID\n");
        return -ENODEV;
    }

    /* Wake up the MPU6500: clear SLEEP bit */
    ret = mpu6500_write_reg(client, MPU6500_PWR_MGMT_1, 0x00);
    if (ret) {
        dev_err(&client->dev, "Failed to wake MPU6500: %d\n", ret);
        return ret;
    }

    /* Create sysfs attributes */
    ret = devm_device_add_group(&client->dev,
                                &mpu6500_attr_group);
    if (ret) {
        dev_err(&client->dev, "Failed to create sysfs files\n");
        return ret;
    }

    dev_info(&client->dev, "MPU6500 detected and initialized!\n");

    return 0;
}

/* Called when the driver is detached from the device */
static void mpu6500_remove(struct i2c_client *client)
{
    dev_info(&client->dev, "MPU6500 driver removed\n");
}

/* I2C device names this driver can match */

/* I2C device names this driver can match */

static const struct i2c_device_id mpu6500_id[] = {
    { "mpu6500_demo", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, mpu6500_id);
static const struct of_device_id mpu6500_of_match[] = {
    {
        .compatible = "sense,mpu600"
    },
    { }
};

MODULE_DEVICE_TABLE(of, mpu6500_of_match);

/* I2C client driver definition */
static struct i2c_driver mpu6500_driver = {
    .driver = {
        .name = "mpu600_demo",
        .of_match_table = mpu6500_of_match,
    },

    .probe = mpu6500_probe,
    .remove = mpu6500_remove,
    .id_table = mpu6500_id,
};

module_i2c_driver(mpu6500_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("MPU6500 I2C client driver for Raspberry Pi 5");

