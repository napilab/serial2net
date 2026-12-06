#define	__MODULE__	"SER2NET"
#define	__IDENT__	"X.01-02"
#define	__REV__		"01.02.00"

/*
**++
**
**  FACILITY: A yet another Linux driver to pass serial-like port over network
**
**  ENVIRONMENT: Linux kernel
**
**  ABSTRACT: This is a trivial Linux driver which implements serial-like devices and passes all their I/O as-is
**	over a TCP connection to a remote "server", like the StarLet MODBUS TCP-to-RTU gateway (RAW listener) or
**	the StarLet NET-to-SERIAL gateway. In the hub mode the driver is the server: it listens and takes the connection.
**
**  DESCRIPTION: The module: the parameters, the control device /dev/ser2net (a queue of the driver's messages),
**	the devices /dev/ser2net00 .. /dev/ser2netNN and one network worker thread per device.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  13-JAN-2026
**
**
**  USAGE:
**
**	# insmod ./serial2net.ko [p1=<value>] [p2=<value>] ...
**
**		p_ser2net_max=<number>	-	A number of serial devices (1-32, default 1), p_ser2net_max=4 will create
**						/dev/ser2net00 ... /dev/ser2net03
**		p_ser2net_trace=<0|1>	-	Print the parameters at load time to the kernel log (default 1)
**		p_ser2net_peer=<list>	-	A comma-separated list of <IPv4>:<port> end-points, no spaces, one per device
**						in the order of the devices, at most p_ser2net_max of them:
**						"host1:port1,host2:port2,host3:port3"
**							/dev/ser2net00 ---- host1:port1
**								...
**							/dev/ser2net02 ---- host3:port3
**
**		p_ser2net_tmo=<seconds>	-	Dead connection detection (a watchdog on unacknowledged data, keepalive),
**						0-3600, default 15, 0 - the TCP defaults
**		p_ser2net_hub=<0|1>	-	Switch driver to Hub\Server mode, in this case <p_ser2net_peer> defines local
**						end-points (TCP-listeners) to accept remote connections (0.0.0.0:<port> - all
**						interfaces). One connection per device, a new connection replaces the current one.
**
**  EXAMPLE:
**
**	# insmod ./serial2net.ko p_ser2net_max=2 p_ser2net_peer="127.0.0.1:8135,172.16.1.1:502"
**	# dmesg
**	[186795.162045] [ 0xa4f3 SER2NET\s_module_init:...] SER2NET Rev: X.01-02 Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), ...
**	[186795.168464] [ 0xa4f3 SER2NET\s_ser2net_ctxs_init:...] Created ser2net context for <ser2net00>, ser2net: ..., task: ...
**	[186795.170852] [ 0xa4f3 SER2NET\s_ser2net_ctxs_init:...] Created ser2net context for <ser2net01>, ser2net: ..., task: ...
**	[186795.173829] [ 0xa4f3 SER2NET\s_module_init:...] 2 contexts is initialized
**
**	# cat /dev/ser2net
**	[186795.000452] [0xa4f6 #00000002 SER2NET\s_network_proc:...] <ser2net00>: Remote link: 127.0.0.1:8135 --- worker thread is started
**	[186795.000452] [0xa4f6 #00000004 SER2NET\s_network_proc:...] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
**	[186795.000455] [0xa4f6 #00000005 SER2NET\s_network_proc:...] <ser2net00>: kernel_connect(127.0.0.1:8135)->-111, retry after 3 seconds ...
**
**
**  MODIFICATION HISTORY:
**
**	27-JAN-2026	RRL	X.00-03: Added Hub\Server mode support (p_ser2net_hub)
**
**	25-MAR-2026	RRL	X.00-04: Refactoring of IO Buffers
**
**	27-MAR-2026	RRL	X.00-05: Fixed of lost of events
**
**	30-MAR-2026	RRL	X.00-06: Fixed of lost of events on incoming data
**
**	 1-APR-2026	RRL	X.00-06ECO1: Fixed segmentation fault on "tail -f /dev/ser2net"
**
**	 2-APR-2026	RRL	X.00-07: Fixed CPU consuming and losing of I/O events.
**				X.00-08: Performance improved version: eliminate using atomics.
**
**	 3-NOV-2026	RRL	X.00-08ECO1: Fixed a stall of the receive path (a full ring looked empty in poll/read, no poll_wait(),
**				the reader did not wake the network worker, OLD sequence was never updated); fixed unbounded growth
**				of the /dev/ser2net message queue when nobody reads it (LOGENT$MAX_NR) - OOM on a long transfer;
**				kernel 7.x: kernel_connect()/kernel_bind() take struct sockaddr_unsized; Makefile: obj-m without "./".
**
**	 5-DEC-2026	DMN	X.00-08ECO2: s_serial_open(): the device name was compared by memcmp() over SER2NET$SZ_DEVNAME octets,
**				i.e. with the garbage after the NUL in the dentry name - "Device has not been found" at random, use strncmp();
**				a frame that crosses the end of the <ser2net> ring was sent by two kernel_sendmsg() calls, the second one
**				was held by the TCP autocorking until TX completion of the first (stmmac: up to 5 ms) - a gap in the middle
**				of the frame on the serial line (RS-485 echo collides, Modbus RTU frame breaks): s_serial_write() now copies
**				the whole user buffer (two pieces on the wrap), the worker sends both pieces by one kernel_sendmsg().
**
**	 6-DEC-2026	RRL	X.01-01: The hub mode (p_ser2net_hub) did not work at all: s_network_hub_proc() was never started,
**				SER2NET$M_NET_HUB was never set (SER2NET$M_NET_HUB & 1 == 0), the I/O went through the listening socket
**				instead of the accepted one, the blocking kernel_accept() hung rmmod. s_network_hub_proc() is removed,
**				s_network_proc() serves both modes: the hub mode keeps one listener (SO_REUSEADDR) until the worker
**				is stopped, takes a connection by a non-blocking accept, a new connection replaces the current one;
**				the data I/O (and the ECO2 fix) is common. The hub mode accepts 0.0.0.0 (all interfaces).
**				The worker's waits and pauses end at once on kthread_stop(); send and connect have a 5 s timeout
**				(SER2NET$K_SNDTMO): a peer that does not read or a dead host keeps rmmod up to ~10 s per device (a connect, then a send), the devices one by one.
**				A fatal send error closes the connection (was: a busy loop on a dead socket). Our sockets get their
**				callback back before release (sk_callback_lock). No $PUTMSG in the softirq callback (GFP_KERNEL,
**				spinlock without BH). A peer address is parsed by in4_pton(): a typo is an error, not 0.0.0.0.
**				The rings are not reset under the worker: open and close drop the old data by the consumer of each
**				ring (s_ser2net_drop() asks the worker for <ser2net>), also while there is no connection. A nano refactoring (one l_iov[], CHUNK names) of the I/O.
**				Crash fixes: s_open_close_mutex was never initialized (DEFINE_MUTEX); p_ser2net_max/peer/hub were
**				writable in sysfs (rmmod then walked contexts never created) - read-only now; /dev/ser2net did not
**				hold the module (.owner); a failed load left devices and running workers behind - removed now
**				(s_ser2net_ctxs_shut()). Load-time checks: p_ser2net_max 1-32 (33 wrote past s_ser2net_ctxs[]),
**				not more end-points than devices, port 1-65535.
**				p_ser2net_tmo (default 15 s): a connection whose data are not acknowledged (or whose zero window probes
**				are not answered) that long - a dead peer, or the RK3308 GMAC that sends a frame with a bad TCP checksum
**				on every retransmission, the stall seen on NAPI-C - is dropped and set up again (s_network_stalled(),
**				the worker watches <snd_una>; with a closed window: two zero window probes in a row unanswered);
**				keepalive for an idle one. A pause of 1 s also after the peer closes or a receive error (no tight reconnect loop). Not TCP_USER_TIMEOUT: the kernel applies it
**				to the zero window probes too, a live peer slower than the writer (mbusgw-t2r RAW on a 115200 line,
**				64 KB writes) was dropped after 15 s and the ~256 KB in the send queue were lost.
**				The I/O rings (serial2net.h): s_iobuf_getdata()/s_iobuf_getfree() read the counter of the other side
**				twice (volatile), when it wrapped in between the length came out negative - an Oops in memcpy under
**				kernel_sendmsg() (a fast echo on NAPI-C), and s_serial_write() could copy past the ring; <fl_full> was
**				written by both sides, a full ring could look empty (4 KB lost). Now free-running <head>/<tail> with
**				acquire/release, no flag; the worker takes both pieces of a wrap from one look (s_iobuf_getdata2()).
**
**	 7-DEC-2026	RRL	X.01-02 / REV: 01.02.00 - The messages of the load-time checks (X.01-01) name the bad value
**				(the end-point and its port); fewer end-points in p_ser2net_peer than devices is a warning.
**				A style pass, no other change of the behavior: a routine header for every routine; the dead code is
**				removed (the #if 1/#if 0 blocks, the commented-out lines, the never used s_default_termios, the
**				$TRACE-less variant of the macros and its #pragma message, the unused $SHOW_* macros, the duplicated
**				and the unused includes); s_logent_cache, s_logent_list_lock and s_ser2net$ctl_ops are static as their
**				prefix says; $PUTMSG formats are checked by the compiler (__printf), %ld for size_t is %zu;
**				MODULE_PARM_DESC() named parameters that do not exist (p_serial2net_*), so "modinfo" showed no
**				description of the real ones, and the texts did not match the code; MODULE_VERSION(); typos.
**
**--
*/
#include	<linux/init.h>
#include	<linux/module.h>
#include	<linux/kernel.h>
#include	<linux/kthread.h>
#include	<linux/cdev.h>
#include	<linux/device.h>
#include	<linux/uaccess.h>
#include	<linux/mutex.h>
#include	<linux/wait.h>
#include	<linux/poll.h>
#include	<linux/ioctl.h>
#include	<linux/errno.h>
#include	<linux/list.h>
#include	<linux/miscdevice.h>
#include	<linux/net.h>
#include	<linux/in.h>
#include	<linux/inet.h>
#include	<linux/socket.h>
#include	<linux/slab.h>
#include	<linux/mempool.h>
#include	<linux/spinlock.h>
#include	<linux/tcp.h>
#include	<linux/sockptr.h>
#include	<net/tcp.h>
#include	<linux/termios.h>
#include	<linux/tty.h>

#define		__SER2NET_KERNEL
#include	"serial2net.h"



MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("A yet another driver to pass serial I/O over network");
MODULE_VERSION(__IDENT__);

static const char s_author_desc [] =  "Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), zator@yandex.ru";
MODULE_AUTHOR("Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), zator@yandex.ru");


/*
 * The module parameters: the names (p_*) are the user interface of insmod/modprobe, they are not renamed
 */
static int p_ser2net_trace = 1;
module_param( p_ser2net_trace, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(p_ser2net_trace, "Print the parameters to the kernel log at load time (0 = Disabled, [1] = Enabled)");

static int p_ser2net_max = 1;
module_param( p_ser2net_max, int, S_IRUGO);						/* Read-only: the tables are built at load */
MODULE_PARM_DESC(p_ser2net_max, "A number of serial devices /dev/ser2net00.. (1-32, [1])");


static int p_ser2net_peer_nr = 0;							/* A number of array's elements */
static char *p_ser2net_peer[SER2NET$K_MAXDEV];
module_param_array(p_ser2net_peer, charp, &p_ser2net_peer_nr,  S_IRUGO);	/* Comma separated list of IP:port pairs */
MODULE_PARM_DESC(p_ser2net_peer, "A comma-separated list of <IPv4>:<port> end-points, one per device (eg: 127.0.0.1:8135,172.16.1.1:502)");


static int p_ser2net_tmo = SER2NET$K_DEFTMO;
module_param( p_ser2net_tmo, int, S_IRUGO);
MODULE_PARM_DESC(p_ser2net_tmo, "Seconds without an acknowledgement or keepalive answer before a connection is dropped and set up again (0 = TCP defaults)");

static int p_ser2net_hub = 0;
module_param( p_ser2net_hub, int, S_IRUGO);						/* Read-only: the tables are built at load */
MODULE_PARM_DESC(p_ser2net_hub, "Hub\\Server mode: listen on the end-points of p_ser2net_peer ([0] = Disabled, 1 = Enabled)");



/*
 * The messages of the module:
 *	$TRACE	- printk(KERN_DEBUG), only if p_ser2net_trace is not zero
 *	$LOG	- printk() with the given level
 *	$PUTMSG	- a message into the queue of /dev/ser2net (see s_ser2net$ctl_putmsg())
 */
#define $TRACE(fmt, ...)	do { if (p_ser2net_trace) printk(KERN_DEBUG  "[ %#x " __MODULE__ "\\%s:%d] " fmt "\n", current->tgid, __FUNCTION__,  __LINE__ , ## __VA_ARGS__); } while (0)
#define $LOG(lvl, fmt, ...)	do { printk(lvl  "[ %#x " __MODULE__ "\\%s:%d] " fmt "\n", current->tgid, __FUNCTION__,  __LINE__ , ## __VA_ARGS__); } while (0)
#define $PUTMSG(fmt, ...)	s_ser2net$ctl_putmsg(fmt "\n", __FUNCTION__,  __LINE__ , ## __VA_ARGS__)

#define $SHOW_PARM(name, value, format) $TRACE(__MODULE__ " : " #name " = " format, (value))
#define $SHOW_INT(var)			$SHOW_PARM(var, ((int) var), "%d")



static SER2NET$CTX	s_ser2net_ctxs [ SER2NET$K_MAXDEV ] = {0};			/* Global table for SERIAL2NET contexts */
static struct class	*s_class;

#define	SER2NET$K_CTLDEV	"ser2net"						/* Pseudo-device with the message queue */
static struct miscdevice s_ser2net$ctl;							/* --//-- */




/* /dev/ser2net: the queue of the driver's messages
 * ------------------------------------------------------------------------------------------------------------------------------------------------------
 */
#define		LOGENT$SZ_MSG		256						/* The maximum of a message, octets */
#define		LOGENT$SZ_DEFENT_NR	132						/* The minimum of the preallocated entries of the pool */
#define		LOGENT$MAX_NR		4096						/* The maximum of the messages in the queue */
static LIST_HEAD(s_logent_list);							/* A list of log messages */
static atomic64_t	s_logent_list_nr;						/* A number of entries in the <s_logent_list> */
static DEFINE_SPINLOCK(s_logent_list_lock);						/* A spinlock to coordinate access to the <s_logent_list> */


typedef struct	logent_t {
	struct list_head	link;
	struct timespec64	ts;
			int	len;
			char	text[LOGENT$SZ_MSG + 8];
} LOGENT;

static struct kmem_cache	*s_logent_cache;
static mempool_t	*s_logent_pool;


/*
 *   DESCRIPTION: Create a SLAB cache for the LOGENT entries and a memory pool over it
 *
 *   INPUTS:
 *	a_defent_nr:	A minimum number of preallocated entries of the pool
 *	a_entsz:	A size of the memory chunk for a LOGENT
 *
 *   OUTPUTS:
 *	NONE
 *
 *   IMPLICIT OUTPUTS:
 *	s_logent_cache
 *	s_logent_pool
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	-ENOMEM
 */
static int	s_cre_logent_slab	(
				int	a_defent_nr,
				size_t	a_entsz
					)
{
	if ( !(s_logent_cache = kmem_cache_create( "LOG Msgs", a_entsz, 0, SLAB_HWCACHE_ALIGN | SLAB_CONSISTENCY_CHECKS, NULL)) )
		{
		$LOG(KERN_ERR, "kmem_cache_create() failed");
		return	-ENOMEM;
		}

	if ( !(s_logent_pool =  mempool_create_slab_pool( a_defent_nr, s_logent_cache)) )
		{
		kmem_cache_destroy(s_logent_cache);

		$LOG(KERN_ERR, "mempool_create_slab_pool() failed");
		return	-ENOMEM;
		}

	return	0;
}

/*
 *   DESCRIPTION: Free the messages left in the queue, delete the memory pool and the SLAB cache
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	s_logent_list
 *	s_logent_cache
 *	s_logent_pool
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void	s_del_logent_slab	(void)
{
LOGENT	*l_logent, *l_tmp;

	list_for_each_entry_safe(l_logent, l_tmp, &s_logent_list, link)
		{
		list_del(&l_logent->link);
		kmem_cache_free(s_logent_cache, l_logent);
		}


	mempool_destroy(s_logent_pool);
	kmem_cache_destroy(s_logent_cache);
}

/*
 *   DESCRIPTION: Get a zeroed memory chunk from the SLAB cache for a new LOGENT, initialize its link field
 *
 *   INPUTS:
 *	NONE
 *
 *   OUTPUTS:
 *	a_logent:	A new LOGENT
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	-ENOMEM
 */
static inline int	s_get_logent (
			LOGENT		**a_logent
			)
{
	if ( !(*a_logent = kmem_cache_zalloc(s_logent_cache, GFP_KERNEL)) )
		{
		$LOG(KERN_ERR, "Error allocation memory for LOGENT");
		return	-ENOMEM;
		}

	INIT_LIST_HEAD(&(*a_logent)->link);

	return	0;
}

/*
 *   DESCRIPTION: Return the memory chunk of a LOGENT to the SLAB cache
 *
 *   INPUTS:
 *	a_logent:	A LOGENT to be released
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static inline void	s_free_logent (
		LOGENT		*a_logent
			)
{
	kmem_cache_free(s_logent_cache, a_logent);
}

/*
 *  DESCRIPTION: Put a formatted message at the tail of the queue of /dev/ser2net: allocate an entry, put the prefix
 *	(a timestamp, the PID, a sequence number, the routine and the line) and the message into its text area.
 *	When the queue already holds LOGENT$MAX_NR messages (nobody reads it), the new message is dropped.
 *	Process context only (GFP_KERNEL, a spinlock without disabling BH).
 *
 *	An example of message:
 *	[186795.000455] [0xa4f6 #00000005 SER2NET\s_network_proc:1036] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
 *
 *  INPUTS:
 *	a_fmt:		A printk-like format of the message
 *	a_func:		The name of the calling routine
 *	a_line:		The line of the call
 *	...:		The arguments of <a_fmt>
 *
 *  OUTPUTS:
 *	NONE
 *
 *  IMPLICIT OUTPUTS:
 *	s_logent_list
 *	s_logent_list_nr
 *
 *  RETURNS:
 *	NONE
 */
static __printf(1, 4) void	s_ser2net$ctl_putmsg(
		const char	*a_fmt,
		const char	*a_func,
			int	a_line,
			...
			)
{
int	l_rc;
va_list l_arglist;
LOGENT	*l_logent;
const char	l_lfmt [] = {"[%05lld.%06ld] [%#4x #%08llx " __MODULE__ "\\%s:%d] "};
static	atomic64_t	l_seq;


	if ( atomic64_read(&s_logent_list_nr) >= LOGENT$MAX_NR )		/* Nobody reads /dev/ser2net: do not eat all the memory */
		return;

	if ( (l_rc = s_get_logent(&l_logent)) )					/* Get free entry for log message */
		return;

	ktime_get_ts64(&l_logent->ts);						/* Get timestamp for message */
	atomic64_add(1, &l_seq);						/* Get sequence of message */


	/*
	 * <l_seq> (atomic64_t, a structure of one 64-bit counter) is given to %llx as it is: silence -Wformat for it
	 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
	l_logent->len  = scnprintf(l_logent->text, LOGENT$SZ_MSG, l_lfmt, l_logent->ts.tv_sec, l_logent->ts.tv_nsec/(1024*1024),
					current->tgid, l_seq, a_func, a_line);

#pragma GCC diagnostic pop

	l_logent->len = min(l_logent->len, LOGENT$SZ_MSG);

	/* Format a variable part of the message */
	va_start (l_arglist, a_line);
	l_logent->len  += vscnprintf(l_logent->text + l_logent->len, LOGENT$SZ_MSG - l_logent->len, a_fmt, l_arglist);
	va_end (l_arglist);

	l_logent->len = min(l_logent->len, LOGENT$SZ_MSG);

	spin_lock(&s_logent_list_lock);
	atomic64_add(1, &s_logent_list_nr);
	list_add_tail(&l_logent->link, &s_logent_list);
	spin_unlock(&s_logent_list_lock);

	return;
}

/*
 *   DESCRIPTION: open() of /dev/ser2net: nothing to do
 *
 *   INPUTS:
 *	a_inode:	The inode of the device
 *	a_filp:		The file
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0
 */
static	int s_ser2net$ctl_open (
		struct inode	*a_inode,
		struct file	*a_filp
			)
{
	return	0;
}

/*
 *   DESCRIPTION: close() of /dev/ser2net: nothing to do
 *
 *   INPUTS:
 *	a_inode:	The inode of the device
 *	a_filp:		The file
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0
 */
static	int s_ser2net$ctl_release (
		struct inode	*a_inode,
		struct file	*a_filp
			)
{
	return	0;
}


/*
 *   DESCRIPTION: read() of /dev/ser2net: take the first message from the queue (the message is removed from the queue).
 *	One message per call. The file position is set to the length of the message returned; a call whose room left
 *	(<a_outsz> - *<a_loff>) is less than LOGENT$SZ_MSG returns an end-of-file and the position starts from 0 again.
 *
 *   INPUTS:
 *	a_filp:		The file
 *	a_outbuf:	A user buffer for the message
 *	a_outsz:	The size of the buffer, at least LOGENT$SZ_MSG
 *	a_loff:		The file position
 *
 *   OUTPUTS:
 *	a_outbuf:	The message, not NUL-terminated, it ends with a new line
 *	a_loff:		The new file position
 *
 *   RETURNS:
 *	> 0:		The length of the message
 *	0:		The queue is empty, or end-of-file (see above)
 *	-ENOMEM:	The buffer is smaller than LOGENT$SZ_MSG
 *	-ENOSPC:	copy_to_user() failed, the message is lost
 */
static	ssize_t s_ser2net$ctl_read (
		struct file	*a_filp,
		char __user	*a_outbuf,
			size_t	a_outsz,
			loff_t	*a_loff
			)
{
LOGENT	*l_logent;
int	l_rc, l_len;
char	l_buf[LOGENT$SZ_MSG + 32];


	if ( a_outsz  < LOGENT$SZ_MSG )
		return	-ENOMEM;

	if ( (a_outsz - *a_loff) < LOGENT$SZ_MSG )
		return	(*a_loff = 0);						/* End-of-file */

	spin_lock(&s_logent_list_lock);

	if ( list_empty(&s_logent_list) )
		return	spin_unlock(&s_logent_list_lock),
			0;							/* Nothing to do */


	l_logent = list_first_entry(&s_logent_list,  LOGENT, link);
	l_len = l_logent->len;
	l_rc = 0;

	if ( (a_outsz - *a_loff) >= l_len )
		{
		atomic64_sub(1, &s_logent_list_nr);
		list_del(&l_logent->link);
		}
	else	l_rc = -ENOBUFS;


	spin_unlock(&s_logent_list_lock);

	if ( l_rc >= 0 )
		{
		/*
		 * Copy the message to a local buffer first, then to the user: with a hardened usercopy kernel a copy
		 * straight from the SLAB object was refused ("usercopy: Kernel memory exposure attempt detected ...")
		 */
		memcpy(l_buf, l_logent->text, l_len);
		if ( (l_rc = copy_to_user(a_outbuf, l_buf, l_len)) )
			l_rc = -ENOSPC;
		else	(*a_loff = (l_rc = l_len) );				/* Adjust offset and set return value to length of data */

		s_free_logent(l_logent);
		}

	return	l_rc;
}


/*
 *   DESCRIPTION: ioctl() of /dev/ser2net: no control request is implemented (see SER2NET$K_CTL_* in serial2net.h)
 *
 *   INPUTS:
 *	a_fp:		The file
 *	a_cmd:		The request code
 *	a_arg:		The argument of the request
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	-EOPNOTSUPP
 */
static long	s_ser2net$ctl_ioctl(
		struct file *	a_fp,
		unsigned int	a_cmd,
		unsigned long	a_arg
			)
{
	return	-EOPNOTSUPP;
}


/*
 *   DESCRIPTION: write() of /dev/ser2net: not supported
 *
 *   INPUTS:
 *	a_filp:		The file
 *	a_buf:		A user buffer
 *	a_size:		Its size
 *	a_loff:		The file position
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	-ENOTSUPP
 */
static	ssize_t s_ser2net$ctl_write (
		struct file	*a_filp,
	const char __user	*a_buf,
		size_t		a_size,
		loff_t		*a_loff
			)
{
	return	-ENOTSUPP;
}

/*
 *   DESCRIPTION: poll() of /dev/ser2net: tell if there is a message in the queue
 *
 *   INPUTS:
 *	a_filp:		The file
 *	a_ptbl:		The poll table
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	POLLIN:		There is a message
 *	0:		The queue is empty
 */
static	__poll_t s_ser2net$ctl_poll (
		struct file		*a_filp,
		struct poll_table_struct *a_ptbl
			)
{
int	l_rc;

	spin_lock(&s_logent_list_lock);
	l_rc = list_empty(&s_logent_list);
	spin_unlock(&s_logent_list_lock);

	return l_rc ? 0 : POLLIN;
}


/*
 * The file operations of /dev/ser2net: "cat /dev/ser2net" takes the messages of the driver
 */
static const struct file_operations	s_ser2net$ctl_ops =
{
		.owner	= THIS_MODULE,					/* An open /dev/ser2net holds the module */
	.unlocked_ioctl = s_ser2net$ctl_ioctl,
		.open	= s_ser2net$ctl_open,
		.release= s_ser2net$ctl_release,
		.poll	= s_ser2net$ctl_poll,
		.read	= s_ser2net$ctl_read,
		.write	= s_ser2net$ctl_write
};


/*
 *   DESCRIPTION: Create the message queue and register /dev/ser2net (a misc device)
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT OUTPUTS:
 *	s_ser2net$ctl
 *	s_logent_cache
 *	s_logent_pool
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	<errno>
 */
static  int s_ser2net$ctl_init (void)
{
int	l_rc;

	if ( (l_rc = s_cre_logent_slab(LOGENT$SZ_DEFENT_NR, sizeof(LOGENT))))
		return	l_rc;


	s_ser2net$ctl.minor = MISC_DYNAMIC_MINOR;
	s_ser2net$ctl.name = SER2NET$K_CTLDEV;
	s_ser2net$ctl.fops = &s_ser2net$ctl_ops;

	if ( (l_rc  = misc_register(&s_ser2net$ctl)) )
		{
		$LOG(KERN_ERR, "Registering 'misc' device failed (name=%s, minor=%d)->%d",
			s_ser2net$ctl.name, s_ser2net$ctl.minor, l_rc);

		s_del_logent_slab();
		return	l_rc;
		}

	$PUTMSG("Control device is initialized");

	return	0;
}

/*
 *   DESCRIPTION: Deregister /dev/ser2net, free the message queue
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	s_ser2net$ctl
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0
 */
static  int s_ser2net$ctl_shut (void)
{
	misc_deregister(&s_ser2net$ctl);
	s_del_logent_slab();

	return	0;
}




/*
 *   DESCRIPTION: The <sk_data_ready> callback of our sockets: data or a connection request has arrived, wake the worker.
 *	It runs in softirq context: no $PUTMSG here (it allocates by GFP_KERNEL and takes a spinlock that process context
 *	takes without disabling BH).
 *
 *   INPUTS:
 *	a_sk:		The socket, <sk_user_data> is our context
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_network_sk_data_ready (
	struct sock	*a_sk
		)
{
SER2NET$CTX	*l_ctx = a_sk->sk_user_data;

	if ( !l_ctx )
		return;

	l_ctx->skread_seq += 1;							/* Count this event */
	wake_up_interruptible_all(&l_ctx->proc_que);
}


/*
 *   DESCRIPTION: Set our callback on a socket (data socket or listener), the send timeout (a send to a peer that
 *	does not read, or a connect to a dead host, must not keep the worker from kthread_stop() for long), and the
 *	dead connection detection (keepalive: p_ser2net_tmo; the data in flight: s_network_stalled()).
 *
 *   INPUTS:
 *	a_ctx:		A context
 *	a_sock:		The socket
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_network_sock_hook (
		SER2NET$CTX	*a_ctx,
	struct socket		*a_sock
		)
{
struct sock	*l_sk = a_sock->sk;

	write_lock_bh(&l_sk->sk_callback_lock);

	if ( !a_ctx->sk_data_ready_orig && (l_sk->sk_data_ready != s_network_sk_data_ready) )
		a_ctx->sk_data_ready_orig = l_sk->sk_data_ready;			/* An accepted socket inherits ours from the listener */

	l_sk->sk_user_data = a_ctx;
	l_sk->sk_data_ready = s_network_sk_data_ready;
	write_unlock_bh(&l_sk->sk_callback_lock);

	sock_set_sndtimeo(l_sk, SER2NET$K_SNDTMO);

	/*
	 * An idle peer that does not answer keepalives ends the connection with ETIMEDOUT, the worker then sets up a
	 * new one; a connection with data in flight is watched by s_network_stalled(). No TCP_USER_TIMEOUT: the kernel
	 * applies it to the zero window probes too and kills a live peer that reads slower than we write (a serial
	 * line behind it) - the data in our send queue were lost.
	 * These routines take the socket lock: not under sk_callback_lock.
	 */
	if ( p_ser2net_tmo > 0 )
		{
		sock_set_keepalive(l_sk);
		tcp_sock_set_keepidle(l_sk, max(p_ser2net_tmo / 3, 1));
		tcp_sock_set_keepintvl(l_sk, max(p_ser2net_tmo / 9, 1));
		tcp_sock_set_keepcnt(l_sk, 3);
		}
}


/*
 *   DESCRIPTION: Give the socket its own callback back and release it: an orphaned socket that lingers in FIN_WAIT
 *	must not call into the module (or into nothing after rmmod).
 *
 *   INPUTS:
 *	a_ctx:		A context
 *	a_sock:		The socket
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_network_sock_close (
		SER2NET$CTX	*a_ctx,
	struct socket		*a_sock
		)
{
struct sock	*l_sk = a_sock->sk;

	write_lock_bh(&l_sk->sk_callback_lock);

	l_sk->sk_user_data = NULL;

	if ( a_ctx->sk_data_ready_orig )
		l_sk->sk_data_ready = a_ctx->sk_data_ready_orig;

	write_unlock_bh(&l_sk->sk_callback_lock);

	sock_release(a_sock);
}


/*
 *   DESCRIPTION: Sleep for some seconds, but wake up at once on kthread_stop()
 *
 *   INPUTS:
 *	a_ctx:		A context
 *	a_sec:		Seconds
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_network_pause (
		SER2NET$CTX	*a_ctx,
			int	a_sec
		)
{
	wait_event_interruptible_timeout(a_ctx->proc_que, kthread_should_stop(), a_sec * HZ);
}



/*
 *   DESCRIPTION: Is the connection stalled ? Data sent but not acknowledged, or a zero window probe not answered,
 *	for p_ser2net_tmo seconds: a peer that vanished, a cable pulled, a NIC that sends a frame with a bad checksum on
 *	every retransmission. The clock starts at the first check that sees no progress (with a closed window: the second unanswered probe in a row), the probes
 *	back off up to 120 s: a peer that dies then is found up to ~2 probe intervals + p_ser2net_tmo later. A peer that keeps its window closed but answers the probes is alive (a slow serial line
 *	behind it, a reader stopped by flow control): it is not a stall however long it takes. Called by the worker on
 *	every loop, the loop runs at least every ~5 s (plus a send blocked up to SER2NET$K_SNDTMO); the fields are read without the socket lock, a stale value only
 *	moves the decision to the next loop.
 *
 *   INPUTS:
 *	a_sock:		The connected socket
 *	a_wd:		The watchdog state of the worker: the socket it belongs to, <snd_una> and the time it last moved
 *
 *   OUTPUTS:
 *	a_wd:		Updated
 *
 *   RETURNS:
 *	1 - the connection is stalled, 0 - it is not (or p_ser2net_tmo is 0)
 */
static int s_network_stalled (
	struct socket		*a_sock,
	SER2NET$WATCHDOG	*a_wd
		)
{
struct sock	*l_sk = a_sock->sk;
u32	l_una = READ_ONCE(tcp_sk(l_sk)->snd_una);

	if ( p_ser2net_tmo <= 0 )
		return	0;

	/*
	 * A new socket, an acknowledgement that moved <snd_una>, or nothing in flight and less than two unanswered zero
	 * window probes in a row: progress. One lost probe (or its ACK) is not a stall: the probes back off up to 120 s
	 * while the window stays closed, the next one may come long after p_ser2net_tmo.
	 */
	if ( (a_wd->sock != a_sock) || (a_wd->una != l_una)
		|| (!READ_ONCE(tcp_sk(l_sk)->packets_out) && (READ_ONCE(inet_csk(l_sk)->icsk_probes_out) < 2)) )
		{
		a_wd->sock = a_sock;
		a_wd->una = l_una;
		a_wd->stalling = 0;

		return	0;
		}

	if ( !a_wd->stalling )							/* The clock starts when a stall is seen first */
		{
		a_wd->stalling = 1;
		a_wd->stamp = jiffies;

		return	0;
		}

	return	time_after(jiffies, a_wd->stamp + p_ser2net_tmo * HZ);
}



/*
 *   DESCRIPTION: Hub mode: create a TCP-listener on the <IP>:<port> of the context. The listener lives until the worker
 *	is stopped, a new connection request wakes the worker by s_network_sk_data_ready() (as the incoming data do).
 *
 *   INPUTS:
 *	a_ctx:		A context for serial device --- local end-point pair
 *
 *   OUTPUTS:
 *	a_lsock:	A listening socket (NULL on error)
 *
 *   RETURNS:
 *	0 or negative error code
 */
static int s_network_listen (
		SER2NET$CTX	*a_ctx,
	struct socket		**a_lsock
		)
{
struct socket *l_lsock;
int	l_rc;

	*a_lsock = NULL;

	if ( 0 > (l_rc = sock_create_kern(&init_net, AF_INET, SOCK_STREAM, IPPROTO_TCP, &l_lsock)) )
		{
		$PUTMSG("<%s>: sock_create_kern(%pI4:%d)->%d", a_ctx->devname, &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_rc);
		return	l_rc;
		}

	sock_set_reuseaddr(l_lsock->sk);						/* A restart should not wait for TIME_WAIT */

	if ( 0 > (l_rc = kernel_bind(l_lsock, (void *)&a_ctx->sk, sizeof(struct sockaddr))) )
		{
		$PUTMSG("<%s>: kernel_bind(%pI4:%d)->%d", a_ctx->devname, &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_rc);
		sock_release(l_lsock);
		return	l_rc;
		}

	if ( 0 > (l_rc = kernel_listen(l_lsock, 1)) )
		{
		$PUTMSG("<%s>: kernel_listen(%pI4:%d)->%d", a_ctx->devname, &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_rc);
		sock_release(l_lsock);
		return	l_rc;
		}

	s_network_sock_hook(a_ctx, l_lsock);						/* A connection request wakes the worker */

	$PUTMSG("<%s>: Listening on: %pI4:%d, sock: %p", a_ctx->devname, &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_lsock);

	*a_lsock = l_lsock;

	return	0;
}


/*
 *   DESCRIPTION: Hub mode: take a pending connection from the listener without blocking. A new connection replaces
 *	the current one: a remote master that has restarted leaves a half-dead connection, it must not lock the port.
 *
 *   INPUTS:
 *	a_ctx:		A context for serial device --- local end-point pair
 *	a_lsock:	A listening socket
 *	a_sock:		The current data socket (NULL - no connection)
 *
 *   OUTPUTS:
 *	a_sock:		The new data socket (unchanged if there is no new connection)
 *
 *   RETURNS:
 *	0 - a new connection has been accepted, -EAGAIN - no pending connection, or negative error code
 */
static int s_network_accept (
		SER2NET$CTX	*a_ctx,
	struct socket		*a_lsock,
	struct socket		**a_sock
		)
{
struct socket *l_sock;
struct sockaddr_in l_peer = {0};
int	l_rc;

	if ( 0 > (l_rc = kernel_accept(a_lsock, &l_sock, O_NONBLOCK)) )
		{
		if ( l_rc != -EAGAIN )
			$PUTMSG("<%s>: kernel_accept(%pI4:%d)->%d", a_ctx->devname, &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_rc);

		return	l_rc;
		}

	if ( 0 > (l_rc = kernel_getpeername(l_sock, (struct sockaddr *) &l_peer)) )
		$PUTMSG("<%s>: kernel_getpeername()->%d", a_ctx->devname, l_rc);

	if ( *a_sock )
		{
		$PUTMSG("<%s>: Connection from: %pI4:%d replaces the current one, sock: %p", a_ctx->devname,
			&l_peer.sin_addr, ntohs(l_peer.sin_port), *a_sock);

		s_network_sock_close(a_ctx, *a_sock);
		}

	tcp_sock_set_nodelay(l_sock->sk);
	s_network_sock_hook(a_ctx, l_sock);

	*a_sock = l_sock;

	$PUTMSG("<%s>: Accepted connection from: %pI4:%d on %pI4:%d, sock: %p", a_ctx->devname,
		&l_peer.sin_addr, ntohs(l_peer.sin_port), &a_ctx->sk.sin_addr, ntohs(a_ctx->sk.sin_port), l_sock);

	return	0;
}


/*
 *   DESCRIPTION: The worker thread of a device: transmit data from the <ser2net> ring to the peer, and receive data from
 *	the peer into the <net2ser> ring. Client mode: connect to the remote peer, reconnect after a failure (a failed connect
 *	is retried every 3 seconds). Hub mode (SER2NET$M_NET_HUB): listen on the local end-point, take a connection, a new
 *	connection replaces the current one. The data I/O is the same for both modes. The thread sleeps until a write(),
 *	a read() that frees space, a socket event, or 5 seconds have passed.
 *
 *   INPUTS:
 *	a_data:		A context for serial device --- end-point pair
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0
 */
static int s_network_proc (
		void	*a_data
		)
{
SER2NET$CTX	*l_ctx = (SER2NET$CTX *) a_data;
struct socket *l_sock = NULL, *l_lsock = NULL;						/* l_lsock: the listener of the hub mode */
enum {IOV$K_CHUNK1 = 0, IOV$K_CHUNK2, IOV$K_MAX};
struct kvec l_iov[IOV$K_MAX];								/* We expect two pieces of the <ser2net> ring */
int	l_iov_nr, l_hub, l_len2;
struct msghdr l_msg;
int l_rc, l_len;
SER2NET$IOBUF	*l_iobuf;
char	*l_ptr;
int	l_skread_seq, l_outdata_seq;
unsigned l_drop_seq = 0, l_drop_new, l_drop_to;
SER2NET$WATCHDOG l_wd = {0};

	l_hub = (l_ctx->flags & SER2NET$M_NET_HUB);

	$PUTMSG("<%s>: %s: %pI4:%d --- worker thread is started", l_ctx->devname, l_hub ? "Local end-point" : "Remote link",
		&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port));

	l_skread_seq = l_outdata_seq = -1;

	for ( ;  !kthread_should_stop(); )
		{
		$PUTMSG("<%s>: Begin loop ...", l_ctx->devname);

		/*
		 * The device has been closed or opened again: drop the old <ser2net> data (we are the consumer of the ring).
		 * Done before the mode branches, so it works also while there is no connection.
		 */
		if ( l_drop_seq != (l_drop_new = smp_load_acquire(&l_ctx->ser2net_drop_seq)) )
			{
			l_drop_seq = l_drop_new;
			l_drop_to = READ_ONCE(l_ctx->ser2net_drop_to);

			if ( (l_drop_to - l_ctx->ser2net.head) <= SER2NET$SZ_IOBUF )
				smp_store_release(&l_ctx->ser2net.head, l_drop_to);
			}

		/*
		 * Is the end-point configured ? (the hub mode may listen on 0.0.0.0)
		 */
		if ( (!l_hub && !l_ctx->sk.sin_addr.s_addr) || (!l_ctx->sk.sin_port) )
			{
			/*
			 * Nothing to do, sleep for some time ...
			 */
			s_network_pause(l_ctx, 1);
			continue;
			}

		if ( l_hub )
			{
			/*
			 * Hub mode: create the listener once, then take a pending connection (if any) on every loop
			 */
			if ( !l_lsock && s_network_listen(l_ctx, &l_lsock) )
				{
				s_network_pause(l_ctx, 3);
				continue;
				}

			l_skread_seq = l_ctx->skread_seq;				/* Before accept: a request after it wakes the wait below */
			s_network_accept(l_ctx, l_lsock, &l_sock);

			if ( !l_sock )
				{
				/*
				 * No connection: wait for a connection request only, the data in the <ser2net> ring waits for a peer
				 */
				wait_event_interruptible_timeout(l_ctx->proc_que,
								(l_skread_seq != l_ctx->skread_seq) || kthread_should_stop(),
								msecs_to_jiffies(5*1024));
				continue;
				}
			}

		/*
		 * Do we need to open a network connection ?
		 */
		else if ( !l_sock )
			{
			if ( 0 > (l_rc = sock_create_kern(&init_net, AF_INET, SOCK_STREAM, IPPROTO_TCP, &l_sock)) )
				{
				$PUTMSG( "<%s>: sock_create_kern(%pI4:%d)->%d", l_ctx->devname,
					&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_rc );

				l_sock = NULL;
				s_network_pause(l_ctx, 3);
				continue;
				}

			s_network_sock_hook(l_ctx, l_sock);					/* The send timeout limits the connect too */

			$PUTMSG("<%s>: Connecting to: %pI4:%d ...", l_ctx->devname,
						&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port));

			if (0 > (l_rc = kernel_connect(l_sock, (void *)&l_ctx->sk, sizeof(struct sockaddr), O_RDWR) ) )
				{
				/*
				 * Error ? Ok, log this situation, sleep, and will try again ...
				 */
				$PUTMSG( "<%s>: kernel_connect(%pI4:%d)->%d, retry after %d seconds ...", l_ctx->devname,
						&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_rc, 3);

				s_network_sock_close(l_ctx, l_sock);
				l_sock = NULL;

				s_network_pause(l_ctx, 3);
				continue;
				}
			else	{
				tcp_sock_set_nodelay(l_sock->sk);

				$PUTMSG("<%s>: Connected to: %pI4:%d, sock:%p", l_ctx->devname,
					&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock);
				}
			}



		/*
		 * Do main I/O from serial's buffer to socket and back
		 */
		l_iobuf = &l_ctx->ser2net;

		if ( (l_len = s_iobuf_getdata2(l_iobuf, &l_ptr, &l_len2)) )	/* Is there something to send over network ? */
			{
			l_iov[IOV$K_CHUNK1].iov_base = l_ptr;			/* We expect at least one chunk of data from the ring to be sent */
			l_iov[IOV$K_CHUNK1].iov_len  = l_len;
			l_iov_nr = 1;

			/*
			 * The data wraps around the end of the ring: send both pieces by one kernel_sendmsg(), so a frame goes
			 * as one TCP segment, a second small send would be held by the TCP autocorking until TX completion.
			 * Both lengths come from one look at <tail> (s_iobuf_getdata2()), the writer moves it at the same time.
			 */
			if ( l_len2 )
				{
				l_iov[IOV$K_CHUNK2].iov_base = l_iobuf->data;
				l_iov[IOV$K_CHUNK2].iov_len  = l_len2;
				l_len += l_len2;					/* Count size of data in the second chunk */
				l_iov_nr += 1;
				}

			memset(&l_msg, 0, sizeof(l_msg));

			if ( 0 > (l_rc = kernel_sendmsg(l_sock, &l_msg, l_iov, l_iov_nr, l_len)) )
				{
				$PUTMSG("<%s>: Sending to: %pI4:%d, sock: %p --- failed, errno: %d", l_ctx->devname,
						&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock, l_rc);

				if ( (l_rc != -EAGAIN) && (l_rc != -EINTR) && (l_rc != -ERESTARTSYS) && (l_rc != -ENOMEM) && (l_rc != -ENOBUFS) )
					{
					s_network_sock_close(l_ctx, l_sock);		/* A dead connection: do not spin on it */
					l_sock = NULL;

					if ( !l_hub )
						s_network_pause(l_ctx, 1);		/* A peer that accepts and resets: no tight reconnect loop */

					continue;
					}
				}
			else	{
				s_iobuf_adjdata(l_iobuf, l_rc);

				$PUTMSG("<%s>: Sent %d (from %d) octets", l_ctx->devname, l_rc, l_len);
				}
			}



		l_iobuf = &l_ctx->net2ser;
		if ( (l_len = s_iobuf_getfree(l_iobuf, &l_ptr)) )		/* Is there a room for data from the network ? */
			{
			l_iov[IOV$K_CHUNK1].iov_base = l_ptr;			/* One continuous free piece of the <net2ser> ring */
			l_iov[IOV$K_CHUNK1].iov_len  = l_len;
			l_iov_nr = 1;

			memset(&l_msg, 0, sizeof(l_msg));


										/* Try to quickly peek for data */
			if ( 0 < (l_rc = kernel_recvmsg(l_sock, &l_msg, l_iov, l_iov_nr, l_len, MSG_PEEK | MSG_DONTWAIT)) )
				{						/* There is ready data to be read ! */
				if ( 0 > (l_rc = kernel_recvmsg(l_sock, &l_msg, l_iov, l_iov_nr, l_len, 0)) )
					{
					$PUTMSG("<%s>: Receiving from: %pI4:%d, sock: %p --- failed, errno: %d", l_ctx->devname,
							&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock, l_rc);
					}
				else	{
					s_iobuf_adjfree(l_iobuf, l_rc);

					$PUTMSG("<%s>: Rcvd %d octets", l_ctx->devname, l_rc);
					}
				}
			else if ( (l_rc != -EAGAIN) && (l_rc != -EWOULDBLOCK) )	/* -EAGAIN: no data to read, it is OK */
				{
				if ( l_rc == 0 )
					$PUTMSG("<%s>: Remote peer: %pI4:%d, sock: %p --- close connection", l_ctx->devname,
							&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock);
				else	$PUTMSG( "<%s>: kernel_recvmsg(%pI4:%d, MSG_PEEK | MSG_DONTWAIT)->%d", l_ctx->devname,
							&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_rc);

				s_network_sock_close(l_ctx, l_sock);
				l_sock = NULL;

				if ( !l_hub )
					s_network_pause(l_ctx, 1);			/* A peer that accepts and closes: no tight reconnect loop */

				continue;
				}
			}

		if ( s_iobuf_isdata(l_iobuf) )				/* Is there something to send to serial's reader ? */
			{
			l_ctx->indata_seq[SER2NET$K_SEQ_CUR] += 1;
			wake_up_interruptible(&l_ctx->readq);

			$PUTMSG("<%s>: Do Wake-up for  [readq: %p]", l_ctx->devname, &l_ctx->readq);
			}

		if ( l_sock && s_network_stalled(l_sock, &l_wd) )
			{
			$PUTMSG("<%s>: %pI4:%d, sock: %p --- no acknowledgement for %d seconds, close connection", l_ctx->devname,
					&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock, p_ser2net_tmo);

			s_network_sock_close(l_ctx, l_sock);
			l_sock = NULL;

			continue;						/* The client mode connects again at once, the hub waits */
			}

		$PUTMSG("<%s>: Hibernate ...", l_ctx->devname);

		l_rc = wait_event_interruptible_timeout(l_ctx->proc_que,
							(
							(l_skread_seq != l_ctx->skread_seq)
							|| (l_outdata_seq != l_ctx->outdata_seq)
							|| (s_iobuf_isdata(&l_ctx->ser2net) > 0)
							|| kthread_should_stop() )
							, msecs_to_jiffies(5*1024));

		$PUTMSG("<%s>: Woke-up, l_rc: %d [skread_seq: %d, indata_seq: %d, outdata_seq: %d, net2ser: %s, ser2net: %s]",
			l_ctx->devname, l_rc,
			l_ctx->skread_seq,
			l_ctx->indata_seq[SER2NET$K_SEQ_CUR],
			l_ctx->outdata_seq,
			s_iobuf_isdata(&l_ctx->net2ser) ? "Ready Data" : "Empty",
			s_iobuf_isdata(&l_ctx->ser2net) ? "Ready Data" : "Empty" );


		l_skread_seq = l_ctx->skread_seq;
		l_outdata_seq = l_ctx->outdata_seq;
		}

	if ( l_sock )
		s_network_sock_close(l_ctx, l_sock);

	if ( l_lsock )
		s_network_sock_close(l_ctx, l_lsock);

	$PUTMSG("<%s>: task: %p --- terminated", l_ctx->devname, l_ctx->net_task);

	return 0;
}




/*
 *   DESCRIPTION: Ask the worker to drop the data in the <ser2net> ring up to its current <tail>. Called by the producer
 *	side (open/release, under s_open_close_mutex) while no write() runs, so nothing written later is dropped.
 *
 *   INPUTS:
 *	a_ctx:		A context
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_ser2net_drop (
		SER2NET$CTX	*a_ctx
		)
{
	WRITE_ONCE(a_ctx->ser2net_drop_to, READ_ONCE(a_ctx->ser2net.tail));
	smp_store_release(&a_ctx->ser2net_drop_seq, a_ctx->ser2net_drop_seq + 1);
	wake_up_interruptible(&a_ctx->proc_que);
}


static DEFINE_MUTEX(s_open_close_mutex);				/* Serializes open() and close() of the devices */

/*
 *   DESCRIPTION: open() of a /dev/ser2netNN device:
 *	- look up the context by the name of the device file (the last component of the path)
 *	- refuse a second open: one process at a time
 *	- drop the data left by the previous open, put the context into a_filp->private_data
 *
 *   INPUTS:
 *	a_inode:	The inode of the device
 *	a_filp:		The file
 *
 *   OUTPUTS:
 *	a_filp:		<private_data> is the context
 *
 *   IMPLICIT INPUTS:
 *	s_ser2net_ctxs
 *	p_ser2net_max
 *
 *   RETURNS:
 *	0:		SUCCESS
 *	-ENODEV:	No device of the name
 *	-EBUSY:		The device is open already
 */
static int s_serial_open (
	struct inode	*a_inode,
	struct file	*a_filp
		)
{
int l_rc;
SER2NET$CTX	*l_ctx;

	l_ctx = s_ser2net_ctxs;
	l_rc = -ENODEV;

	mutex_lock(&s_open_close_mutex);

	for (int i = 0; i < p_ser2net_max; i++, l_ctx++)
		{
		if ( !(strncmp(a_filp->f_path.dentry->d_name.name, l_ctx->devname, SER2NET$SZ_DEVNAME)) )
			{
			a_filp->private_data = l_ctx;

			if ( l_ctx->flags & SER2NET$M_SER_OPEN )
				{
				$PUTMSG("a_inode: %p, a_filep: %p, .path=<%s>, .private_data=%p --- already open by another process", a_inode, a_filp,
						a_filp->f_path.dentry->d_name.name,
						a_filp->private_data);

				l_rc = -EBUSY;
				break;
				}

			l_ctx->flags |= SER2NET$M_SER_OPEN;

			/*
			 * Drop the data of the previous open, each ring by its consumer (the rings are not reset under the worker):
			 * <net2ser> - we are its consumer; <ser2net> - ask the worker, up to the <tail> before our first write
			 */
			smp_store_release(&l_ctx->net2ser.head, smp_load_acquire(&l_ctx->net2ser.tail));
			s_ser2net_drop(l_ctx);

			l_rc = 0;

			break;
			}
		}

	mutex_unlock(&s_open_close_mutex);

	if ( l_rc )
		$LOG(KERN_ERR, "SER2NET Device <%s> has not been found", a_filp->f_path.dentry->d_name.name);
	else	$PUTMSG( "Device <%s> is open, ser2net: %p", l_ctx->devname, l_ctx);

	return l_rc;
}

/*
 *   DESCRIPTION: close() of a /dev/ser2netNN device: mark it as not open, reset the event counters of the reader.
 *	The rings are not reset (the worker may be using them): the worker is asked to drop what has not yet gone to the
 *	TCP socket (s_ser2net_drop()), a stale request must not reach the line of the next user.
 *
 *   INPUTS:
 *	a_inode:	The inode of the device
 *	a_filp:		The file, <private_data> is the context
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0:		SUCCESS
 *	-ENOLINK:	No context in the file
 */
static int s_serial_release (
	struct inode	*a_inode,
	struct file	*a_filp
		)
{
SER2NET$CTX	*l_ctx;

	mutex_lock(&s_open_close_mutex);

	if ( !(l_ctx = a_filp->private_data) )
		{
		mutex_unlock(&s_open_close_mutex);
		$LOG(KERN_ERR, "SER2NET Device <%s> has not been found", a_filp->f_path.dentry->d_name.name);
		return	-ENOLINK;
		}

	if ( (l_ctx->flags & SER2NET$M_SER_OPEN) )
		l_ctx->flags &=  (~SER2NET$M_SER_OPEN);

	/*
	 * The rings are not reset here (the worker may be using them): ask the worker to drop the unsent data, a stale
	 * request must not reach the line when a peer connects later
	 */
	s_ser2net_drop(l_ctx);

	l_ctx->outdata_seq = 0;
	l_ctx->indata_seq[SER2NET$K_SEQ_CUR] = 0;
	l_ctx->indata_seq[SER2NET$K_SEQ_OLD] = 0;

	mutex_unlock(&s_open_close_mutex);

	$PUTMSG( "Device <%s> is closed, ser2net: %p", l_ctx->devname, l_ctx);

	return 0;
}




/*
 *   DESCRIPTION: read() of a /dev/ser2netNN device: return the data received from the network. It waits (always,
 *	O_NONBLOCK is not looked at) until the worker reports new data or the <net2ser> ring is not empty, then returns
 *	the continuous piece at the head of the ring, at most <a_count> octets, and wakes the worker to refill the ring.
 *	One producer (the worker) and one consumer (this routine): no lock.
 *
 *   INPUTS:
 *	a_filp:		The file, <private_data> is the context
 *	a_buf:		A user buffer
 *	a_count:	Its size
 *	a_f_pos:	The file position, not used
 *
 *   OUTPUTS:
 *	a_buf:		The data
 *
 *   RETURNS:
 *	> 0:		A number of octets returned into <a_buf>
 *	0:		<a_count> is 0, or the wait has ended without data (a signal)
 *	-EFAULT:	copy_to_user() failed
 */
static ssize_t s_serial_read (
	struct file	*a_filp,
	char __user	*a_buf,
		size_t	a_count,
		loff_t	*a_f_pos
		)
{
SER2NET$CTX	*l_ctx;
SER2NET$IOBUF	*l_iobuf;
int	l_rc;
size_t	l_len;
char	*l_ptr;


	if ( !a_count )
		return 0;

	l_ctx = a_filp->private_data;
	l_iobuf = &l_ctx->net2ser;

	$PUTMSG("<%s>: Do Read %zu octets ...", l_ctx->devname, a_count);


	/* Wait until data is available */
	l_rc = wait_event_interruptible(l_ctx->readq,
					( l_ctx->indata_seq[SER2NET$K_SEQ_CUR] != l_ctx->indata_seq[SER2NET$K_SEQ_OLD] )
					|| (s_iobuf_isdata(l_iobuf) > 0) );

	l_ctx->indata_seq[SER2NET$K_SEQ_OLD] = l_ctx->indata_seq[SER2NET$K_SEQ_CUR];


	l_len = s_iobuf_getdata(l_iobuf, &l_ptr);
	l_len = min(l_len, a_count);

	if ( !l_len )
		return	0;

	if ( (l_rc = copy_to_user(a_buf, l_ptr, l_len)) )
		return	-EFAULT;

	s_iobuf_adjdata(l_iobuf, l_len);					/* Adjust <head> */
	l_ctx->skread_seq += 1;						/* The ring got free space: let the network worker refill it */
	wake_up_interruptible_all(&l_ctx->proc_que);


	$PUTMSG("<%s>: Read %zu octets", l_ctx->devname, l_len);

	return l_len;
}

/*
 *   DESCRIPTION: write() of a /dev/ser2netNN device: copy the user data into the <ser2net> ring and wake the worker.
 *	It does not wait for room: what does not fit into the free space of the ring is not taken. The whole buffer is
 *	copied in up to two pieces (a wrap of the ring), so the worker sends one write() as one TCP segment.
 *
 *   INPUTS:
 *	a_filp:		The file, <private_data> is the context
 *	a_buf:		A user buffer with the data
 *	a_count:	A number of octets in it
 *	a_f_pos:	The file position, not used
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	> 0:		A number of octets taken
 *	0:		<a_count> is 0, or the ring is full
 *	-EIO:		The device is not open
 *	-EFAULT:	copy_from_user() failed on the first piece
 */
static ssize_t s_serial_write (
		struct file	*a_filp,
	const char __user	*a_buf,
			size_t	a_count,
			loff_t	*a_f_pos
			)
{
SER2NET$CTX	*l_ctx;
SER2NET$IOBUF	*l_iobuf;
int	l_rc;
size_t	l_len, l_part;
char	*l_ptr;

	if ( !a_count )
		return 0;


	l_ctx = a_filp->private_data;

	if ( !(l_ctx->flags & SER2NET$M_SER_OPEN) )
		return	-EIO;

	l_iobuf = &l_ctx->ser2net;


	/*
	 * Copy the whole user buffer, by two pieces if it wraps around the end of the ring,
	 * so the worker sends one write() as one TCP segment
	 */
	for ( l_len = 0; (l_len < a_count) && (l_part = s_iobuf_getfree(l_iobuf, &l_ptr)); l_len += l_part)
		{
		l_part = min(l_part, a_count - l_len);

		if ( (l_rc = copy_from_user(l_ptr, a_buf + l_len, l_part)) )	/* Get data into local buffer */
			{
			$LOG(KERN_ERR, "<%s>: copy_from_user(%zu octets) --- failed, %d octets not copied", l_ctx->devname, l_part, l_rc);
			return	l_len ? l_len : -EFAULT;
			}

		s_iobuf_adjfree(l_iobuf, l_part);				/* Adjust <tail> */
		}

	if ( !l_len )
		return	0;


	/*
	 * Wake up the worker to send the data over network
	 */
	l_ctx->outdata_seq += 1;
	wake_up_interruptible(&l_ctx->proc_que);

	$PUTMSG("<%s>: Wrote %zu (from: %zu) octets", l_ctx->devname, l_len, a_count);
	$PUTMSG("<%s>: Do Wake-up for  [proc_que: %p]", l_ctx->devname, &l_ctx->proc_que);

	return l_len;
}


/*
 *   DESCRIPTION: poll() of a /dev/ser2netNN device: POLLIN if there are data to read, POLLOUT if there is room
 *	to write. Only the reader's queue is registered: a waiter is woken when data arrive.
 *
 *   INPUTS:
 *	a_filp:		The file, <private_data> is the context
 *	a_ptbl:		The poll table
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	A mask of POLLIN, POLLOUT; -EIO if the device is not open
 */
static __poll_t	s_serial_poll (
	struct file		*a_filp,
	struct poll_table_struct *a_ptbl
		)
{
int	l_rc;
SER2NET$CTX	*l_ctx;
char	*l_ptr;

	l_ctx = a_filp->private_data;


	if ( !(l_ctx->flags & SER2NET$M_SER_OPEN) )
		return	-EIO;


	poll_wait(a_filp, &l_ctx->readq, a_ptbl);			/* Register to be woken when data arrive */

	l_rc = 0;

	if ( s_iobuf_getfree(&l_ctx->ser2net, &l_ptr) )			/* Check a free space in output buffer */
		l_rc |= POLLOUT;

	if ( s_iobuf_isdata(&l_ctx->net2ser) )				/* Check for data to be read from input buffer */
		l_rc |= POLLIN;

	$PUTMSG("<%s>: Do Poll, revents: %0x", l_ctx->devname, l_rc);

	return	l_rc;
}


/*
 *   DESCRIPTION: ioctl() of a /dev/ser2netNN device: just enough of a tty for the programs that configure a serial
 *	port. TCGETS returns the kept termios (all zeros until a TCSETS*), TCSETS/TCSETSW/TCSETSF keep the given
 *	termios and apply nothing (the line settings belong to the far end), TIOCMGET returns 0 (no modem lines).
 *	Every other request, TIOCGSERIAL, TIOCSSERIAL and FIONREAD among them, does nothing and returns success.
 *
 *   INPUTS:
 *	a_filp:		The file, <private_data> is the context
 *	a_cmd:		The request code
 *	a_arg:		The user address of the argument
 *
 *   OUTPUTS:
 *	*a_arg:		TCGETS: struct termios; TIOCMGET: int 0
 *
 *   RETURNS:
 *	0:		SUCCESS
 *	-EFAULT:	The copy to/from the user failed
 */
static long	s_serial_ioctl (
		struct file *	a_filp,
		unsigned int	a_cmd,
		unsigned long	a_arg
			)
{
int	l_rc;
SER2NET$CTX	*l_ctx;
struct tty_struct *l_tty;

	l_ctx = a_filp->private_data;
	l_tty = &l_ctx->tty;

	switch (a_cmd)
		{
		case TCGETS:
			if ( copy_to_user((struct termios __user *)a_arg, &l_tty->termios, sizeof(struct termios)) )
				return -EFAULT;
			break;

		case TCSETS:
		case TCSETSW:
		case TCSETSF:
			if ( copy_from_user(&l_tty->termios, (void __user *)a_arg, sizeof(struct termios)) )
				return -EFAULT;
			break;


		case TIOCMGET:
			l_rc = 0;

			if ( copy_to_user( (int __user *)a_arg, &l_rc, sizeof(l_rc)) )
				return -EFAULT;
			break;

		case TIOCGSERIAL:
		case TIOCSSERIAL:
		case FIONREAD:
			break;
		}

	return	0;
}

static const struct file_operations s_serial_fops = {
		.owner	= THIS_MODULE,
		.open	= s_serial_open,
		.release= s_serial_release,
		.read	= s_serial_read,
		.write	= s_serial_write,
		.poll	= s_serial_poll,
	.unlocked_ioctl	= s_serial_ioctl
};

/*
 *   DESCRIPTION: Stop the workers and remove the devices of the first <a_nr> contexts (all of them created by
 *	s_ser2net_ctxs_init()), then the device class. Used by the module exit and by a failed load.
 *
 *   INPUTS:
 *	a_nr:		A number of fully created contexts
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void s_ser2net_ctxs_shut (
			int	a_nr
		)
{
SER2NET$CTX	*l_ctx = s_ser2net_ctxs;
int	l_rc;

	for ( int i = 0; i < a_nr; i++, l_ctx++)
		{
		if ( l_ctx->net_task && (l_rc = kthread_stop(l_ctx->net_task)) )
			$LOG(KERN_ERR, "kthread_stop(<%s>:%p)->%d", l_ctx->devname, l_ctx->net_task, l_rc);

		l_ctx->net_task = NULL;

		device_destroy(s_class, l_ctx->devt);
		cdev_del(&l_ctx->scdev);
		unregister_chrdev_region(l_ctx->devt, 1);
		}

	class_destroy(s_class);
}


/*
 *   DESCRIPTION: Create the device class "ser2net" and, for every one of the p_ser2net_max contexts: name it
 *	ser2netNN, register a character device /dev/ser2netNN and start its network worker. On a failure everything
 *	created so far is removed again.
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	p_ser2net_max (1 - SER2NET$K_MAXDEV, checked by s_module_init())
 *
 *   IMPLICIT OUTPUTS:
 *	s_class
 *	s_ser2net_ctxs
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	<errno>
 */
static int s_ser2net_ctxs_init (void)
{
int l_rc = 0, i;
SER2NET$CTX	*l_ctx;
struct device	*l_dev;

	l_ctx = s_ser2net_ctxs;

	s_class = class_create(SER2NET$T_DEVNAME);

	if (IS_ERR(s_class))
		{
		l_rc = PTR_ERR(s_class);

		$LOG(KERN_ERR, "class_create(%s)->%d", SER2NET$T_DEVNAME, l_rc);
		return	l_rc;
		}


	for ( i = 0; i < p_ser2net_max; i++, l_ctx++)
		{
		/*
		 * Generate device name like: ser2net00, ser2net01 ...
		 */
		snprintf(l_ctx->devname, SER2NET$SZ_DEVNAME, SER2NET$T_DEVNAME "%02d", i);

		init_waitqueue_head(&l_ctx->proc_que);
		init_waitqueue_head(&l_ctx->readq);

		if ( (l_rc = alloc_chrdev_region(&l_ctx->devt, 0, 1, SER2NET$T_DEVNAME)) )
			{
			$LOG(KERN_ERR, "alloc_chrdev_region(<%s>)->%d", l_ctx->devname, l_rc);
			break;
			}

		cdev_init(&l_ctx->scdev, &s_serial_fops);
		l_ctx->scdev.owner = THIS_MODULE;

		if ( (l_rc = cdev_add(&l_ctx->scdev, l_ctx->devt, 1)) )
			{
			$LOG(KERN_ERR, "cdev_add(<%s>)->%d", l_ctx->devname, l_rc);
			unregister_chrdev_region(l_ctx->devt, 1);
			break;
			}

		if ( IS_ERR(l_dev = device_create(s_class, NULL, l_ctx->devt, l_ctx, l_ctx->devname)) )
			{
			l_rc = PTR_ERR(l_dev);
			$LOG(KERN_ERR, "device_create(<%s>)->%d", l_ctx->devname, l_rc);
			cdev_del(&l_ctx->scdev);
			unregister_chrdev_region(l_ctx->devt, 1);
			break;
			}

		/*
		 * Create worker thread to handle network I/O operations
		 */
		l_ctx->net_task = kthread_run(s_network_proc, l_ctx, l_ctx->devname);
		if (IS_ERR(l_ctx->net_task))
			{
			l_rc = PTR_ERR(l_ctx->net_task);
			l_ctx->net_task = NULL;
			$LOG(KERN_ERR, "kthread_run(%p, %s)->%d", l_ctx, l_ctx->devname, l_rc);
			device_destroy(s_class, l_ctx->devt);
			cdev_del(&l_ctx->scdev);
			unregister_chrdev_region(l_ctx->devt, 1);
			break;
			}

		$LOG(KERN_INFO, "Created ser2net context for <%s>, ser2net: %p, task: %p", l_ctx->devname, l_ctx, l_ctx->net_task);
		}

	if ( l_rc )
		s_ser2net_ctxs_shut(i);						/* The contexts before the failed one */

	return	l_rc;
}



/*
 *   DESCRIPTION: The module initialization: check the parameters, parse the end-points of p_ser2net_peer into the
 *	contexts, create /dev/ser2net and the devices. A bad parameter refuses the load (-EINVAL) before anything is created.
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	p_ser2net_max, p_ser2net_peer, p_ser2net_peer_nr, p_ser2net_hub, p_ser2net_trace
 *
 *   IMPLICIT OUTPUTS:
 *	s_ser2net_ctxs
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0:		SUCCESS
 *	-EINVAL:	A bad parameter
 *	<errno>
 */
static int __init s_module_init (void)
{
int	l_rc;
unsigned	l_port;
char	*l_cp;

	$LOG(KERN_INFO, __MODULE__ " Rev: " __IDENT__ " %s", s_author_desc);

	$SHOW_INT(p_ser2net_trace);
	$SHOW_INT(p_ser2net_max);
	$SHOW_INT(p_ser2net_peer_nr);
	$SHOW_INT(p_ser2net_tmo);

	if ( (p_ser2net_tmo < 0) || (p_ser2net_tmo > 3600) )
		{
		$LOG(KERN_ERR, "p_ser2net_tmo=%d is out of range 0-3600", p_ser2net_tmo);
		return	-EINVAL;
		}

	if ( (p_ser2net_max < 1) || (p_ser2net_max > SER2NET$K_MAXDEV) )	/* s_ser2net_ctxs[] has SER2NET$K_MAXDEV entries */
		{
		$LOG(KERN_ERR, "Illegal p_ser2net_max=%d --- expect: 1-%d", p_ser2net_max, SER2NET$K_MAXDEV);
		return	-EINVAL;
		}

	if ( p_ser2net_peer_nr > p_ser2net_max )
		{
		$LOG(KERN_ERR, "Illegal p_ser2net_peer: %d end-points for p_ser2net_max=%d devices --- expect: one end-point per device",
			p_ser2net_peer_nr, p_ser2net_max);
		return	-EINVAL;
		}

	if ( p_ser2net_peer_nr < p_ser2net_max )
		$LOG(KERN_WARNING, "p_ser2net_peer: %d end-points for p_ser2net_max=%d devices --- the devices without an end-point stay idle",
			p_ser2net_peer_nr, p_ser2net_max);

	for (int i = 0; i < p_ser2net_peer_nr; i++)
		{
		if ( !(l_cp = strnchr(p_ser2net_peer[i], 32, ':')) )		/* Expect <IP>:<port> */
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s> --- expect: <IP>:<port> pair", p_ser2net_peer[i]);
			return	-EINVAL;
			}

		*l_cp = '\0';							/* Convert IP-address part into internal representation */

		if ( !in4_pton(p_ser2net_peer[i], -1, (u8 *) &s_ser2net_ctxs[i].sk.sin_addr.s_addr, -1, NULL)
			|| (!s_ser2net_ctxs[i].sk.sin_addr.s_addr && !p_ser2net_hub) )	/* Hub: 0.0.0.0 is all interfaces */
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s> --- expect: <IP>:<port> pair", p_ser2net_peer[i]);
			return	-EINVAL;
			}

		l_cp += 1;							/* Convert TCP-port part to NBO */

		if ( kstrtouint(l_cp, 10, &l_port) || !l_port || (l_port > 65535) )
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s:%s> --- expect: <IP>:<port> pair, port 1-65535", p_ser2net_peer[i], l_cp);
			return	-EINVAL;
			}

		s_ser2net_ctxs[i].sk.sin_port =  htons(l_port);
		s_ser2net_ctxs[i].sk.sin_family = AF_INET;
		if ( p_ser2net_hub )
			s_ser2net_ctxs[i].flags |= SER2NET$M_NET_HUB;
		}


	if ( (l_rc = s_ser2net$ctl_init()) )
		{
		$LOG(KERN_ERR, "Initialization of control device failed, errno: %d", l_rc);
		return	l_rc;
		}

	if ( (l_rc = s_ser2net_ctxs_init()) )
		{
		$LOG(KERN_ERR, "Initialization of context failed, errno: %d", l_rc);
		s_ser2net$ctl_shut();
		return	l_rc;
		}

	$LOG(KERN_INFO, "%d contexts is initialized", p_ser2net_max);

	return	0;
}


/*
 *   DESCRIPTION: The module unload: for every device remove /dev/ser2netNN and stop its worker (each stop may take
 *	up to ~2 x SER2NET$K_SNDTMO seconds while the worker is in a connect and then a send), then the class and /dev/ser2net.
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	s_ser2net_ctxs
 *	p_ser2net_max
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static void __exit s_module_exit (void)
{
	s_ser2net_ctxs_shut(p_ser2net_max);
	s_ser2net$ctl_shut();

	$LOG(KERN_INFO, "Unloaded");
}

module_init(s_module_init);
module_exit(s_module_exit);
