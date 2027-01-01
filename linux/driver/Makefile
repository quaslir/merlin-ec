# SPDX-License-Identifier: GPL-2.0-only
# Out-of-tree module build. The list of source files is in Kbuild.
KDIR ?= /lib/modules/$(shell uname -r)/build

.PHONY: all clean
all: ; $(MAKE) -C $(KDIR) M=$(CURDIR) CONFIG_MERLIN_EC=m modules
clean: ; $(MAKE) -C $(KDIR) M=$(CURDIR) CONFIG_MERLIN_EC=m clean
