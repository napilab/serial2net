#	SER2NET - Integration

`serial2net` turns a TCP connection into a local device `/dev/ser2netNN`. This page shows where it sits next to our gateways
and how the usual serial programs use it. Install and load the module first ([INSTALL.md](INSTALL.md)).


##	Topologies

###	Client mode (default): the program is here, the serial line is on another board

The gateway on the board with the serial line is a TCP server; `serial2net` connects to it.
```
     host A (the program)                              board B (the serial line)
 +------------------------------+               +--------------------------------+
 |  mbpoll / minicom / pyserial |               |  mbusgw-t2r or net2serial      |
 |          | read/write        |      TCP      |  RAW listener TCP:0.0.0.0:4001 |
 |   /dev/ser2net00 ============+===============+==> target /dev/ttyUSB1 -------+---- RS-485 bus
 |   serial2net.ko              |  A -> B:4001  |                                |     (devices)
 +------------------------------+               +--------------------------------+

 options serial2net p_ser2net_max=1 p_ser2net_peer=<B>:4001
```
Several lines: one device and one end-point per line, in order:
`p_ser2net_max=2 p_ser2net_peer=<B>:4001,<B>:4002` gives `/dev/ser2net00` -> B:4001, `/dev/ser2net01` -> B:4002.

###	Hub mode: the program is here, the far end connects to us

`serial2net` is the TCP server; something on the network connects to it as a client (a virtual COM port driver of a PC set as a
TCP client, a device server that dials out, a test with `nc`).
```
     remote client                                     this board (the program)
 +------------------------------+               +--------------------------------+
 |  TCP client                  |      TCP      |  serial2net.ko                 |
 |  (connects to <board>:8135)  +===============+==> listens 0.0.0.0:8135        |
 +------------------------------+               |     /dev/ser2net00             |
                                                |          | read/write          |
                                                |    the program                 |
                                                +--------------------------------+

 options serial2net p_ser2net_max=1 p_ser2net_hub=1 p_ser2net_peer=0.0.0.0:8135
```
One connection per device, and a **new connection replaces the current one**: protect the port with a firewall
([TROUBLESHOOTING.md](TROUBLESHOOTING.md#hub-mode-the-listener)). Hub mode is for all the devices of the module at once.

The gateways `mbusgw-t2r` and `net2serial` are servers themselves: use the **client** mode with them.


##	With the mbusgw-t2r gateway (RAW listener)

On the gateway board, a RAW listener relays the octets as they are between one TCP client and the serial line
(see the `mbusgw-t2r` README, "RAW (transparent) mode"):
```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1";}
);
serials = (
	{device = "/dev/ttyUSB1"; chars = "19200, 8, E, 1"; flow = "NONE"; iotmo = 1000;}
);
```
On the host with the program:
```
options serial2net p_ser2net_max=1 p_ser2net_peer=<gateway address>:4001
```
What to keep in mind:

- The speed, the parity and the stop bits come from the `serials` record of the gateway. What the program sets on `/dev/ser2net00`
  is not transported.
- A RAW listener serves one client. Its default is `takeover = 1`: a new client kicks the current one (`RAWKICK`). `serial2net`
  reconnects by itself within a few seconds, so with a second auto-reconnecting client on the same port the two kick each other in
  turns. Keep one client per port, or set `takeover = 0` (a second client is refused, `RAWBUSY`).
- The serial line of a RAW listener cannot be used by another listener of the gateway.
- A BREAK cannot go through a RAW stream (and `serial2net` does not send one): use `mbus-ctl SEND BREAK` on the gateway.
- The connection is up from the module load, also when no program has the device open: the gateway shows it as a connected client.

##	With the net2serial gateway

The same picture: a RAW listener on the board with the serial line (see the `net2serial` README), `serial2net` connects to it.
```
listeners = (
	{bind = "TCP:0.0.0.0:4001"; mode = "RAW"; target = "/dev/ttyUSB1";}
);
```
Differences from `mbusgw-t2r`: the default is `takeover = 0`, so while `serial2net` is connected, another client is refused
(`RAWBUSY`), and `serial2net` is refused while another client is connected (in the driver's queue: `Connected to` then
`close connection`, every few seconds). `n2s-ctl SHOW CONNECTIONS` shows who holds the port. Use a RAW listener, not TELNET:
`serial2net` does not speak Telnet.


##	Programs

Give the device name instead of a serial port. A program which uses the line settings works, but the settings have no effect;
the far end decides them. Details of what the device does: [TROUBLESHOOTING.md](TROUBLESHOOTING.md#how-a-device-behaves).

**mbpoll** (Modbus RTU master): read two holding registers from slave 1:
```
$ mbpoll -m rtu -a 1 -b 19200 -P even -t 4 -r 1 -c 2 /dev/ser2net00
```
`-b` and `-P` do not matter here: the gateway's `serials` record decides the line.

**minicom**:
```
$ minicom -D /dev/ser2net00
```
The modem lines show as off (the device has none); the port settings in the minicom menu do not change the line.

**pyserial**:
```python
import serial
port = serial.Serial("/dev/ser2net00", 19200, timeout=1.0)
port.write(b"\x01\x03\x00\x00\x00\x02\xc4\x0b")
reply = port.read(9)		# waits up to <timeout> for 9 octets
port.close()
```
- Use `read(n)` with a `timeout`; `in_waiting` is always 0 (the device does not answer the "bytes waiting" request).
- `reset_input_buffer()`, `send_break()`, the RTS/DTR setters do nothing and do not fail.
- pyserial waits for the port to become writable after a write. If a write fills the 4 KiB send buffer, that wait ends only
  when data come from the far end or `write_timeout` runs out (`SerialTimeoutException`): the device does not wake a writer when
  room appears. Keep each write well under 4 KiB and read the answer before the next request, as a Modbus master does anyway.

**A quick test without a gateway** (client mode against a local listener, `nc` of the `netcat-openbsd` package):
```
$ nc -l 127.0.0.1 9000			# terminal 1: a TCP server; the driver connects within 3 seconds
# modprobe serial2net p_ser2net_peer=127.0.0.1:9000
# cat /dev/ser2net00			# terminal 2: type a line in terminal 1, it appears here; then Ctrl-C
# (echo hello; sleep 1) > /dev/ser2net00	# terminal 2: "hello" appears in terminal 1 (the sleep keeps the device open:
					#   a close drops what has not yet gone to the network)
```
(Not both at once: the device takes one process at a time.)
