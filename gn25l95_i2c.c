/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * GN25L95 I2C Backend Implementation
 *
 * Provides the I2C communication layer for the GN25L95 driver.
 * This file contains stub implementations that should be replaced
 * with actual platform-specific I2C adapter code.
 *
 * In a production environment, this should be replaced with:
 * - Linux I2C subsystem API calls (i2c_transfer, i2c_smbus_*)
 * - Platform-specific I2C controller driver
 * - GPIO bit-banging implementation
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include "gn25l95_compat.h"

#define I2C_RETRY_COUNT     3
#define I2C_RETRY_DELAY_MS  5

static struct i2c_adapter *gn25l95_i2c_adapter;
static DEFINE_MUTEX(gn25l95_i2c_mutex);

/*
 * External I2C adapter setter
 * Call this from board init code to set the I2C adapter
 */
void gn25l95_set_i2c_adapter(struct i2c_adapter *adapter)
{
	gn25l95_i2c_adapter = adapter;
}
EXPORT_SYMBOL_GPL(gn25l95_set_i2c_adapter);

/*
 * Core I2C read function - reads single byte
 * slave_addr: 7-bit I2C slave address
 * reg_addr: register address to read from
 * data: pointer to store the read byte
 */
int bob_i2c_readb(unsigned char slave_addr, unsigned char reg_addr, unsigned char *data)
{
	int ret;
	int retries;
	struct i2c_msg msgs[2];
	unsigned char reg_buf[2];

	if (!gn25l95_i2c_adapter) {
		pr_err("gn25l95: I2C adapter not set\n");
		return -ENODEV;
	}

	mutex_lock(&gn25l95_i2c_mutex);

	for (retries = 0; retries < I2C_RETRY_COUNT; retries++) {
		/* Write register address */
		msgs[0].addr = slave_addr;
		msgs[0].flags = 0;
		msgs[0].len = 1;
		msgs[0].buf = &reg_addr;

		/* Read data */
		msgs[1].addr = slave_addr;
		msgs[1].flags = I2C_M_RD;
		msgs[1].len = 1;
		msgs[1].buf = data;

		ret = i2c_transfer(gn25l95_i2c_adapter, msgs, 2);
		if (ret == 2) {
			mutex_unlock(&gn25l95_i2c_mutex);
			return 0;
		}

		if (retries < I2C_RETRY_COUNT - 1)
			msleep(I2C_RETRY_DELAY_MS);
	}

	mutex_unlock(&gn25l95_i2c_mutex);
	pr_err("gn25l95: i2c_readb failed (addr=0x%02x, reg=0x%02x)\n",
	       slave_addr, reg_addr);
	return -EIO;
}
EXPORT_SYMBOL_GPL(bob_i2c_readb);

/*
 * I2C block read function - reads multiple bytes
 */
int bob_i2c_readbytes(unsigned char slave_addr, unsigned char reg_addr,
		       unsigned char *buf, unsigned int len)
{
	int ret;
	int retries;
	struct i2c_msg msgs[2];

	if (!gn25l95_i2c_adapter) {
		pr_err("gn25l95: I2C adapter not set\n");
		return -ENODEV;
	}

	if (len == 0 || len > 256)
		return -EINVAL;

	mutex_lock(&gn25l95_i2c_mutex);

	for (retries = 0; retries < I2C_RETRY_COUNT; retries++) {
		/* Write register address */
		msgs[0].addr = slave_addr;
		msgs[0].flags = 0;
		msgs[0].len = 1;
		msgs[0].buf = &reg_addr;

		/* Read data block */
		msgs[1].addr = slave_addr;
		msgs[1].flags = I2C_M_RD;
		msgs[1].len = len;
		msgs[1].buf = buf;

		ret = i2c_transfer(gn25l95_i2c_adapter, msgs, 2);
		if (ret == 2) {
			mutex_unlock(&gn25l95_i2c_mutex);
			return 0;
		}

		if (retries < I2C_RETRY_COUNT - 1)
			msleep(I2C_RETRY_DELAY_MS);
	}

	mutex_unlock(&gn25l95_i2c_mutex);
	pr_err("gn25l95: i2c_readbytes failed (addr=0x%02x, reg=0x%02x, len=%u)\n",
	       slave_addr, reg_addr, len);
	return -EIO;
}
EXPORT_SYMBOL_GPL(bob_i2c_readbytes);

/*
 * Core I2C write function - writes single byte
 */
int bob_i2c_writeb(unsigned char slave_addr, unsigned char reg_addr, unsigned char data)
{
	int ret;
	int retries;
	struct i2c_msg msg;
	unsigned char buf[2];

	if (!gn25l95_i2c_adapter) {
		pr_err("gn25l95: I2C adapter not set\n");
		return -ENODEV;
	}

	mutex_lock(&gn25l95_i2c_mutex);

	buf[0] = reg_addr;
	buf[1] = data;

	for (retries = 0; retries < I2C_RETRY_COUNT; retries++) {
		msg.addr = slave_addr;
		msg.flags = 0;
		msg.len = 2;
		msg.buf = buf;

		ret = i2c_transfer(gn25l95_i2c_adapter, &msg, 1);
		if (ret == 1) {
			mutex_unlock(&gn25l95_i2c_mutex);
			return 0;
		}

		if (retries < I2C_RETRY_COUNT - 1)
			msleep(I2C_RETRY_DELAY_MS);
	}

	mutex_unlock(&gn25l95_i2c_mutex);
	pr_err("gn25l95: i2c_writeb failed (addr=0x%02x, reg=0x%02x, data=0x%02x)\n",
	       slave_addr, reg_addr, data);
	return -EIO;
}
EXPORT_SYMBOL_GPL(bob_i2c_writeb);

/*
 * I2C block write function - writes multiple bytes
 */
int bob_i2c_writebytes(unsigned char slave_addr, unsigned char reg_addr,
			const unsigned char *buf, unsigned int len)
{
	int ret;
	int retries;
	struct i2c_msg msg;
	unsigned char *tx_buf;

	if (!gn25l95_i2c_adapter) {
		pr_err("gn25l95: I2C adapter not set\n");
		return -ENODEV;
	}

	if (len == 0 || len > 256)
		return -EINVAL;

	tx_buf = kmalloc(len + 1, GFP_KERNEL);
	if (!tx_buf)
		return -ENOMEM;

	tx_buf[0] = reg_addr;
	memcpy(&tx_buf[1], buf, len);

	mutex_lock(&gn25l95_i2c_mutex);

	for (retries = 0; retries < I2C_RETRY_COUNT; retries++) {
		msg.addr = slave_addr;
		msg.flags = 0;
		msg.len = len + 1;
		msg.buf = tx_buf;

		ret = i2c_transfer(gn25l95_i2c_adapter, &msg, 1);
		if (ret == 1) {
			mutex_unlock(&gn25l95_i2c_mutex);
			kfree(tx_buf);
			return 0;
		}

		if (retries < I2C_RETRY_COUNT - 1)
			msleep(I2C_RETRY_DELAY_MS);
	}

	mutex_unlock(&gn25l95_i2c_mutex);
	kfree(tx_buf);
	pr_err("gn25l95: i2c_writebytes failed (addr=0x%02x, reg=0x%02x, len=%u)\n",
	       slave_addr, reg_addr, len);
	return -EIO;
}
EXPORT_SYMBOL_GPL(bob_i2c_writebytes);

/*
 * I2C device probe function
 * Reads a register from the device to verify communication
 */
int bsp_bob_i2c_probe(unsigned char slave_addr, unsigned char reg_addr, unsigned char expected_val)
{
	unsigned char val;
	int ret;

	ret = bob_i2c_readb(slave_addr, reg_addr, &val);
	if (ret < 0) {
		pr_err("gn25l95: probe failed to read from device\n");
		return ret;
	}

	if (val != expected_val) {
		pr_err("gn25l95: probe failed - expected 0x%02x, got 0x%02x\n",
		       expected_val, val);
		return -ENODEV;
	}

	pr_info("gn25l95: device probe successful at addr 0x%02x\n", slave_addr);
	return 0;
}
EXPORT_SYMBOL_GPL(bsp_bob_i2c_probe);

/*
 * PRBS configuration function
 * This is a stub - actual implementation depends on the hardware
 */
int gpondrvCfgCntnusprbs(unsigned char prbs_type)
{
	pr_info("gn25l95: PRBS configuration type=0x%02x\n", prbs_type);
	/*
	 * Actual PRBS configuration would go here.
	 * This typically involves writing to specific registers
	 * on the GN25L95 chip to configure the PRBS pattern generator.
	 */
	return 0;
}
EXPORT_SYMBOL_GPL(gpondrvCfgCntnusprbs);
