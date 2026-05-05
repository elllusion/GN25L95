# SPDX-License-Identifier: GPL-2.0-only
#
# Makefile for GN25L95 Laser Driver / CDR Transceiver Module
#
# Supports building against multiple kernel versions (2.6.x - 6.x)
#
# Usage:
#   make                  - Build against running kernel
#   make KERNEL_SRC=/path - Build against specified kernel source
#   make KVERSION=5.4.0   - Build against specific kernel version
#   make clean            - Clean build artifacts
#   make install          - Install module
#   make uninstall        - Remove installed module

MODULE_NAME := gn25l95
obj-m := $(MODULE_NAME).o

$(MODULE_NAME)-y := gn25l95.o gn25l95_i2c.o

# Kernel source path - auto-detect if not specified
ifeq ($(KERNEL_SRC),)
  KERNEL_SRC := /lib/modules/$(shell uname -r)/build
endif

# Kernel version detection
KVERSION ?= $(shell uname -r)
KVER_MAJOR := $(shell echo $(KVERSION) | cut -d. -f1)
KVER_MINOR := $(shell echo $(KVERSION) | cut -d. -f2)
KVER_PATCH := $(shell echo $(KVERSION) | cut -d. -f3 | cut -d- -f1)

# Compiler flags
EXTRA_CFLAGS += -Wall -Wextra -Werror=return-type
EXTRA_CFLAGS += -DDEBUG
EXTRA_CFLAGS += -std=gnu89

# Kernel version specific flags
ifeq ($(shell test $(KVER_MAJOR) -ge 5; echo $$?),0)
  # Kernel 5.x and 6.x
  EXTRA_CFLAGS += -Wno-error=unused-function
else ifeq ($(shell test $(KVER_MAJOR) -ge 4; echo $$?),0)
  # Kernel 4.x
  EXTRA_CFLAGS += -Wno-error=unused-function
else ifeq ($(shell test $(KVER_MAJOR) -ge 3; echo $$?),0)
  # Kernel 3.x
  EXTRA_CFLAGS += -Wno-declaration-after-statement
else
  # Kernel 2.6.x
  EXTRA_CFLAGS += -Wno-declaration-after-statement
endif

# Build targets
all:
	@echo "Building GN25L95 driver for kernel $(KVERSION)"
	@echo "Kernel source: $(KERNEL_SRC)"
	$(MAKE) -C $(KERNEL_SRC) M=$(PWD) modules

debug:
	@echo "Building GN25L95 driver with debug symbols"
	$(MAKE) -C $(KERNEL_SRC) M=$(PWD) EXTRA_CFLAGS="$(EXTRA_CFLAGS) -g -DDEBUG_VERBOSE" modules

clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(PWD) clean
	rm -f *.o *.ko *.mod.c *.mod *.symvers *.order

install:
	@echo "Installing $(MODULE_NAME).ko"
	$(MAKE) -C $(KERNEL_SRC) M=$(PWD) modules_install
	depmod -a
	@echo "Module installed successfully"
	@echo "Load with: modprobe $(MODULE_NAME)"

uninstall:
	@echo "Removing $(MODULE_NAME) module"
	rm -f /lib/modules/$(KVERSION)/extra/$(MODULE_NAME).ko
	depmod -a
	@echo "Module removed successfully"

# Show kernel version info
info:
	@echo "Kernel Version: $(KVERSION)"
	@echo "Major: $(KVER_MAJOR)"
	@echo "Minor: $(KVER_MINOR)"
	@echo "Patch: $(KVER_PATCH)"
	@echo "Kernel Source: $(KERNEL_SRC)"

.PHONY: all debug clean install uninstall info
