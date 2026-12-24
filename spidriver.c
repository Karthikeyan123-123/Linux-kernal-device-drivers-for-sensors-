#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spi/spi.h>
#include <linux/of.h>

/* Called when a matching SPI device is found */
static int lis3dsh_probe(struct spi_device *spi)
{
    dev_info(&spi->dev, "LIS3DSH probe function called\n");

    dev_info(&spi->dev, "SPI bus number: %d\n",
             spi->controller->bus_num);

    dev_info(&spi->dev, "Chip select: %u\n",
             spi_get_chipselect(spi, 0));

    return 0;
}
static const struct spi_device_id spi_id[] = {
    { "lis3dsh", 0 },
    { }
};
/* Called when the device is detached */
static void lis3dsh_remove(struct spi_device *spi)
{
    dev_info(&spi->dev, "LIS3DSH device removed\n");
}

/* Device Tree matching table */
static const struct of_device_id lis3dsh_of_match[] = {
    {
        .compatible = "demo,lis3dsh"
    },
    { }
};

MODULE_DEVICE_TABLE(of, lis3dsh_of_match);

/* SPI client driver structure */
static struct spi_driver lis3dsh_driver = {
    .driver = {
        .name = "lis3dsh_driver",
        .of_match_table = lis3dsh_of_match,
    },

    .probe = lis3dsh_probe,
    .remove = lis3dsh_remove,
     .id_table = spi_id,
};

/* Called when the kernel module is loaded */
static int __init lis3dsh_init(void)
{
    pr_info("LIS3DSH driver: registering SPI driver\n");

    return spi_register_driver(&lis3dsh_driver);
}

/* Called when the kernel module is unloaded */
static void __exit lis3dsh_exit(void)
{
    pr_info("LIS3DSH driver: unregistering SPI driver\n");

    spi_unregister_driver(&lis3dsh_driver);
}

module_init(lis3dsh_init);
module_exit(lis3dsh_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("LIS3DSH SPI client driver demonstration");
