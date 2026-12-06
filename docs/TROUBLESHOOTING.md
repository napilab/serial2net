#	SER2NET - Troubleshooting

Contents: [What the driver does](#how-to-see-what-the-driver-does) - [Messages](#the-messages) -
[Module does not load](#the-module-does-not-load) - [Devices](#devices-and-open) - [Client mode](#client-mode-the-connection) -
[Hub mode](#hub-mode-the-listener) - [Data](#data-does-not-pass) - [Unload](#unload) - [Device semantics](#how-a-device-behaves)

Error numbers in the messages are negative Linux `errno` values: `-111` is `ECONNREFUSED`. To decode one:
`python3 -c 'import os; print(os.strerror(111))'` or `errno 111` (package `moreutils`).


##	How to see what the driver does

The driver has two outputs.

**1. The kernel log** (`dmesg`, `journalctl -k`): the load and the unload, the parameters, the errors of the load, a failed open.
```
# dmesg | grep SER2NET
```
With `p_ser2net_trace=1` (the default) the load also prints the values of `p_ser2net_trace`, `p_ser2net_max`, `p_ser2net_peer_nr`, `p_ser2net_tmo`
(at the KERN_DEBUG level: `dmesg` shows them, the console usually does not). `p_ser2net_trace` controls only these lines.

**2. The message queue `/dev/ser2net`**: everything the workers do - connects, accepts, errors, every send and receive, every open,
close, read, write and poll. These messages are always on.
```
# tail -n +1 -f /dev/ser2net				# everything queued so far, then follow; Ctrl-C to stop
# timeout 30 tail -n +1 -f /dev/ser2net > /tmp/ser2net.log	# capture 30 seconds into a file
```
A message looks like:
```
[186952.000839] [0xa4f6 #0000003e SER2NET\s_network_proc:1036] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
 ^seconds since boot  ^PID   ^sequence     ^routine:line        ^device
```
What to know about the queue:

- **Reading takes the messages out.** Only one reader at a time; a second reader gets the other half of the messages.
- **It keeps at most 4096 messages.** When it is full the **new** messages are dropped, the old ones stay. An idle worker writes
  about 3 messages every 5 seconds, so a queue nobody reads is full in a few hours with one device, much faster under traffic.
  Before you reproduce a problem, empty the queue, then read it right after:
  ```
  # timeout 2 tail -n +1 -f /dev/ser2net > /dev/null		# empty it
  ... reproduce ...
  # timeout 2 tail -n +1 -f /dev/ser2net > /tmp/ser2net.log
  ```
- Use `tail -n +1 -f`, not `tail -f` (that one prints only the last 10 lines of what is queued and throws the rest away) and not a
  single `cat` (it stops as soon as the queue is empty for a moment, the messages that come later are not shown).
  A read with a buffer smaller than 256 octets fails (`ENOMEM`).
- The sequence number (`#0000003e`) shows the order and the gaps. The number after the dot of the time stamp is not microseconds
  (a known defect): compare the times by the seconds only.
- `/dev/ser2net` is readable by root only, unless you change it.
- Stop the reader before `rmmod` (see [Unload](#unload)).

**3. The TCP side**: the driver's sockets are ordinary kernel TCP sockets, `ss` shows them (without a process):
```
# ss -tni '( dport = :4001 or sport = :4001 )'
```
`Recv-Q` and `Send-Q` are the octets waiting in the socket; see [Data does not pass](#data-does-not-pass).

**4. The parameters in use**: `grep . /sys/module/serial2net/parameters/*`. Note: after the load, `p_ser2net_peer` shows the
addresses **without** the ports (the parser cuts the strings, a known defect); the "worker thread is started" message in the queue
shows the full end-point of each device.


##	The messages

###	Kernel log
| Message | Meaning | What to do
| ------ | ------ | ------
| `SER2NET Rev: X.01-02 ...` | The module is loading | -
| `Illegal p_ser2net_max=N --- expect: 1-32` | Bad `p_ser2net_max`, the load is refused (`EINVAL`) | Give 1 - 32
| `p_ser2net_tmo=N is out of range 0-3600` | Bad `p_ser2net_tmo`, the load is refused | Give 0 - 3600
| `Illegal p_ser2net_peer: N end-points for p_ser2net_max=M devices ...` | More end-points than devices, the load is refused | Give `p_ser2net_max` at least the number of end-points
| `p_ser2net_peer: N end-points for p_ser2net_max=M devices --- the devices without an end-point stay idle` | A warning: fewer end-points than devices | Usually a forgotten end-point
| `Illformed/illegal end-point: <...> --- expect: <IP>:<port> pair` | No `:`, not an IPv4 address (a host name, a space in the list), or `0.0.0.0` in client mode; the load is refused | Fix `p_ser2net_peer`: `a.b.c.d:port,a.b.c.d:port`, no spaces
| `Illformed/illegal end-point: <ip:port> --- expect: <IP>:<port> pair, port 1-65535` | The port is not a number or is out of 1 - 65535 | Fix the port
| `Created ser2net context for <ser2netNN> ...` | A device and its worker are created | -
| `N contexts is initialized` | The load is complete | -
| `class_create(ser2net)->N`, `kthread_run(...)->N`, `Registering 'misc' device failed ...->N`, `Initialization of ... failed, errno: N` | The load failed for lack of a kernel resource | Look at the number; `-17` (`EEXIST`) can be a leftover of an earlier load that failed half-way: reboot
| `SER2NET Device <name> has not been found` | An open was refused: either no device has this name, **or** the device is already open (`EBUSY`, the same message) | See [Devices and open](#devices-and-open)
| `<ser2netNN>: copy_from_user(...) --- failed` | A program gave `write()` a bad buffer | A bug of the program
| `Unloaded` | The module is unloaded | -

###	The queue /dev/ser2net (most useful ones)
| Message | Meaning
| ------ | ------
| `<dev>: Remote link: a.b.c.d:p --- worker thread is started` | Client mode worker with its end-point
| `<dev>: Local end-point: a.b.c.d:p --- worker thread is started` | Hub mode worker with its end-point
| `<dev>: Connecting to: ...` / `Connected to: ...` | Client mode: a connect is started / has succeeded
| `<dev>: kernel_connect(a.b.c.d:p)->N, retry after 3 seconds ...` | Client mode: the connect failed, see [Client mode](#client-mode-the-connection)
| `<dev>: Listening on: ...` | Hub mode: the listener is up
| `<dev>: kernel_bind(...)->N`, `kernel_listen(...)->N` | Hub mode: the listener cannot be created, retried every 3 seconds, see [Hub mode](#hub-mode-the-listener)
| `<dev>: Accepted connection from: A on B` | Hub mode: a client is connected
| `<dev>: Connection from: A replaces the current one` | Hub mode: a new client has ended the session of the previous one
| `<dev>: Remote peer: ... --- close connection` | The peer has closed the connection
| `<dev>: Sending to: ... --- failed, errno: N` | A send failed; `-11` (`EAGAIN`): nothing could be sent in 5 seconds, the send is retried; other errors close the connection
| `<dev>: kernel_recvmsg(...)->N` | A receive error, the connection is closed
| `<dev>: Sent N (from M) octets`, `Rcvd N octets` | Data went to / came from the network
| `Device <dev> is open`, `Device <dev> is closed` | A program opened / closed the device
| `... --- already open by another process` | A second open is refused (`EBUSY`)
| `<dev>: Wrote N (from: M) octets`, `Read N octets` | A program wrote / read; "N from M" with N < M: the buffer was nearly full
| `Begin loop ...`, `Hibernate ...`, `Woke-up ...`, `Do Wake-up ...`, `Do Poll ...`, `Do Read ...` | The inner life of the worker and of the device: normal
| `<dev>: task: ... --- terminated` | The worker has stopped (unload)


##	The module does not load

| Symptom | Cause | Fix
| ------ | ------ | ------
| `make`: `/lib/modules/.../build: No such file or directory` | No kernel headers for the running kernel | Install them, see [INSTALL.md](INSTALL.md#prerequisites)
| `make`: errors about `class_create` | The kernel is older than 6.4 | Use a newer kernel
| `insmod`: `Invalid module format`; `dmesg`: `version magic '...' should be '...'` | The module was built for another kernel (often after a kernel upgrade) | Rebuild with the headers of `uname -r`, see [INSTALL.md](INSTALL.md#after-a-kernel-upgrade-without-dkms), or use DKMS
| `modprobe`: `Module serial2net not found in directory /lib/modules/...` | Not installed for this kernel, or `depmod` was not run | `make modules_install` (it runs `depmod`), or `depmod -a`
| `insmod`: `Invalid parameters` | A parameter is wrong | the last lines of `dmesg` say which one, see [the kernel log messages](#kernel-log)
| `dmesg`: `serial2net: unknown parameter '...' ignored` | A typo in a parameter name: the module loads without it | Fix the name (`p_ser2net_max`, `p_ser2net_peer`, `p_ser2net_hub`, `p_ser2net_tmo`, `p_ser2net_trace`)
| `insmod`: `File exists` | The module is already loaded | `rmmod serial2net` first, or leave it
| `insmod`: `Key was rejected by service` or `Required key not available`; `dmesg`: `Lockdown: ... unsigned module loading is restricted` | **Secure Boot**: the kernel accepts only signed modules | See below

**Secure Boot.** The NaPi boards boot by U-Boot without Secure Boot; this concerns a PC or a server with UEFI Secure Boot on.
Check: `mokutil --sb-state`. The way out is to sign the module with a key the firmware trusts (a Machine Owner Key, MOK):

- With DKMS on Debian 12 and newer, DKMS signs the modules it builds with its own key `/var/lib/dkms/mok.key` (`mok.pub`). Enroll
  that key once: `mokutil --import /var/lib/dkms/mok.pub`, give a one-time password, reboot and confirm the enrollment in the blue
  MOK manager screen.
- Without DKMS: create a key pair, enroll its certificate the same way, and sign the module after every build:
  `/usr/src/linux-headers-$(uname -r)/scripts/sign-file sha256 MOK.priv MOK.der serial2net.ko`
  (on Debian the tool may be in `/usr/lib/linux-kbuild-<version>/scripts/sign-file`).


##	Devices and open

| Symptom | Cause | Fix
| ------ | ------ | ------
| No `/dev/ser2netNN` after the load | The load failed (see `dmesg`), or the number is not below `p_ser2net_max` (the names start at `00`) | Check `dmesg`, `lsmod`, `p_ser2net_max`
| No `/dev/ser2net*` at all and `lsmod` shows the module | No `devtmpfs`/udev (some containers, minimal systems) | Run it on the host; in a container pass the devices from the host
| `open`: `Permission denied` | The devices are root-only (`0600`) | A udev rule for a group, see [INSTALL.md](INSTALL.md#device-permissions)
| `open`: `Device or resource busy` (`EBUSY`) | One process at a time: another process has the device open (the kernel log says "has not been found", the queue says "already open by another process") | `fuser -v /dev/ser2net00`, stop the other program
| `open`: `No such device` (`ENODEV`); kernel log `SER2NET Device <name> has not been found` | The driver looks the device up by the **name of the node**: a node created under another name (`mknod`, a udev `NAME=`, `docker --device /dev/ser2net00:/dev/ttyS0`) is not found | Keep the name `ser2netNN`; use a symbolic link for another name; in a container map it to the same name
| A program says "not a tty" or refuses the port | The device is a character device, not a real tty: only the ioctls listed in [How a device behaves](#how-a-device-behaves) do anything | Most serial programs work (mbpoll, minicom, pyserial); for a program which needs a real tty use a pty bridge (for example `socat`) instead


##	Client mode: the connection

The worker connects at the module load, whether a program has the device open or not, and keeps the connection. After a failed connect
it waits 3 seconds; a connect itself gives up after 5 seconds. After the peer closes the connection the worker waits 1 second and
connects again.

| Message in the queue | Cause | Fix
| ------ | ------ | ------
| `kernel_connect(...)->-111` (`ECONNREFUSED`) every 3 s | Nothing listens on that address and port: the gateway is not running, listens on another port, or only on `127.0.0.1` while you point to the LAN address (or the other way round); or a firewall rejects | Start the gateway, compare its `bind` with `p_ser2net_peer`; `ss -tln` on the peer
| `kernel_connect(...)->-115` (`EINPROGRESS`) every ~8 s | The connect did not finish in 5 seconds: the host is down, or a firewall drops the packets silently | Check the host (`ping`), the firewall on the way
| `kernel_connect(...)->-113` (`EHOSTUNREACH`) or `-101` (`ENETUNREACH`) | No route to the host / to the network (no address on the interface yet, a wrong address) | `ip route get <peer>`; at boot this is normal until the network is up
| `Connected to: ...` then at once `Remote peer: ... --- close connection`, again and again | The peer accepts and closes: the gateway serves one client per port and refuses a second one (net2serial `takeover = 0`, the default: `RAWBUSY` in the gateway log) | Find the other client in the gateway (`n2s-ctl SHOW CONNECTIONS`, `mbus-ctl`) and stop it
| The session moves between serial2net and another client every few seconds | The gateway port has `takeover = 1` (the `mbusgw-t2r` default): each new client kicks the current one (`RAWKICK`), and both clients reconnect at once | Only one client per gateway port; or `takeover = 0` in the gateway
| `Sending to: ... failed, errno: -11` repeating, `Send-Q` grows | The peer does not read (its serial line is slow or stopped, flow control) | Check the peer and its serial line
| `no acknowledgement for N seconds, close connection`, then a reconnect | The peer did not acknowledge the data (or answer the zero window probes) for `p_ser2net_tmo` seconds; an idle connection is checked by keepalive the same way | See [Data does not pass](#data-does-not-pass)
| No error, but the connection is long dead | Only with `p_ser2net_tmo=0`: then the TCP defaults apply, and a dead peer is noticed only when a send fails (about 15 minutes) | Leave `p_ser2net_tmo` at its default (15)

The address `0.0.0.0` is refused in client mode. There is no name resolution: give IPv4 addresses.


##	Hub mode: the listener

| Symptom | Cause | Fix
| ------ | ------ | ------
| `kernel_bind(...)->-98` (`EADDRINUSE`) every 3 s | Another program (or another device of this module) listens on the same port | `ss -tlnp 'sport = :8135'` finds it; use another port
| `kernel_bind(...)->-99` (`EADDRNOTAVAIL`) every 3 s | The address of the end-point is not on this host (yet) | Use an address of this host, or `0.0.0.0`; at boot it starts listening as soon as the address appears
| `Connection from: A replaces the current one` and the client loses its session | **One connection per device: a new connection replaces the current one.** A port scanner, a health check (a load balancer, `nc -z`, monitoring) or a second client ended the session | Let only the master connect: a firewall rule (below); disable health checks of this port
| The client connects, nothing comes | No program has the device open, or it does not read; see [Data does not pass](#data-does-not-pass) | -

A firewall rule that lets only the master `192.168.1.50` reach the hub port 8135 (nftables, in an `inet filter input` chain):
```
tcp dport 8135 ip saddr != 192.168.1.50 drop
```
or with iptables:
```
# iptables -A INPUT -p tcp --dport 8135 ! -s 192.168.1.50 -j DROP
```


##	Data does not pass

| Symptom | Cause | Fix
| ------ | ------ | ------
| `write()` returns 0, a program reports "No space left on device" (`cat`, `dd`) or loops | The 4 KiB send buffer is full: no connection (client: not connected yet; hub: no client), or the peer does not read | Look at the queue: connected? `Sending ... failed`? `ss -tni`: `Send-Q` of the connection
| `ss` shows `Send-Q` growing and not going down | The peer (the gateway) does not take the data: its serial line is slow, stopped by flow control, or the gateway is stuck | Check the gateway and its line
| `ss` shows `Recv-Q` not 0 on the driver's socket | The program does not read the device: the 4 KiB receive buffer is full and the driver stopped taking data from the socket | Make the program read; check it has the device open
| Data sent before the program opened the device are lost | `open()` drops what was left in both buffers | By design: a new session starts clean
| A transfer stops in the middle for seconds or for good on a NaPi (or another Rockchip board with the GMAC Ethernet, `stmmac`); `ss -tni` shows `Send-Q` full and `backoff:` growing; with `p_ser2net_tmo` the queue says `no acknowledgement for 15 seconds, close connection` and the device reconnects | The network card computes a wrong TCP checksum for a frame now and then: the peer drops it and every retransmission (`ethtool -S end0 \| grep mmc_rx_tcp_err` grows on the RECEIVING board) | Install `contrib/98-napi-gmac-txcsum.rules` into `/etc/udev/rules.d/` and reboot, or now: `ethtool -K end0 tx off`
| The queue says `no acknowledgement for N seconds, close connection` | The peer did not acknowledge the data (or answer the zero window probes) for `p_ser2net_tmo` seconds: it is gone, the network is cut, or the NIC problem above; the data in flight are lost | Check the peer and the path; a peer that is only slow is not dropped
| Old data arrive at the peer after a reconnect | The data written while the connection was down stay in the buffer (up to 4 KiB) and go to the next connection (client: after the reconnect; hub: to the next client) | Reopen the device to drop them, or handle it in the protocol
| The program does not notice that the connection is lost | The device does not report the state of the connection: no end-of-file, no error, no `POLLHUP` | Use timeouts in the program (any Modbus master does)
| Speed/parity set by the program has no effect | The line settings are kept but not applied: the far end (the gateway's `serials` record) decides them | Configure the line at the gateway


##	Unload

| Symptom | Cause | Fix
| ------ | ------ | ------
| `rmmod`: `Module serial2net is in use` | A program has a `/dev/ser2netNN` open | `fuser -v /dev/ser2net0*`, stop it
| `rmmod` takes several seconds | Each worker finishes its current connect or send first: usually up to 5 seconds per device, at worst ~10 (a connect, then a send), the devices one after another | Wait
| `rmmod`: in use, though no `/dev/ser2netNN` is open | A reader of `/dev/ser2net` (`tail -f /dev/ser2net`) holds the module | Stop it


##	How a device behaves

This is what the driver does, so that you can tell a fault from the design.

- **Open.** One process at a time (`EBUSY` for a second one; a child after `fork()` shares the open file, that is fine). Open drops
  the data left from the previous use in both directions; close drops what was written but has not yet gone to the TCP socket. Open does not wait for the connection.
- **write()** copies as much as fits into the 4 KiB send buffer and returns that count; it never waits. A full buffer: it returns 0
  (not `EAGAIN`). The data of one `write()` usually go to the network as one send, but that is not guaranteed.
- **read()** waits until data come (also with `O_NONBLOCK`: the flag is not looked at), then returns what is in the buffer, at most the
  count asked. It can also return 0: on a signal (`Ctrl-C`, a timer), and rarely without a cause after the previous read took all the
  data. A program should treat 0 as "nothing now", not as the end of the port.
- **poll()/select()**: readable (`POLLIN`) when data are in the receive buffer, writable (`POLLOUT`) when the send buffer has room. A
  wait for readable is woken when data come. A wait for writable on a full buffer is **not** woken when the buffer gets room (a known
  limitation): the program finds out only at its poll timeout or when data come.
- **ioctl()**: `TCGETS` returns the termios the program set last (all zeros before the first `TCSETS`; `stty` then shows speed 0),
  `TCSETS`/`TCSETSW`/`TCSETSF` keep it and change nothing on the line, `TIOCMGET` returns no modem lines. Every other request
  (`TIOCMSET`, `TCFLSH`, `TCSBRK` - a BREAK, `FIONREAD`/`TIOCINQ`, `TIOCSSERIAL`, ...) does nothing and returns success: a BREAK is
  not sent, a flush does not flush, and the "bytes waiting" count (pyserial `in_waiting`) is not filled in.
- **close()** drops what was written but has not yet gone to the TCP socket (what is already in the socket is still sent). A
  program that writes and closes at once may lose its last write. The connection stays up after the close.
- **The connection** belongs to the driver: it is made at the load and lives with the module, not with the program. One TCP
  connection per device; TCP_NODELAY is on.
