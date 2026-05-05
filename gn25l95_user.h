/* SPDX-License-Identifier: GPL-2.0-only WITH Linux-syscall-note */
/*
 * GN25L95 User-Space API Header
 *
 * This header defines the ioctl interface and data structures
 * for user-space applications to communicate with the GN25L95 driver.
 *
 * Compatible with Linux kernel versions 2.6.x through 6.x
 */

#ifndef __GN25L95_USER_H
#define __GN25L95_USER_H

#include <linux/ioctl.h>
#include <linux/types.h>

#ifdef __KERNEL__
#include <linux/uaccess.h>
#else
#include <sys/ioctl.h>
#endif

#define GN25L95_DEVICE_NAME        "bob_dev"
#define GN25L95_DEVICE_PATH        "/dev/bob_dev"

#define GN25L95_MAJOR              111

#define GN25L95_I2C_SLAVE_EEPROM0  0xA0
#define GN25L95_I2C_SLAVE_EEPROM1  0xA2

#define GN25L95_MAX_DATA_SIZE      256
#define GN25L95_MAGIC              0x51

struct gn25l95_ioctl_data {
	__u8 slave_addr;
	__u8 reg_addr;
	__u8 data;
	__u16 length;
	__u8 buffer[GN25L95_MAX_DATA_SIZE];
};

#define GN25L95_IOCTL_READ            _IOWR(GN25L95_MAGIC, 0x10, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_WRITE           _IOWR(GN25L95_MAGIC, 0x11, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_READ_SINGLE     _IOWR(GN25L95_MAGIC, 0x12, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_WRITE_SINGLE    _IOWR(GN25L95_MAGIC, 0x13, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_I2C_MODE        _IOWR(GN25L95_MAGIC, 0x14, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_PRBS_TYPE       _IOWR(GN25L95_MAGIC, 0x15, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_PRBS_CFG        _IO(GN25L95_MAGIC, 0x17)
#define GN25L95_IOCTL_PROTECT_DISABLE _IOWR(GN25L95_MAGIC, 0x18, struct gn25l95_ioctl_data)
#define GN25L95_IOCTL_PROTECT_ENABLE  _IOWR(GN25L95_MAGIC, 0x19, struct gn25l95_ioctl_data)

/*
 * PRBS pattern types
 */
#define GN25L95_PRBS_TYPE_7    0x07
#define GN25L95_PRBS_TYPE_9    0x09
#define GN25L95_PRBS_TYPE_11   0x0B
#define GN25L95_PRBS_TYPE_15   0x0F
#define GN25L95_PRBS_TYPE_23   0x17
#define GN25L95_PRBS_TYPE_31   0x1F
#define GN25L95_PRBS_TYPE_MAX  0xA0

/*
 * I2C mode flags
 */
#define GN25L95_I2C_MODE_EXTERNAL  1
#define GN25L95_I2C_MODE_INTERNAL  0

#endif /* __GN25L95_USER_H */
