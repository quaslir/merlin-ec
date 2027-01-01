# SPDX-License-Identifier: GPL-2.0-only
obj-m := merlin_ec.o
merlin_ec-y := merlin_ec_core.o merlin_ec_spi.o merlin_ec_gpio.o
KDIR ?= /lib/modules/$(shell uname -r)/build

.PHONY: all clean
all: ; $(MAKE) -C $(KDIR) M=$(CURDIR) modules
clean: ; $(MAKE) -C $(KDIR) M=$(CURDIR) clean
