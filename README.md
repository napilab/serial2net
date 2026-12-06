#	SER2NET - A yet another Linux driver to pass serial-like port over network

###	Abstract
`serial2net` is a Linux kernel module which creates serial-like character devices `/dev/ser2net00`, `/dev/ser2net01`, ...
Everything a program writes to such a device goes as it is over a TCP connection to a remote peer, everything the peer
sends comes back to the program. The peer is typically a "serial port server": the StarLet MODBUS TCP-to-RTU gateway
`mbusgw-t2r` (a RAW listener) or the StarLet NET-to-SERIAL gateway `net2serial`. A program which needs a serial port
(`mbpoll -m rtu`, `minicom`, `pyserial`) then works with a serial line of a remote board as with a local port.

Two modes, chosen for the whole module:

- **client** (default): every device connects to its `<IPv4>:<port>` end-point and reconnects when the connection is lost;
- **hub** (`p_ser2net_hub=1`): every device listens on its local end-point and takes one incoming connection.

The current revision is X.01-02 (REV 01.02.00), see the modification history in `serial2net.c`.


###	NaPi World
This project is developed and maintained by the NaPi Lab team
and is primarily tested on NaPi industrial single-board computers based on Rockchip SoCs.

####	NaPi Boards
If you are looking for a reliable hardware platform to run MODBUS transport software in production,
check out the NaPi board lineup:

Welcome to NaPi World (https://github.com/napilab/napi-boards) for more information!

Right now is available:

- NAPI2 — RK3568J, RS-485 onboard, Armbian
- NAPI-C — RK3308, compact, industrial grade


###	Documentation

| Document					| What is in it
| ------					| ------------------------------------------------------------
| [docs/INSTALL.md](docs/INSTALL.md)		| Prerequisites, build, install, load at boot, DKMS, device permissions, upgrade, uninstall
| [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)	| How to see what the driver does, the messages, symptom - cause - fix tables, the device semantics
| [docs/INTEGRATION.md](docs/INTEGRATION.md)	| Use with the `mbusgw-t2r` and `net2serial` gateways, `mbpoll`, `minicom`, `pyserial`; topologies


###	Quick start
You need the kernel headers of the running kernel, `gcc` and `make` (see [docs/INSTALL.md](docs/INSTALL.md)).
```
$ make
$ sudo insmod ./serial2net.ko p_ser2net_max=1 p_ser2net_peer="192.168.1.10:4001"
$ ls -l /dev/ser2net*
crw------- 1 root root  10, 262 Dec  6 13:18 /dev/ser2net
crw------- 1 root root 242,   0 Dec  6 13:18 /dev/ser2net00
$ sudo dmesg | grep SER2NET
$ sudo tail -n +1 -f /dev/ser2net			# the driver's messages: connects, errors, I/O
```
`/dev/ser2net00` is the device for programs; `/dev/ser2net` is the queue of the driver's messages (root only by default).
To install the module for good and load it at boot see [docs/INSTALL.md](docs/INSTALL.md).


###	Parameters
The parameters are given at load time (`insmod`, `modprobe`, or an `options` line in `/etc/modprobe.d/`). A bad value refuses
the load: `insmod` says "Invalid parameters", the kernel log says what is wrong. To change a parameter, unload and load the module
again (the parameters are read-only in `/sys/module/serial2net/parameters/`, except `p_ser2net_trace`).

| Parameter		| Type		| Default	| Range / format	| Description
| ------		| ------	| ------	| ------		| ------------------------------------------------------------
| `p_ser2net_max`	| int		| 1		| 1 - 32		| The number of devices: `p_ser2net_max=4` creates `/dev/ser2net00` ... `/dev/ser2net03`.
| `p_ser2net_peer`	| string list	| (none)	| `<IPv4>:<port>[,<IPv4>:<port>...]`, port 1 - 65535, no spaces, at most `p_ser2net_max` items | The end-points, one per device in the order of the devices: the first one is for `/dev/ser2net00`, and so on. Client mode: the address of the peer to connect to (not `0.0.0.0`). Hub mode: the local address to listen on (`0.0.0.0` - all interfaces). IPv4 addresses only, no host names. A device without an end-point (fewer items than devices, a warning in the kernel log) exists but never connects.
| `p_ser2net_hub`	| int		| 0		| 0, 1			| 0 - client mode; 1 - hub (server) mode for all the devices. In hub mode one connection per device: a new connection **replaces** the current one, so any TCP connect to the port (a port scanner, a health check) ends the live session; keep the port behind a firewall.
| `p_ser2net_tmo`	| int		| 15		| 0 - 3600 (seconds)	| Dead connection detection: data not acknowledged that long (found within ~15 s more), or a peer that does not answer keepalives, ends the connection and a new one is set up (client: reconnect; hub: wait for a new connection); the data in flight are lost. A peer that only reads slowly (its TCP window closed, a slow serial line behind it) is not dropped; while its window stays closed a dead peer is found later: two unanswered zero window probes in a row, which back off up to 120 s, plus the timeout. 0 - the TCP defaults (a dead connection may hang for many minutes).
| `p_ser2net_trace`	| int		| 1		| 0, 1			| 1 - print the values of the parameters to the kernel log (KERN_DEBUG) at load time. It does not control the messages of `/dev/ser2net`: they are always on.

Behavior of a device in short (details in [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)):

- The connection is made and kept by the driver from the module load, whether a program has the device open or not.
- One process at a time: a second `open()` fails with `EBUSY`.
- `open()` drops the data left from the previous use in both directions; `close()` drops what was written but is still in the
  device (what is already in the TCP socket is still sent). A program that writes and closes at once (`printf ... > /dev/ser2net00`)
  may lose its last write: keep the device open until the answer has come.
- The line settings (speed, parity, ...) a program sets are kept but not applied: the far end decides them.
- Each direction has a 4 KiB buffer. `write()` never waits: when the buffer is full it returns 0.
- `read()` waits for data (also with `O_NONBLOCK`). A lost connection is not reported to the program.


###	Example of usage
####	Two devices in client mode
```
# insmod ./serial2net.ko p_ser2net_max=2 p_ser2net_peer="127.0.0.1:8135,172.16.1.1:502"
```

####	Hub mode: wait for connections on all interfaces, port 8135 -> /dev/ser2net00
```
# insmod ./serial2net.ko p_ser2net_max=1 p_ser2net_hub=1 p_ser2net_peer="0.0.0.0:8135"
```

####	The kernel log
```
# dmesg | grep SER2NET
[186795.162045] [ 0xa4f3 SER2NET\s_module_init:1712] SER2NET Rev: X.01-02 Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), zator@yandex.ru
[186795.168464] [ 0xa4f3 SER2NET\s_ser2net_ctxs_init:1676] Created ser2net context for <ser2net00>, ser2net: 00000000fa6cb968, task: 00000000c4dd2831
[186795.170852] [ 0xa4f3 SER2NET\s_ser2net_ctxs_init:1676] Created ser2net context for <ser2net01>, ser2net: 00000000b459f9c4, task: 00000000c1257e13
[186795.173829] [ 0xa4f3 SER2NET\s_module_init:1779] 2 contexts is initialized
```

####	The driver's messages
```
# tail -n +1 -f /dev/ser2net
[186952.000839] [0xa4f6 #0000003e SER2NET\s_network_proc:1036] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
[186952.000901] [0xa4f6 #0000003f SER2NET\s_network_proc:1044] <ser2net00>: kernel_connect(127.0.0.1:8135)->-111, retry after 3 seconds ...
[186955.000914] [0xa4f6 #00000040 SER2NET\s_network_proc:1036] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
[186964.000630] [0xa4f7 #00000042 SER2NET\s_network_proc:1036] <ser2net01>: Connecting to: 172.16.1.1:502 ...
```
`-111` is `ECONNREFUSED`: nothing listens on 127.0.0.1:8135 yet. The messages are explained in [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).


###	Notes
- **NaPi boards with the Rockchip GMAC Ethernet** (`stmmac`; found on NAPI-C, other boards with this driver may be
  affected): the TCP checksum the network card computes on transmit is now and then wrong, the peer drops the frame and every retransmission, and the connection stalls
  (`p_ser2net_tmo` then ends it and connects again, but the data in flight are lost). Install
  `contrib/98-napi-gmac-txcsum.rules` into `/etc/udev/rules.d/` (needs `ethtool`) and reboot (or now: `ethtool -K end0 tx off`).
- `/dev/ser2net` keeps at most 4096 messages when nobody reads it, the next ones are dropped (since X.00-08ECO1; before, the queue
  was unbounded and could eat all the memory of a small board). Reading takes the messages out of the queue.
- The remote end can be a RAW listener of the `mbusgw-t2r` gateway (`mode = "RAW"`) or of `net2serial`, see
  [docs/INTEGRATION.md](docs/INTEGRATION.md). The speed and the parity are taken from the gateway.
- Tested on NAPI-C (kernel 7.3.0-rc7-edge): 1 MiB each way in blocks with CRC32 (no loss), four ports at once, 115200.
- Needs Linux 6.4 or newer (`class_create()` with one argument).


###	Coding style
The driver is written in the OpenVMS C style (the "VMS style") of the StarLet projects, adapted to the kernel; a patch is expected to follow it:

- Whitesmiths braces (a brace on its own line, indented together with the body; the braces of a routine body are not indented), only tabs
  (8 columns), no spaces, lines up to 192 columns.
- Prefixes: `g_` global, `l_` local, `s_` static (routines too), `a_` routine arguments, `m_` bit masks, `v_` bit fields; `p_` is kept
  for the module parameters, their names are the user interface of `insmod`/`modprobe`.
  `$` separates the words of macros and constants (`SER2NET$K_SEQ_CUR`); structures get the `_t` suffix.
- A file starts with `__MODULE__`, `__IDENT__` and `__REV__` (`X.01-02` is `01.02.00`; a header file carries them in its
  `MODULE: ..., IDENT: ..., REV: ...` line), then a VMS-style header: the facility, the abstract, the usage and the modification
  history. Every revision is recorded there. Every routine has a header: DESCRIPTION, INPUTS, OUTPUTS (and the IMPLICIT ones), RETURNS.
- **The kernel adaptation.** This is kernel code, not a StarLet program: the StarLet-only rules (`$LOG_FAO`/`$PUTMSG_FAO`, the message
  catalogue and the facility numbers, CLI$/MSG/HLP, CMake) do not apply. The messages go through the macros of the module itself:
  `$LOG` (printk with a level), `$TRACE` (printk KERN_DEBUG, only if `p_ser2net_trace`) and `$PUTMSG` (the queue of `/dev/ser2net`),
  never through bare `printk` calls. A routine returns a status (0 or a negative errno, as the kernel does), the results go through the
  output parameters, and the error value is always logged. The build is the kbuild `Makefile`.
