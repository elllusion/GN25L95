/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * GN25L95 Kernel Version Compatibility Header
 *
 * Provides macros and helper functions to ensure the driver compiles
 * and runs correctly across multiple Linux kernel versions (2.6.x - 6.x)
 */

#ifndef __GN25L95_COMPAT_H
#define __GN25L95_COMPAT_H

#include <linux/version.h>
#include <linux/kdev_t.h>
#include <linux/fs.h>

/*
 * Kernel version detection
 * LINUX_VERSION_CODE format: (major << 16) + (minor << 8) + patch
 * KERNEL_VERSION macro: KERNEL_VERSION(major, minor, patch)
 */

#define GN25L95_KERNEL_2_6 KERNEL_VERSION(2, 6, 0)
#define GN25L95_KERNEL_3_0 KERNEL_VERSION(3, 0, 0)
#define GN25L95_KERNEL_4_0 KERNEL_VERSION(4, 0, 0)
#define GN25L95_KERNEL_5_0 KERNEL_VERSION(5, 0, 0)
#define GN25L95_KERNEL_5_4 KERNEL_VERSION(5, 4, 0)
#define GN25L95_KERNEL_5_6 KERNEL_VERSION(5, 6, 0)
#define GN25L95_KERNEL_6_0 KERNEL_VERSION(6, 0, 0)
#define GN25L95_KERNEL_6_6 KERNEL_VERSION(6, 6, 0)

/*
 * Character device registration compatibility
 *
 * Old kernels (2.6.x - early 3.x): register_chrdev() takes (major, name, fops)
 * New kernels (3.x+): register_chrdev_region() + cdev_init() + cdev_add()
 *                     or __register_chrdev(major, baseminor, count, name, fops)
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(3, 4, 0)

#define GN25L95_REGISTER_CHARDEV(major, baseminor, count, name, fops) \
	__register_chrdev(major, baseminor, count, name, fops)

#define GN25L95_UNREGISTER_CHARDEV(major, baseminor, count, name) \
	__unregister_chrdev(major, baseminor, count, name)

#else

static inline int gn25l95_compat_register_chrdev(int major, int baseminor, int count,
						  const char *name, const struct file_operations *fops)
{
	int ret;

	if (major == 0) {
		int i;
		for (i = 1; i < 256; i++) {
			ret = register_chrdev(i, name, fops);
			if (ret >= 0)
				return i;
		}
		return -EBUSY;
	}

	ret = register_chrdev(major, name, fops);
	if (ret < 0)
		return ret;
	return 0;
}

static inline void gn25l95_compat_unregister_chrdev(int major, int baseminor, int count,
						     const char *name)
{
	unregister_chrdev(major, name);
}

#define GN25L95_REGISTER_CHARDEV(major, baseminor, count, name, fops) \
	gn25l95_compat_register_chrdev(major, baseminor, count, name, fops)

#define GN25L95_UNREGISTER_CHARDEV(major, baseminor, count, name) \
	gn25l95_compat_unregister_chrdev(major, baseminor, count, name)

#endif

/*
 * IOCTL compatibility
 *
 * Old kernels (2.6.x): .ioctl callback in file_operations
 * New kernels (2.6.36+): .unlocked_ioctl and .compat_ioctl callbacks
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 36)

#define GN25L95_IOCTL_FUNC(fn)		(fn)
#define GN25L95_COMPAT_IOCTL_FUNC(fn)	NULL

#else

#define GN25L95_IOCTL_FUNC(fn)		(fn)
#define GN25L95_COMPAT_IOCTL_FUNC(fn)	(fn)

#endif

/*
 * copy_from_user / copy_to_user compatibility
 *
 * These functions have been stable, but older kernels may use different
 * return value conventions
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 0)

static inline unsigned long gn25l95_copy_from_user(void *to, const void __user *from, unsigned long n)
{
	return copy_from_user(to, from, n) ? n : 0;
}

static inline unsigned long gn25l95_copy_to_user(void __user *to, const void *from, unsigned long n)
{
	return copy_to_user(to, from, n) ? n : 0;
}

#else

#define gn25l95_copy_from_user copy_from_user
#define gn25l95_copy_to_user copy_to_user

#endif

/*
 * printk log level compatibility
 *
 * Old kernels (3.x-): printk() without log level prefix
 * New kernels (4.x+): pr_info(), pr_err(), pr_warn() etc.
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(3, 0, 0)

#ifndef pr_info
#define pr_info(fmt, ...) printk(KERN_INFO fmt, ##__VA_ARGS__)
#endif

#ifndef pr_err
#define pr_err(fmt, ...) printk(KERN_ERR fmt, ##__VA_ARGS__)
#endif

#ifndef pr_warn
#define pr_warn(fmt, ...) printk(KERN_WARNING fmt, ##__VA_ARGS__)
#endif

#ifndef pr_debug
#define pr_debug(fmt, ...) printk(KERN_DEBUG fmt, ##__VA_ARGS__)
#endif

#endif

/*
 * mutex compatibility
 *
 * Old kernels (2.6.16-): semaphore-based mutex
 * New kernels (2.6.17+): struct mutex
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 17)

#include <linux/semaphore.h>

#define GN25L95_MUTEX	struct semaphore

#define GN25L95_MUTEX_INIT(name)	DECLARE_MUTEX(name)

#define GN25L95_MUTEX_LOCK(mutex)	down(mutex)

#define GN25L95_MUTEX_UNLOCK(mutex)	up(mutex)

#define GN25L95_DEFINE_MUTEX(name)	DECLARE_MUTEX(name)

#else

#define GN25L95_MUTEX	struct mutex

#define GN25L95_MUTEX_INIT(name)	struct mutex name = __MUTEX_INITIALIZER(name)

#define GN25L95_MUTEX_LOCK(mutex)	mutex_lock(mutex)

#define GN25L95_MUTEX_UNLOCK(mutex)	mutex_unlock(mutex)

#define GN25L95_DEFINE_MUTEX(name)	DEFINE_MUTEX(name)

#endif

/*
 * __init / __exit compatibility
 *
 * These have been stable since 2.4.x, but defined here for completeness
 */
#ifndef __init
#define __init	__section(.init.text) __cold notrace
#endif

#ifndef __exit
#define __exit	__section(.exit.text) __exitused
#endif

#ifndef __exit_p
#define __exit_p(x) x
#endif

/*
 * THIS_MODULE compatibility
 */
#ifndef THIS_MODULE
#define THIS_MODULE	(&__this_module)
#endif

/*
 * ARRAY_SIZE macro compatibility
 */
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#endif

/*
 * container_of macro compatibility
 */
#ifndef container_of
#define container_of(ptr, type, member) ({			\
	const typeof(((type *)0)->member) *__mptr = (ptr);	\
	(type *)((char *)__mptr - offsetof(type, member)); })
#endif

/*
 * IS_ERR / PTR_ERR compatibility for error handling
 */
#ifndef IS_ERR
#define IS_ERR(x)	((unsigned long)(x) > (unsigned long)-1000L)
#endif

#ifndef PTR_ERR
#define PTR_ERR(x)	((long)(x))
#endif

#ifndef ERR_PTR
#define ERR_PTR(x)	((void *)(long)(x))
#endif

/*
 * min / max macro compatibility
 */
#ifndef min
#define min(x, y) ({					\
	typeof(x) _min1 = (x);				\
	typeof(y) _min2 = (y);				\
	(void) (&_min1 == &_min2);			\
	_min1 < _min2 ? _min1 : _min2; })
#endif

#ifndef max
#define max(x, y) ({					\
	typeof(x) _max1 = (x);				\
	typeof(y) _max2 = (y);				\
	(void) (&_max1 == &_max2);			\
	_max1 > _max2 ? _max1 : _max2; })
#endif

/*
 * DIV_ROUND_UP compatibility
 */
#ifndef DIV_ROUND_UP
#define DIV_ROUND_UP(n, d)	(((n) + (d) - 1) / (d))
#endif

/*
 * msecs_to_jiffies compatibility
 */
#ifndef msecs_to_jiffies
#if HZ <= 1000
#define msecs_to_jiffies(ms)	((ms) * HZ / 1000)
#else
#define msecs_to_jiffies(ms)	((ms) / (1000 / HZ))
#endif
#endif

/*
 * ktime compatibility (if needed for future extensions)
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 10, 0)

#ifndef ktime_get_real_ts64
static inline void gn25l95_ktime_get_real_ts64(struct timespec *ts)
{
	getnstimeofday(ts);
}
#define ktime_get_real_ts64 gn25l95_ktime_get_real_ts64
#endif

#endif

/*
 * devm_ managed resource compatibility
 *
 * Device-managed resources were introduced in 2.6.x
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 26)

/*
 * For very old kernels, devm_ functions may not exist.
 * The driver can fall back to manual resource management.
 */
#ifndef devm_kzalloc
#define devm_kzalloc(dev, size, gfp) kzalloc(size, gfp)
#endif

#ifndef devm_ioremap
#define devm_ioremap(dev, start, size) ioremap(start, size)
#endif

#endif

/*
 * udelay / ndelay compatibility
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 9)

/* Older kernels may have different delay implementations */
#ifndef udelay
#define udelay(x)	__const_udelay((x) * 0x10C7)
#endif

#endif

/*
 * File operations unlocked_ioctl signature
 *
 * The signature changed from:
 *   int (*ioctl)(struct inode *, struct file *, unsigned int, unsigned long)
 * to:
 *   long (*unlocked_ioctl)(struct file *, unsigned int, unsigned long)
 */
#if LINUX_VERSION_CODE < KERNEL_VERSION(2, 6, 36)

#define GN25L95_IOCTL_RETURN_TYPE	int
#define GN25L95_IOCTL_INODE_PARAM	struct inode *inode,

#else

#define GN25L95_IOCTL_RETURN_TYPE	long
#define GN25L95_IOCTL_INODE_PARAM

#endif

/*
 * Simple attribute (debugfs) compatibility
 */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 6, 0)

#define GN25L95_DEBUGFS_USE_PROC_OPS	1

#endif

/*
 * __iomem annotation (for sparse checking)
 */
#ifndef __iomem
#define __iomem
#endif

/*
 * __user annotation (for sparse checking)
 */
#ifndef __user
#define __user
#endif

/*
 * __force annotation (for sparse type checking)
 */
#ifndef __force
#define __force
#endif

/*
 * __maybe_unused for suppressing compiler warnings
 */
#ifndef __maybe_unused
#define __maybe_unused	__attribute__((unused))
#endif

/*
 * noinline attribute
 */
#ifndef noinline
#define noinline	__attribute__((noinline))
#endif

/*
 * likely / unlikely macros
 */
#ifndef likely
#define likely(x)	__builtin_expect(!!(x), 1)
#endif

#ifndef unlikely
#define unlikely(x)	__builtin_expect(!!(x), 0)
#endif

#endif /* __GN25L95_COMPAT_H */
