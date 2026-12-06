#
#  SER2NET - the Linux kernel module serial2net.ko, built by the kbuild of the running kernel.
#
#	make				build serial2net.ko for the running kernel
#	make KVER=<release>		build for another installed kernel (its headers must be installed)
#	make KDIR=<dir>			build against a kernel tree/headers in <dir>
#	sudo make modules_install	install into /lib/modules/<release>/extra and run depmod
#					(the Debian headers have no System.map, kbuild skips its own depmod)
#	make clean
#
#	sudo make install		build, then unload the module (if loaded) and load ./serial2net.ko by insmod
#	sudo make uninstall		unload the module (rmmod)
#				(both are for a quick test: they do not install anything into /lib/modules)
#
obj-m += serial2net.o

KVER ?= $(shell uname -r)
KDIR ?= /lib/modules/$(KVER)/build
PWD  := $(shell pwd)
INSTALL_MOD_DIR ?= extra
# the release of the tree in KDIR (for depmod)
KREL := $(shell cat $(KDIR)/include/config/kernel.release 2>/dev/null || echo $(KVER))

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

modules_install: all
	$(MAKE) -C $(KDIR) M=$(PWD) INSTALL_MOD_DIR=$(INSTALL_MOD_DIR) modules_install
	test -n "$(INSTALL_MOD_PATH)" || /sbin/depmod -a $(KREL)

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

install: all
	@echo "Installing module..."
	sudo /sbin/rmmod serial2net 2>/dev/null || true
	sudo /sbin/insmod serial2net.ko
	@echo "Module installed."

uninstall:
	@echo "Removing module..."
	sudo /sbin/rmmod serial2net || true
	@echo "Module removed."

.PHONY: all modules_install clean install uninstall
