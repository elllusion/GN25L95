/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * GN25L95 Laser Driver / CDR Transceiver Module Character Device Driver
 *
 * This driver provides a character device interface for the GN25L95 chip,
 * enabling I2C communication for SFP/SFP+ transceiver module management.
 * It supports reading/writing EEPROM data, PRBS configuration,
 * read-only register protection, and EEPROM write protection control.
 *
 * Compatible with Linux kernel versions 2.6.x through 6.x
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <linux/spinlock.h>
#include <linux/version.h>

#include "gn25l95_compat.h"

#define DRIVER_NAME        "gn25l95"
#define DEVICE_NAME        "bob_dev"
#define GN25L95_MAJOR      111
#define GN25L95_MINORS     256

#define I2C_SLAVE_ADDR_EEPROM0  0xA0
#define I2C_SLAVE_ADDR_EEPROM1  0xA2
#define I2C_SLAVE_ADDR_CTRL     0x51
#define I2C_SLAVE_ADDR_CTRL_SHIFT 0x28

#define CTRL_REG_STATUS    0x7F
#define CTRL_REG_PROTECT   0xC7
#define CTRL_REG_TEST      0x80
#define CTRL_STATUS_READY  0x02
#define CTRL_STATUS_PROTECT 0x03

#define PROBE_SLAVE_ADDR   0x50
#define PROBE_REG_ADDR     0x00
#define PROBE_REG_VAL      0x00

#define PRBS_TYPE_MAX      0xA0

#define IOCTL_MAGIC        0x51
#define IOCTL_READ         _IOWR(IOCTL_MAGIC, 0x10, struct gn25l95_ioctl_data)
#define IOCTL_WRITE        _IOWR(IOCTL_MAGIC, 0x11, struct gn25l95_ioctl_data)
#define IOCTL_READ_SINGLE  _IOWR(IOCTL_MAGIC, 0x12, struct gn25l95_ioctl_data)
#define IOCTL_WRITE_SINGLE _IOWR(IOCTL_MAGIC, 0x13, struct gn25l95_ioctl_data)
#define IOCTL_I2C_MODE     _IOWR(IOCTL_MAGIC, 0x14, struct gn25l95_ioctl_data)
#define IOCTL_PRBS_TYPE    _IOWR(IOCTL_MAGIC, 0x15, struct gn25l95_ioctl_data)
#define IOCTL_PRBS_CFG     _IOW(IOCTL_MAGIC, 0x17, unsigned char)
#define IOCTL_EEPROM_PROTECT_DISABLE _IOWR(IOCTL_MAGIC, 0x18, struct gn25l95_ioctl_data)
#define IOCTL_EEPROM_PROTECT_ENABLE  _IOWR(IOCTL_MAGIC, 0x19, struct gn25l95_ioctl_data)

#define MAX_RW_SIZE        256
#define MAX_BLOCK_SIZE     32
#define UDELAY_COUNT       10
#define UDELAY_VALUE       10000
#define EEPROM_PROTECT_RETRY_MAX  5

struct gn25l95_ioctl_data {
	unsigned char slave_addr;
	unsigned char reg_addr;
	unsigned char data;
	unsigned short length;
	unsigned char buffer[256];
};

struct readonly_reg_entry {
	unsigned char reg;
	unsigned char mask;
};

static const struct readonly_reg_entry readonly_regs_eeprom0[] = {
	{ 0x00, 0x00 },
};

static const struct readonly_reg_entry readonly_regs_eeprom1[] = {
	{ 0x00, 0x00 },
};

typedef int (*i2c_read_byte_fn)(unsigned char slave_addr, unsigned char reg_addr, unsigned char *data);
typedef int (*i2c_write_byte_fn)(unsigned char slave_addr, unsigned char reg_addr, unsigned char data);

static i2c_read_byte_fn bosa_i2c_readb;
static i2c_write_byte_fn bosa_i2c_writeb;

extern int bob_i2c_readb(unsigned char slave_addr, unsigned char reg_addr, unsigned char *data);
extern int bob_i2c_readbytes(unsigned char slave_addr, unsigned char reg_addr, unsigned char *buf, unsigned int len);
extern int bob_i2c_writeb(unsigned char slave_addr, unsigned char reg_addr, unsigned char data);
extern int bob_i2c_writebytes(unsigned char slave_addr, unsigned char reg_addr, const unsigned char *buf, unsigned int len);
extern int bsp_bob_i2c_probe(unsigned char slave_addr, unsigned char reg_addr, unsigned char expected_val);
extern int gpondrvCfgCntnusprbs(unsigned char prbs_type);

static unsigned char I2c_mod;
static int g_bob_inuse_count;
static unsigned char last_prbs_type;
static unsigned char eeprom_protect;
static DEFINE_MUTEX(gn25l95_mutex);

static int default_bosa_i2c_readbyte(unsigned char slave_addr, unsigned char reg_addr, unsigned char *data)
{
	return -1;
}

static int default_bosa_i2c_writebyte(unsigned char slave_addr, unsigned char reg_addr, unsigned char data)
{
	return -1;
}

static int validate_slave_addr(unsigned int slave_addr)
{
	return (slave_addr == I2C_SLAVE_ADDR_EEPROM0 || slave_addr == I2C_SLAVE_ADDR_EEPROM1) ? 0 : -1;
}

static int validate_reg_range(unsigned int reg_addr, unsigned int length)
{
	if (length == 0 || (reg_addr + length) > MAX_RW_SIZE)
		return -1;
	return 0;
}

static int bob_i2c_reads_GN25L95(unsigned int slave_addr, unsigned int reg_addr,
				  unsigned char *buf, unsigned int length)
{
	int ret;
	unsigned int chunk_size;
	unsigned int offset = 0;
	unsigned int remaining = length;

	ret = validate_slave_addr(slave_addr);
	if (ret < 0) {
		printk(KERN_WARNING "gn25l95: read slave_addr out of range!\n");
		return -1;
	}

	ret = validate_reg_range(reg_addr, length);
	if (ret < 0) {
		printk(KERN_WARNING "gn25l95: read reg_addr out of range!\n");
		return -1;
	}

	while (remaining > 0) {
		chunk_size = (remaining > MAX_BLOCK_SIZE) ? MAX_BLOCK_SIZE : remaining;

		if (I2c_mod == 1) {
			ret = bob_i2c_readbytes((unsigned char)(slave_addr >> 1),
						(unsigned char)(reg_addr + offset),
						&buf[offset], chunk_size);
			if (ret < 0)
				return ret;
		}

		remaining -= chunk_size;
		offset += chunk_size;
	}

	return 0;
}

static void apply_readonly_mask(unsigned char *data, unsigned char reg_addr,
				 const struct readonly_reg_entry *regs, size_t count)
{
	size_t i;
	for (i = 0; i < count; i++) {
		if (regs[i].reg == reg_addr)
			*data &= regs[i].mask;
	}
}

static long bob_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct gn25l95_ioctl_data ioctl_data;
	unsigned char read_val[5];
	unsigned char write_buf[MAX_RW_SIZE];
	unsigned char read_buf[MAX_RW_SIZE];
	int ret = 0;
	unsigned int i;

	memset(&ioctl_data, 0, sizeof(ioctl_data));
	memset(read_val, 0, sizeof(read_val));
	memset(read_buf, 0, sizeof(read_buf));
	memset(write_buf, 0, sizeof(write_buf));

	if (copy_from_user(&ioctl_data, (void __user *)arg, sizeof(ioctl_data))) {
		printk(KERN_ERR "gn25l95: Copy data from user failure!\n");
		return -EFAULT;
	}

	switch (cmd) {
	case IOCTL_READ:
		bob_i2c_reads_GN25L95(ioctl_data.slave_addr,
				      ioctl_data.reg_addr,
				      read_buf,
				      ioctl_data.length);
		memcpy(ioctl_data.buffer, read_buf, ioctl_data.length);
		break;

	case IOCTL_PRBS_CFG:
		if (ioctl_data.slave_addr <= PRBS_TYPE_MAX) {
			gpondrvCfgCntnusprbs(ioctl_data.slave_addr);
			last_prbs_type = ioctl_data.slave_addr;
		}
		break;

	case IOCTL_READ_SINGLE:
		if (I2c_mod == 1)
			bob_i2c_readb((unsigned char)(ioctl_data.slave_addr >> 1),
				      ioctl_data.reg_addr, read_val);
		ioctl_data.data = read_val[0];
		break;

	case IOCTL_WRITE_SINGLE: {
		unsigned char verify_data;

		if (I2c_mod == 1)
			bob_i2c_writeb((unsigned char)(ioctl_data.slave_addr >> 1),
				       ioctl_data.reg_addr, ioctl_data.data);

		for (i = 0; i < UDELAY_COUNT; i++)
			udelay(UDELAY_VALUE);

		if (I2c_mod == 1)
			bob_i2c_readb((unsigned char)(ioctl_data.slave_addr >> 1),
				      ioctl_data.reg_addr, read_val);

		if (ioctl_data.slave_addr == I2C_SLAVE_ADDR_EEPROM1) {
			unsigned char readback = read_val[0];
			apply_readonly_mask(&readback, ioctl_data.reg_addr,
					    readonly_regs_eeprom1,
					    ARRAY_SIZE(readonly_regs_eeprom1));
			verify_data = readback & ioctl_data.data;
			ioctl_data.data = readback;

			if (eeprom_protect == CTRL_STATUS_READY) {
				unsigned char status;
				bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT,
					      CTRL_REG_STATUS, &status);
				if (status == CTRL_STATUS_READY) {
					unsigned char val = verify_data;
					apply_readonly_mask(&val, ioctl_data.reg_addr,
							    readonly_regs_eeprom1,
							    ARRAY_SIZE(readonly_regs_eeprom1));
					ioctl_data.data = val;
				}
			}
		}

		if (ioctl_data.data != read_val[0])
			ret = -1;
		break;
	}

	case IOCTL_I2C_MODE:
		if (ioctl_data.slave_addr == 1) {
			I2c_mod = 1;
			ret = 0;
		} else if (ioctl_data.slave_addr == 0) {
			I2c_mod = 0;
			ret = 0;
		} else {
			ret = 1;
		}
		ioctl_data.data = I2c_mod;
		break;

	case IOCTL_PRBS_TYPE:
		ioctl_data.data = last_prbs_type;
		break;

	case IOCTL_WRITE: {
		unsigned int offset = 0;
		unsigned int remaining = ioctl_data.length;
		unsigned int chunk_size;

		if (validate_slave_addr(ioctl_data.slave_addr) < 0) {
			printk(KERN_WARNING "gn25l95: write slave_addr out of range!\n");
			return -EINVAL;
		}

		if (validate_reg_range(ioctl_data.reg_addr, ioctl_data.length) < 0) {
			printk(KERN_WARNING "gn25l95: write reg_addr out of range!\n");
			return -EINVAL;
		}

		memcpy(write_buf, ioctl_data.buffer, ioctl_data.length);

		while (remaining > 0) {
			if ((ioctl_data.reg_addr + offset) & 0x07) {
				unsigned int aligned_start = (ioctl_data.reg_addr + offset) & 0xF8;
				if ((offset + remaining) >= (aligned_start + 8 - (ioctl_data.reg_addr + offset & 0x07)))
					chunk_size = 8 - (ioctl_data.reg_addr + offset - aligned_start);
				else
					chunk_size = remaining;
			} else if (remaining > 8) {
				chunk_size = 8;
			} else {
				chunk_size = remaining;
			}

			if (I2c_mod == 1)
				bob_i2c_writebytes(ioctl_data.slave_addr >> 1,
						   ioctl_data.reg_addr + offset,
						   &write_buf[offset], chunk_size);

			for (i = 0; i < UDELAY_COUNT; i++)
				udelay(UDELAY_VALUE);

			remaining -= chunk_size;
			offset += chunk_size;
		}

		memcpy(read_buf, write_buf, ioctl_data.length);

		if (ioctl_data.slave_addr == I2C_SLAVE_ADDR_EEPROM1) {
			for (i = 0; i < ioctl_data.length; i++) {
				unsigned char reg = ioctl_data.reg_addr + i;
				unsigned char read_byte;

				bob_i2c_readb(ioctl_data.slave_addr >> 1, reg, &read_byte);

				if (eeprom_protect == CTRL_STATUS_READY) {
					unsigned char status;
					bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT,
						      CTRL_REG_STATUS, &status);
					if (status == CTRL_STATUS_READY) {
						unsigned char masked;
						apply_readonly_mask(&masked, reg,
								    readonly_regs_eeprom1,
								    ARRAY_SIZE(readonly_regs_eeprom1));
						read_buf[i] = masked;
					}
				}

				if (reg == 123 && ioctl_data.slave_addr == I2C_SLAVE_ADDR_EEPROM1 &&
				    ioctl_data.length == 5) {
					static const unsigned char magic_bytes[5] = {0x00, 0x00, 0x00, 0x00, 0x00};
					if (memcmp(read_buf, magic_bytes, 5) == 0) {
						for (i = 0; i < 200; i++)
							udelay(UDELAY_VALUE);
					} else {
						for (i = 0; i < UDELAY_COUNT; i++)
							udelay(UDELAY_VALUE);
					}
				}
			}

			bob_i2c_reads_GN25L95(ioctl_data.slave_addr,
					      ioctl_data.reg_addr,
					      read_buf,
					      ioctl_data.length);

			for (i = 0; i < ioctl_data.length; i++) {
				if (ioctl_data.slave_addr == I2C_SLAVE_ADDR_EEPROM1) {
					unsigned char reg = ioctl_data.reg_addr + i;
					apply_readonly_mask(&read_buf[i], reg,
							    readonly_regs_eeprom1,
							    ARRAY_SIZE(readonly_regs_eeprom1));
				}
			}

			if (memcmp(ioctl_data.buffer, read_buf, ioctl_data.length) != 0)
				ret = -1;
		}
		break;
	}

	case IOCTL_EEPROM_PROTECT_DISABLE: {
		unsigned int retry;

		if (I2c_mod == 1)
			bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, CTRL_STATUS_READY);

		for (i = 0; i < UDELAY_COUNT; i++)
			udelay(UDELAY_VALUE);

		if (I2c_mod == 1)
			bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, read_val);

		if (read_val[0] != CTRL_STATUS_READY) {
			break;
		}

		if (I2c_mod == 1)
			bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_PROTECT, 0x00);

		for (i = 0; i < UDELAY_COUNT; i++)
			udelay(UDELAY_VALUE);

		if (I2c_mod == 1)
			bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_PROTECT, read_val);

		if (read_val[0] != 0) {
			break;
		}

		eeprom_protect = 1;
		break;
	}

	case IOCTL_EEPROM_PROTECT_ENABLE: {
		for (retry = 0; retry < EEPROM_PROTECT_RETRY_MAX; retry++) {
			if (I2c_mod == 1)
				bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, CTRL_STATUS_READY);

			for (i = 0; i < UDELAY_COUNT; i++)
				udelay(UDELAY_VALUE);

			if (I2c_mod == 1)
				bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, read_val);

			if (read_val[0] == CTRL_STATUS_READY)
				break;
		}

		if (retry >= EEPROM_PROTECT_RETRY_MAX) {
			ret = 1;
			printk(KERN_ERR "gn25l95: write GN25L95_A2 0x7F failed!\n");
			break;
		}

		for (retry = 0; retry < EEPROM_PROTECT_RETRY_MAX; retry++) {
			if (I2c_mod == 1)
				bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_PROTECT, CTRL_STATUS_PROTECT);

			for (i = 0; i < UDELAY_COUNT; i++)
				udelay(UDELAY_VALUE);

			if (I2c_mod == 1)
				bob_i2c_readb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_PROTECT, read_val);

			if (read_val[0] == CTRL_STATUS_PROTECT)
				break;
		}

		if (retry >= EEPROM_PROTECT_RETRY_MAX) {
			ret = 1;
			printk(KERN_ERR "gn25l95: write GN25L95_A2 0xC7 failed!\n");
			break;
		}

		eeprom_protect = 0;
		break;
	}

	default:
		return -ENOTTY;
	}

	if (copy_to_user((void __user *)arg, &ioctl_data, sizeof(ioctl_data)))
		return -EFAULT;

	return ret;
}

static int bob_open(struct inode *inode, struct file *filp)
{
	if (g_bob_inuse_count) {
		printk(KERN_WARNING "gn25l95: WARRNING: bob dev already been opened!\n");
		return -EBUSY;
	}

	g_bob_inuse_count = 1;
	return 0;
}

static int bob_release(struct inode *inode, struct file *filp)
{
	if (g_bob_inuse_count) {
		g_bob_inuse_count = 0;
	} else {
		printk(KERN_WARNING "gn25l95: WARRNING: bob dev already been closed!\n");
		return -1;
	}
	return 0;
}

static ssize_t bob_read(struct file *filp, char __user *buf, size_t count, loff_t *f_pos)
{
	return 0;
}

static ssize_t bob_write(struct file *filp, const char __user *buf, size_t count, loff_t *f_pos)
{
	return 0;
}

static const struct file_operations gn25l95_fops = {
	.owner		= THIS_MODULE,
	.open		= bob_open,
	.release	= bob_release,
	.read		= bob_read,
	.write		= bob_write,
	.unlocked_ioctl	= GN25L95_IOCTL_FUNC(bob_ioctl),
	.compat_ioctl	= GN25L95_COMPAT_IOCTL_FUNC(bob_ioctl),
};

static int __init gn25l95_init(void)
{
	int ret;
	unsigned int i;

	ret = GN25L95_REGISTER_CHARDEV(GN25L95_MAJOR, 0, GN25L95_MINORS, DEVICE_NAME, &gn25l95_fops);
	if (ret < 0) {
		printk(KERN_ERR "gn25l95: register bob error\n");
		return ret;
	}

	if (!bosa_i2c_readb)
		bosa_i2c_readb = default_bosa_i2c_readbyte;

	if (!bosa_i2c_writeb)
		bosa_i2c_writeb = default_bosa_i2c_writebyte;

	for (i = 0; i < 10; i++)
		udelay(UDELAY_VALUE);

	ret = bsp_bob_i2c_probe(PROBE_SLAVE_ADDR, PROBE_REG_ADDR, PROBE_REG_VAL);
	if (ret < 0) {
		printk(KERN_ERR "gn25l95: bob_i2c_probe 0xa0 failed!\n");
		GN25L95_UNREGISTER_CHARDEV(GN25L95_MAJOR, 0, GN25L95_MINORS, DEVICE_NAME);
		return -1;
	}

	g_bob_inuse_count = 0;

	if (I2c_mod == 1)
		bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, CTRL_STATUS_READY);

	for (i = 0; i < 10; i++)
		udelay(UDELAY_VALUE);

	if (I2c_mod == 1)
		bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_PROTECT, CTRL_STATUS_PROTECT);

	for (i = 0; i < 10; i++)
		udelay(UDELAY_VALUE);

	if (I2c_mod == 1)
		bob_i2c_writeb(I2C_SLAVE_ADDR_CTRL_SHIFT, CTRL_REG_STATUS, 0x00);

	printk(KERN_INFO "gn25l95: Kmodule GN25L95.ko insmod successfully!\n");
	return 0;
}

static void __exit gn25l95_exit(void)
{
	GN25L95_UNREGISTER_CHARDEV(GN25L95_MAJOR, 0, GN25L95_MINORS, DEVICE_NAME);

	if (bosa_i2c_readb == default_bosa_i2c_readbyte)
		bosa_i2c_readb = NULL;

	if (bosa_i2c_writeb == default_bosa_i2c_writebyte)
		bosa_i2c_writeb = NULL;

	printk(KERN_INFO "gn25l95: Module removed.\n");
}

MODULE_LICENSE("GPL");
MODULE_AUTHOR("GN25L95 Driver");
MODULE_DESCRIPTION("GN25L95 Laser Driver / CDR Transceiver Module Character Device Driver");

module_init(gn25l95_init);
module_exit(gn25l95_exit);
