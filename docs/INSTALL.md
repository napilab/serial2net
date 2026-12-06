#	SER2NET - Installation

This guide is for a system administrator who installs `serial2net` on a board or a server with Debian, Devuan or Armbian
(the NaPi boards: NAPI2 - RK3568J, NAPI-C - RK3308). All the commands are run as root (or with `sudo`).

Contents: [Prerequisites](#prerequisites) - [Build](#build) - [Install](#install-the-module) - [Load at boot](#load-at-boot) -
[DKMS](#dkms-rebuild-on-every-kernel-upgrade) - [Kernel upgrade](#after-a-kernel-upgrade-without-dkms) -
[Permissions](#device-permissions) - [Unload](#unload) - [Uninstall](#uninstall)


##	Prerequisites

- Linux 6.4 or newer.
- The compiler and `make`.
- The **headers of the running kernel**: the module is built against them and loads only into that kernel.

Find out the running kernel and whether its headers are there:
```
# uname -r
6.12.118+deb13-amd64
# ls -d /lib/modules/$(uname -r)/build
/lib/modules/6.12.118+deb13-amd64/build
```
If `ls` says "No such file or directory", install the headers.

**Debian and Devuan** (the distribution kernel):
```
# apt install build-essential linux-headers-$(uname -r)
```
The headers package pulls the compiler version the kernel was built with.

**Armbian**: the headers package is named after the kernel package, `linux-image-<branch>-<family>` gives
`linux-headers-<branch>-<family>`. Look up the kernel package and install the matching headers:
```
# dpkg -l 'linux-image-*' | grep ^ii
ii  linux-image-current-rockchip64  ...
# apt install build-essential linux-headers-current-rockchip64
```
(For example `current-rockchip64`, `edge-rockchip64` or `vendor-rk35xx` - use exactly what `dpkg -l` shows.)
The headers must have the same version as the running kernel: if `apt` has just upgraded the kernel, reboot first.
`armbian-config` can also install the headers (Software - Kernel headers).

A kernel you built yourself: use its build tree, `make KDIR=/path/to/linux`.


##	Build

```
$ cd serial2net
$ make
...
  LD [M]  .../serial2net.ko
$ modinfo ./serial2net.ko | grep -E '^(version|vermagic)'
version:        X.01-02
vermagic:       6.12.118+deb13-amd64 SMP preempt mod_unload modversions
```
`vermagic` must match `uname -r` of the kernel that will load it. To build for another installed kernel (for example the one a
pending reboot will start): `make KVER=<release>`. `make clean` removes the build results.

Try it without installing:
```
# insmod ./serial2net.ko p_ser2net_max=1 p_ser2net_peer="192.168.1.10:4001"
# dmesg | tail
# rmmod serial2net
```
(`make install` does the same as `insmod` above without parameters, and `make uninstall` runs `rmmod`. They are for a quick test
and do not install anything.)


##	Install the module

```
# make modules_install
```
This copies `serial2net.ko` (compressed if the kernel is configured so, e.g. `serial2net.ko.xz`) to
`/lib/modules/$(uname -r)/extra/` and runs `depmod`. Check:
```
# modinfo serial2net | grep -E '^(filename|version)'
filename:       /lib/modules/6.12.118+deb13-amd64/extra/serial2net.ko.xz
version:        X.01-02
# modprobe serial2net p_ser2net_max=1 p_ser2net_peer="192.168.1.10:4001"
```

By hand, the same:
```
# install -D -m 0644 serial2net.ko /lib/modules/$(uname -r)/extra/serial2net.ko
# depmod -a
```


##	Load at boot

Two small files: one says to load the module, the other gives its parameters.

`/etc/modules-load.d/serial2net.conf`:
```
serial2net
```

`/etc/modprobe.d/serial2net.conf` (one `options` line; the list has no spaces):
```
options serial2net p_ser2net_max=2 p_ser2net_peer=192.168.1.10:4001,192.168.1.10:4002
```
The hub mode, for example:
```
options serial2net p_ser2net_max=1 p_ser2net_hub=1 p_ser2net_peer=0.0.0.0:8135
```

systemd loads the module by `systemd-modules-load.service`; on Devuan (sysvinit) the `kmod` init script reads the same
directory (and `/etc/modules`). Check after a reboot:
```
# lsmod | grep serial2net
# cat /sys/module/serial2net/parameters/p_ser2net_max
# ls -l /dev/ser2net*
```

The module may load before the network is up. That is fine: in client mode a failed connect is retried every 3 seconds; in hub
mode a listener on an address that is not there yet is retried every 3 seconds too (`0.0.0.0` does not depend on the network).

To change the parameters: edit `/etc/modprobe.d/serial2net.conf`, close the programs that use the devices, then
```
# modprobe -r serial2net && modprobe serial2net
```


##	DKMS: rebuild on every kernel upgrade

With DKMS the module is rebuilt and installed automatically when a new kernel (and its headers) is installed. `dkms.conf` is in
the source tree. Its `PACKAGE_VERSION` is the revision of the module in the numeric form: X.01-02 is `1.2.0`.

```
# apt install dkms
# mkdir -p /usr/src/serial2net-1.2.0
# cp Makefile dkms.conf serial2net.c serial2net.h /usr/src/serial2net-1.2.0/
# dkms add serial2net/1.2.0
# dkms build serial2net/1.2.0
# dkms install serial2net/1.2.0
# dkms status
serial2net/1.2.0, 6.12.118+deb13-amd64, x86_64: installed
```
DKMS installs the module into `/lib/modules/<release>/updates/dkms/`. Do not keep a manually installed copy in `extra/` at the
same time: remove it (see [Uninstall](#uninstall)) so that there is only one `serial2net` for `modprobe`.

To move to a new revision of the driver:
```
# dkms remove serial2net/1.2.0 --all
# rm -rf /usr/src/serial2net-1.2.0
```
then repeat the steps above with the new version number.

On a machine with UEFI Secure Boot, see "Secure Boot" in [TROUBLESHOOTING.md](TROUBLESHOOTING.md#the-module-does-not-load).


##	After a kernel upgrade (without DKMS)

A module is built for one kernel. After `apt` installs a new kernel, the old `serial2net.ko` does not load into it
("Invalid module format", see [TROUBLESHOOTING.md](TROUBLESHOOTING.md#the-module-does-not-load)). Build and install it again
for the new kernel, after the reboot:
```
# apt install linux-headers-$(uname -r)	# Armbian: the headers package of the new kernel
$ make clean && make
# make modules_install
# modprobe serial2net
```
or before the reboot, for the new release `<release>` (its headers installed):
```
$ make clean && make KVER=<release>
# make KVER=<release> modules_install
```


##	Device permissions

The kernel creates `/dev/ser2net00` ... with mode `0600`, owner root. To let the users of a group (here `dialout`, the usual
group of serial ports) use them, add a udev rule `/etc/udev/rules.d/60-serial2net.rules`:
```
SUBSYSTEM=="ser2net", KERNEL=="ser2net[0-9]*", GROUP="dialout", MODE="0660"
```
and apply it to the devices which exist now:
```
# udevadm control --reload
# udevadm trigger --subsystem-match=ser2net
# ls -l /dev/ser2net0*
crw-rw---- 1 root dialout 242, 0 Dec  6 13:18 /dev/ser2net00
# usermod -aG dialout <user>		# the user logs in again to get the group
```
The rule does not touch `/dev/ser2net` (the message queue, a "misc" device): keep it for root.

A symbolic link to a device is fine (a program may open the link). Do **not** rename the device node or create a copy of it under
another name (`mknod`, `docker run --device /dev/ser2net00:/dev/ttyS0`): the driver finds the device by the name of the node, and
an open of another name fails with "No such device" (see [TROUBLESHOOTING.md](TROUBLESHOOTING.md)). In a container keep the name:
`--device /dev/ser2net00:/dev/ser2net00`.


##	Unload

```
# rmmod serial2net			# or: modprobe -r serial2net
```
- "Module serial2net is in use": a program has a `/dev/ser2netNN` open. Find and stop it: `fuser -v /dev/ser2net0*`.
- A reader of `/dev/ser2net` (`tail -f /dev/ser2net`) also keeps the module loaded ("in use"): stop it.
- The unload usually takes up to 5 seconds per device, at worst ~10: a worker which is in a send to a peer that does not read, or in a
  connect to a dead host, finishes it first.
- The connections are closed by the unload: the peers see a close (a reset if data the driver had not read were still waiting).


##	Uninstall

```
# rmmod serial2net
# rm -f /etc/modules-load.d/serial2net.conf /etc/modprobe.d/serial2net.conf /etc/udev/rules.d/60-serial2net.rules
# rm -f /lib/modules/*/extra/serial2net.ko*		# a manual install
# dkms remove serial2net/1.2.0 --all			# a DKMS install
# rm -rf /usr/src/serial2net-1.2.0
# depmod -a
```
