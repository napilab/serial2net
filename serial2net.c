#if 1
#define	__MODULE__	"SER2NET"
#define	__IDENT__	"X.01-01"
#define	__REV__		"01.01.00"

/*
**++
**
**  FACILITY: A yet another Linux driver to pass serial-like port over network
**
**  ENVIRONMENT: Linux
**
**  ABSTRACT: This is a trivial Linux driver implement serial-like device, pass all I/O as-is over TCP-connection to
**	a remote "server". Remote server is a something like StarLet MODBUS TCP-to-RTU gateway or StarLet NET-to-SERIAL gateway.
**
**  DESCRIPTION: Main routine, read and process connfiguration, start workers.
**
**  AUTHORS: Ruslan R. (The BadAss Sysman) Laishev
**
**  CREATION DATE:  13-JAN-2026
**
**
**  USAGE:
**
**	$insmod ./serial2net.ko [p1=<value] [p2=<value] ...
**
**		p_ser2net_max=<number>	-	A number of serial devices, p_ser2net_max=4 will create /dev/ser2net00 ... /dev/ser2net03
**		p_ser2net_trace -		Enable extensible diagnostic output for debug and troubleshooting purpose
**		p_ser2net_peer -		A coma-separated list of host:port pairs, should be corresponding to number of <ser2netXX> devices:
**						"host1:port1,host2:port2,host3:port3"
**							/dev/ser2net00 ---- host1:port1
**								...
**							/dev/ser2net02 ---- host3:port3
**
**		p_ser2net_tmo=<seconds> -	Dead connection detection (watchdog on unacknowledged data, keepalive), default 15, 0 - off
**		p_ser2net_hub -			Switch driver to Hub\Server mode, in this case <p_ser2net_peer> defines  local end-points (TCP-listeners) to
**						accept remote connections (0.0.0.0:<port> - all interfaces). One connection per device,
**						a new connection replaces the current one.
**
**  EXAMPLE: (Note that the driver is compiled with *debug* option)
**
	$ insmod ./serial2net.ko p_ser2net_max=2 p_ser2net_peer="127.0.0.1:8135,172.16.1.1:502"
	$ dmesg
	...
	[13969.951537] [ 0x1b95 SER2NET\s_module_init:979] SER2NET Rev: X.00-01 Ruslan R. Laishev (AKA: BadAss Sysman, SysManOne), zator@yandex.ru
	[13969.953000] [ 0x1b95 SER2NET\s_module_init:981] SER2NET : p_ser2net_trace = 1
	[13969.953892] [ 0x1b95 SER2NET\s_module_init:982] SER2NET : p_ser2net_max = 2
	[13969.954728] [ 0x1b95 SER2NET\s_module_init:983] SER2NET : p_ser2net_peer_nr = 2
	[13969.955610] [ 0x1b95 SER2NET\s_module_init:987] SER2NET : p_ser2net_peer[i] = '127.0.0.1:8135'
	[13969.956654] [ 0x1b95 SER2NET\s_module_init:1017] [00]: Peer: <127.0.0.1:8135>
	[13969.957404] [ 0x1b95 SER2NET\s_module_init:987] SER2NET : p_ser2net_peer[i] = '172.16.1.1:502'
	[13969.958320] [ 0x1b95 SER2NET\s_module_init:1017] [01]: Peer: <172.16.1.1:502>
	[13969.959264] [ 0x1b95 SER2NET\s_ser2net_ctxs_init:964] Created ser2net context for <ser2net00>, ser2net: 00000000605eec2b, task: 00000000535a117e
	[13969.960179] [ 0x1b96 SER2NET\s_network_proc:559] <ser2net00>: kernel_connect(127.0.0.1:8135)->-111, retry after 3 seconds ...
	[13969.960594] [ 0x1b95 SER2NET\s_ser2net_ctxs_init:964] Created ser2net context for <ser2net01>, ser2net: 000000009bdfbb18, task: 0000000009ba6068
	[13969.964263] [ 0x1b95 SER2NET\s_module_init:1034] 2 contexts is initialized
	[13973.162262] [ 0x1b96 SER2NET\s_network_proc:559] <ser2net00>: kernel_connect(127.0.0.1:8135)->-111, retry after 3 seconds ...


	$ root@devuan4-sysman:/sysman/Works/DOK/serial2net# tail -f /dev/ser2net
	[33524.000452] [0x4124 #00000001 SER2NET\s_ser2net$ctl_init:474] Control device is initialized
	[33524.000452] [0x4125 #00000002 SER2NET\s_network_proc:523] <ser2net00>: Remote link: 127.0.0.1:8135 --- worker thread is started
	[33524.000452] [0x4125 #00000003 SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
	[33524.000455] [0x4126 #00000004 SER2NET\s_network_proc:523] <ser2net01>: Remote link: 172.16.1.1:502 --- worker thread is started
	[33524.000456] [0x4126 #00000005 SER2NET\s_network_proc:554] <ser2net01>: Connecting to: 172.16.1.1:502 ...
	[33527.000647] [0x4125 #00000006 SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
	[33530.000713] [0x4125 #00000007 SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
	[33533.000781] [0x4125 #00000008 SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
	[33536.000856] [0x4125 #00000009 SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
	[33539.000924] [0x4125 #0000000a SER2NET\s_network_proc:554] <ser2net00>: Connecting to: 127.0.0.1:8135 ...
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
**
**--
*/
#include	<linux/init.h>
#include	<linux/module.h>
#include	<linux/kernel.h>
#include	<linux/cdev.h>
#include	<linux/uaccess.h>
#include	<linux/mutex.h>
#include	<linux/wait.h>
#include	<linux/ioctl.h>
#include	<linux/errno.h>
#include	<linux/list.h>
#include	<linux/miscdevice.h>
#include	<linux/net.h>
#include	<linux/in.h>
#include	<linux/socket.h>
#include	<linux/slab.h>
#include	<linux/mempool.h>
#include	<linux/kref.h>
#include	<linux/spinlock.h>
#include	<linux/tcp.h>
#include	<linux/sockptr.h>
#include	<net/tcp.h>
#include	<linux/in.h>
#include	<linux/inet.h>
#include	<linux/termios.h>
#include	<linux/tty.h>

#define		__SER2NET_KERNEL
#include	"serial2net.h"



MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("A yet anoteher driver to pass serial I/O over network");

static const char s_author_desc [] =  "Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), zator@yandex.ru";
MODULE_AUTHOR("Ruslan R. Laishev (AKA: BadAss SysMan, SysManOne), zator@yandex.ru");


static int p_ser2net_trace = 1;
module_param( p_ser2net_trace, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(p_serial2net_trace, "Extensible diagnostic output ([0] = Disabled, 1 = Enabled)");

static int p_ser2net_max = 1;
module_param( p_ser2net_max, int, S_IRUGO);						/* Read-only: the tables are built at load */
MODULE_PARM_DESC(p_serial2net_max, "A number of preallocated serial devices (1-32)");


static int p_ser2net_peer_nr = 0;							/* A number of array's elements */
static char *p_ser2net_peer[SER2NET$K_MAXDEV];
module_param_array(p_ser2net_peer, charp, &p_ser2net_peer_nr,  S_IRUGO);	/* Comma separated list of IP:port pairs */
MODULE_PARM_DESC(p_serial2net_peer, "A comma-separated list of remote peers (eg: 127.0.0.1:8135,172.16.1.1:502)");


static int p_ser2net_tmo = SER2NET$K_DEFTMO;
module_param( p_ser2net_tmo, int, S_IRUGO);
MODULE_PARM_DESC(p_ser2net_tmo, "Seconds without an acknowledgement or keepalive answer before a connection is dropped and set up again (0 = TCP defaults)");

static int p_ser2net_hub = 0;
module_param( p_ser2net_hub, int, S_IRUGO);						/* Read-only: the tables are built at load */
MODULE_PARM_DESC(p_serial2net_hub, "Switch drive in Hub\\Server mode");



#ifndef	_DEBUG
	#define	_DEBUG	1
#endif

#ifdef	_DEBUG				/* A macros to performs extensive debug output */
	#pragma	message		"$TRACE macro is defined!"

#define $TRACE(fmt, ...)	do { if (p_ser2net_trace) printk(KERN_DEBUG  "[ %#x " __MODULE__ "\\%s:%d] " fmt "\n", current->tgid, __FUNCTION__,  __LINE__ , ## __VA_ARGS__); } while (0)
#define $LOG(lvl, fmt, ...)	do { printk(lvl  "[ %#x " __MODULE__ "\\%s:%d] " fmt "\n", current->tgid, __FUNCTION__,  __LINE__ , ## __VA_ARGS__); } while (0)
#define $PUTMSG(fmt, ...)	s_ser2net$ctl_putmsg(fmt "\n", __FUNCTION__,  __LINE__ , ## __VA_ARGS__)
#else
	#define	$TRACE(fmt, ...)	{}
	#define $LOG(lvl, fmt, ...)	{ printk(lvl  "[ %#x " __MODULE__ "] " fmt "\n", current->tgid, ## __VA_ARGS__); }
	#define $PUTMSG(fmt, ...)	{}
#endif

#define $SHOW_PARM(name, value, format) $TRACE(__MODULE__ " : " #name " = " format, (value))
#define $SHOW_PTR(var)                  $SHOW_PARM(var, var, "%p")
#define $SHOW_XL(var)			$SHOW_PARM(var, var, "%#x")
#define $SHOW_STR(var)                  $SHOW_PARM(var, (var ? var : "UNDEF(NULL)"), "'%s'")
#define $SHOW_INT(var)                  $SHOW_PARM(var, ((int) var), "%d")
#define $SHOW_UINT(var)                 $SHOW_PARM(var, ((unsigned) var), "%u")
#define $SHOW_ULL(var)                  $SHOW_PARM(var, ((unsigned long long) var), "%llu")
#define $SHOW_UNSIGNED(var)             $SHOW_PARM(var, var, "0x%08x")
#define $SHOW_BOOL(var)                 $SHOW_PARM(var, (var ? "ENABLED(TRUE)" : "DISABLED(FALSE)"), "%s");



static SER2NET$CTX	s_ser2net_ctxs [ SER2NET$K_MAXDEV ] = {0};			/* Global table for SERIAL2NET contexts */
static struct class	*s_class;
/*
 * The ioctl() implementation to performs control functions.
 *	example on user level:
 *	struct {
 *		char	len,
 *		char	key[32];
 *		} lkey;
 *
 *
 *	fd = open("dev/ser2net");
 *	ioctl(fd, SER2NET$K_GETSTAT, &lkey);
 *	close(fd);
 *
 */
#define	SER2NET$K_CTLDEV	"ser2net"						/* Pseudo-device to accept IOCTL control requests */
static struct miscdevice s_ser2net$ctl;							/* Pseudo-device to accept IOCTL control requests */




/* /dev/ser2net$ctl
 * ------------------------------------------------------------------------------------------------------------------------------------------------------
 */
#define		LOGENT$SZ_MSG		256
#define		LOGENT$SZ_DEFENT_NR	132
#define		LOGENT$MAX_NR		4096
static LIST_HEAD(s_logent_list);							/* A list of log messages */
static atomic64_t	s_logent_list_nr;						/* A number of entries in the <s_logent_listlist> */
DEFINE_SPINLOCK(s_logent_list_lock);							/* A spinlock to coordinate access to the <s_logent_list> */


typedef struct	logent_t {
	struct list_head	link;
	struct timespec64	ts;
			int	len;
			char	text[LOGENT$SZ_MSG + 8];
} LOGENT;

struct kmem_cache	*s_logent_cache;
static mempool_t	*s_logent_pool;


/*
 *   DESCRIPTION: Create a SLAB and linked cache for LOGENT chunks
 *
 *   INPUTS:
 *	a_defent_nr:	A default number for prealocated entries
 *	a_entsz:	A size of meory chunk for LOGNET
 *
 *   IMPLICITE OUTPUTS:
 *	s_logent_cache
 *	s_logent_pool
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	<errno>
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

		$LOG(KERN_ERR, "mempool_init_slab_pool() failed");
		return	-ENOMEM;
		}

	return	0;
}

/*
 *   DESCRIPTION: Delate SLAB and cache
 *
 *   IMPLICITE INPUTS:
 *	s_logent_cache
 *	s_logent_pool
 *
 *   IMPLICITE OUTPUTS:
 *	s_logent_cache
 *	s_logent_pool
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	<errno>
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
 *   DESCRIPTION: Get memory chunk from cache for a new LOGENT,
 *	initialize link field.
 *
 *   OUTPUTS:
 *	a_logent:	A new memory chunkc for LOGENT
 *
 *   RETURNS:
 *	0:	SUCCESS
 *	<errno>
 */

static inline int	s_get_logent (
			LOGENT		**a_logent
			)
{
	/* Get from memory pool */
	if ( !(*a_logent = kmem_cache_zalloc(s_logent_cache, GFP_KERNEL)) )
		{
		$LOG(KERN_ERR, "Error allocation memory for LOGENT");
		return	-ENOMEM;
		}



	INIT_LIST_HEAD(&(*a_logent)->link);
	return	0;
}

/*
 *   DESCRIPTION: Return memory chunk for LOGENT to SLAB\cache.
 *
 *   INPUTS:
 *	a_logent:	A LOGENT's chunk to be rtealized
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
 *  DESCRIPTION: An utility routine to put formated message string into the single linked list.
 *	Allocate SLAB chunk from pool, format message into the chunk's text area, add the
 *	entry at the tail of list.
 *
 *	An example of message (has been got with cat /dev/bmf0 ) :
 *	1594114400.424 [__bmf_create_filter:574] [0x4309d804ac70]Start filter for 52 f6 5c f0 ff c7 1b d4-da 86 b2 e2 67 eb e2 62
 *
 *  IMPLICITE INPUTS:
 *
 *
 *  IMPLICITE OUTPUTS:
 *	g_bmf0_mlist_nr
 *	g_bmf0_mlist
 *
 *  RETURNS:
 *	VMK API status code
 */
/* [13969.959264] [ 0x1b95 SER2NET\s_ser2net_ctxs_init:964] Created ser2net context for <ser2net00>, ser2net: 00000000605eec2b, task: 00000000535a117e */
/* printk(KERN_DEBUG  "[ %#x " __MODULE__ "\\%s:%d] " fmt "\n", current->tgid, __FUNCTION__,  __LINE__ , ## __VA_ARGS__); } while (0) */

static inline void	s_ser2net$ctl_putmsg(
		const char	*a_fmt,
		const char	*a_func,
			int	a_line,
			...
			)
{
int	l_rc;
va_list a_arglist;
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
	 * To ignore follow unix shit!!!
	 * /sysman/Works/DOK/serial2net/serial2net.c:252: warning: format ‘%llx’ expects argument of type ‘long long unsigned int’, but argument 7 has type ‘atomic64_t’ [-Wformat=]
	 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
	l_logent->len  = scnprintf(l_logent->text, LOGENT$SZ_MSG, l_lfmt, l_logent->ts.tv_sec, l_logent->ts.tv_nsec/(1024*1024),
				  current->tgid, l_seq, a_func, a_line);

#pragma GCC diagnostic pop

	l_logent->len = min(l_logent->len, LOGENT$SZ_MSG);

	/* Format a variable part of the message */
	va_start (a_arglist, a_line);
	l_logent->len  += vscnprintf(l_logent->text + l_logent->len, LOGENT$SZ_MSG - l_logent->len, a_fmt, a_arglist);
	va_end (a_arglist);

	l_logent->len = min(l_logent->len, LOGENT$SZ_MSG);

	spin_lock(&s_logent_list_lock);
	atomic64_add(1, &s_logent_list_nr);
	list_add_tail(&l_logent->link, &s_logent_list);
	spin_unlock(&s_logent_list_lock);

	return;
}

static	int s_ser2net$ctl_open(struct inode *a_inode, struct file *a_filp)
{
	return	0;
}

static	int s_ser2net$ctl_release(struct inode *a_inode, struct file *a_filp)
{
	return	0;
}


static	ssize_t s_ser2net$ctl_read(struct file *a_filp, char __user *a_outbuf, size_t a_outsz, loff_t *a_loff)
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
			0;							/* Noging to do */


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
		/* To resolve:
		 * usercopy: Kernel memory exposure attempt detected from SLUB object 'xfrm_dst' (offset 36, size 95)!
		 * we copy firstly a log message to local buffer and after that copy to target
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
 *   DESCRIPTION: Handling IOCTL request to the /dev/bmf0 character device;
 *	performs controlling functions by handling of the I/O CTL Request.
 *
 *   INPUTS:
 *	{tbs}
 *
 *   OUTPUTS:
 *	{tbs}
 *
 *   RETURNS:
 *	VMK API status code
 */
static long	s_ser2net$ctl_ioctl(
		struct file *	a_fp,
		unsigned int	a_cmd,
		unsigned long	a_arg
			)
{
#if 0
unsigned char *l_argp, *l_cp;
unsigned l_rc, l_opcode = _IOC_NR(a_cmd);

	$TRACE("fp = %p, cmd = %#x, arg = %#lx, opcode = %#x", a_fp, a_cmd, a_arg, l_opcode);

	switch (l_opcode)
		{
		case	SER2NET$K_CTL_TRACE:
			p_ser2net_trace = (a_arg == 0);
			$LOG(KERN_NOTICE, "arg = %lu, set TRACE mode to = %s", a_arg, p_ser2net_trace ? "ON" : "OFF");
			return	0;

		case	SER2NET$K_CTL_GETINFO:
			return	0;

		}

	$LOG(KERN_NOTICE, "Illegal or illformed IOCTL request = %#x, arg = %#x", a_cmd, (unsigned int) a_arg);
#endif
	return	-EOPNOTSUPP;
}



static	ssize_t s_ser2net$ctl_write(struct file *a_filp, const char __user *a__user, size_t a_size, loff_t *a_loff)
{
	return	-ENOTSUPP;
}

static	__poll_t s_ser2net$ctl_poll(struct file *a_filp, struct poll_table_struct *a_ptbl)
{
int	l_rc;

	spin_lock(&s_logent_list_lock);
	l_rc = list_empty(&s_logent_list);
	spin_unlock(&s_logent_list_lock);

	return l_rc ? 0 : POLLIN;
}









/*
 * Device Function Table for the character-like device (/dev/bmf0) is supposed to be used to
 * performs monitoring and control actions by using IOCTL calls and normal I/O like:
 *	$ cat /dev/bmf0 <ENTER>
 *
 */
static const struct file_operations s_ser2net$ctl_ops =
{
		.owner	= THIS_MODULE,					/* An open /dev/ser2net holds the module */
	.unlocked_ioctl = s_ser2net$ctl_ioctl,
		.open	= s_ser2net$ctl_open,
		.release= s_ser2net$ctl_release,
		.poll	= s_ser2net$ctl_poll,
		.read	= s_ser2net$ctl_read,
		.write	= s_ser2net$ctl_write
};



static  int s_ser2net$ctl_init(void)
{
int	l_rc;

	if ( (l_rc = s_cre_logent_slab(LOGENT$SZ_DEFENT_NR, sizeof(LOGENT))))
		return	l_rc;


	/* Initialize a stuff to handling control function */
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

static  int s_ser2net$ctl_shut(void)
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
static void s_network_sk_data_ready (struct sock *a_sk)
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
 *	a_lsock:	A listening socket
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
 *	a_sock:		The new data socket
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
 *   DESCRIPTION: A main thread to performs transmiting data from <ser2net> buffer to remote peer, and receiving data from remote peer
 *	to <net2ser> buffer. Client mode: connect to the remote peer, reconnect after a failure. Hub mode (SER2NET$M_NET_HUB): listen
 *	on the local end-point, take a connection, a new connection replaces the current one. The data I/O is the same for both modes.
 *
 *   INPUTS:
 *	a_ser2net:	A context for serial device --- remote peer pair
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	NONE
 */
static int s_network_proc(void *a_data)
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
		 * Is there data for remote host is configured ? (the hub mode may listen on 0.0.0.0)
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
		if ( (l_len = s_iobuf_getfree(l_iobuf, &l_ptr)) )		/* Is there something from the network ? */
			{
			l_iov[IOV$K_CHUNK1].iov_base = l_ptr;			/* We expect at least one chunk of data from the ring  to be sent */
			l_iov[IOV$K_CHUNK1].iov_len  = l_len;
			l_iov_nr = 1;						/* We always use first element of IOV */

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
			else	{
				if ( (l_rc == -EAGAIN) || (l_rc == -EWOULDBLOCK) )
					{
					/* It's OK, Just no data to read */
					//l_do_loop_flag = 1;
					//$SHOW_INT(l_do_loop_flag);
					}
				else	{
					if ( l_rc == 0 )
						{
						$PUTMSG("<%s>: Remote peer: %pI4:%d, sock: %p --- close connection", l_ctx->devname,
								&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_sock);
						}
					else	{
						$PUTMSG( "<%s>: kernel_recvmsg(%pI4:%d, MSG_PEEK | MSG_DONTWAIT)->%d", l_ctx->devname,
							&l_ctx->sk.sin_addr, ntohs(l_ctx->sk.sin_port), l_rc);
						}

					s_network_sock_close(l_ctx, l_sock);
					l_sock = NULL;

					if ( !l_hub )
						s_network_pause(l_ctx, 1);		/* A peer that accepts and closes: no tight reconnect loop */

					continue;
					}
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
 *   DESCRIPTION: Allocate ser2net context for a caller.
 *	- lookup a <ser2net> context for a given <a_filep.path>
 *	- check status of the found context
 *	- put ser2net context into the a_filp.private_data
 *
 *   INPUTS:
 *	a_inode:
 *	a_filp:
 *
 *   OUTPUTS:
 *	a_filp:
 *
 *   RETURNS:
 *	<errno>
 */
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


static DEFINE_MUTEX(s_open_close_mutex);
static int s_serial_open(struct inode *a_inode, struct file *a_filp)
{
int l_rc;
SER2NET$CTX	*l_ctx;

	//$PUTMSG("a_inode: %p, a_filep: %p, .path=<%s>, .private_data=%p", a_inode, a_filp,
	//       a_filp->f_path.dentry->d_name.name,
	//       a_filp->private_data);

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

static int s_serial_release(struct inode *a_inode, struct file *a_filp)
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
 *   DESCRIPTION: Read data has been received from network leg.
 *	Be advised that we use variant: single producer - single consumer, so we don't need lock anything
 *
 *   INPUTS:
 *	a_filp:
 *	a_buf:
 *	a_count
 *	a_f_pos:
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	>= 0:	A number of data has been returned into the <a_buf>
 *	< 0:	<errno>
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

	$PUTMSG("<%s>: Do Read %ld octets ...", l_ctx->devname, a_count);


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


	$PUTMSG("<%s>: Read %ld octets", l_ctx->devname, l_len);

	return l_len;
}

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
	 * Send signal to weak-up a thread to send data over network
	 */
	l_ctx->outdata_seq += 1;
	wake_up_interruptible(&l_ctx->proc_que);

	$PUTMSG("<%s>: Wrote %ld (from: %ld) octets", l_ctx->devname, l_len, a_count);
	$PUTMSG("<%s>: Do Wake-up for  [proc_que: %p]", l_ctx->devname, &l_ctx->proc_que);

	return l_len;
}



static __poll_t	s_serial_poll(struct file *a_filp, struct poll_table_struct *a_ptbl)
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



static const struct termios s_default_termios = {
    /* c_iflag - input flags */
    .c_iflag = (IGNBRK |   /* ignore BREAK as a signal */
		BRKINT |   /* generate SIGINT on BREAK */
		IGNPAR |   /* ignore parity errors */
		ICRNL  |   /* translate CR to NL */
		IXON   |   /* enable XON/XOFF (output) */
		IXOFF),    /* enable XON/XOFF (input) */

    /* c_oflag - output flags */
    .c_oflag = (OPOST |    /* enable output post-processing */
		ONLCR),    /* translate NL to CR-NL */

    /* c_cflag - control flags */
    .c_cflag = (CS8   |    /* 8-bit data */
		CREAD |    /* enable the receiver */
		HUPCL),    /* hang up on close */

    /* c_lflag - local flags */
    .c_lflag = (ICANON |  /* canonical input */
		ECHO   |  /* echo input characters */
		ECHOE  |  /* echo ERASE */
		ECHOK  |  /* echo KILL (kill line) */
		ECHONL |  /* echo NL */
		ISIG),    /* signal characters (INTR, QUIT, SUSP) */

    .c_line  = N_TTY,      /* the standard line discipline */

    /* c_cc - control characters (NCCS = 32) */
    .c_cc[VINTR]    = 0x03,   /* Ctrl‑C */
    .c_cc[VQUIT]    = 0x1C,   /* Ctrl‑\ */
    .c_cc[VERASE]   = 0x7F,   /* DEL */
    .c_cc[VKILL]    = 0x15,   /* Ctrl‑U */
    .c_cc[VEOF]     = 0x04,   /* Ctrl‑D */
    .c_cc[VTIME]    = 0,      /* timeout (not used in canonical mode) */
    .c_cc[VMIN]     = 1,      /* at least 1 octet */
    .c_cc[VSWTC]    = 0,      /* (not used) */
    .c_cc[VSTART]   = 0x11,   /* Ctrl‑Q */
    .c_cc[VSTOP]    = 0x13,   /* Ctrl‑S */
    .c_cc[VSUSP]    = 0x1A,   /* Ctrl‑Z */
    .c_cc[VEOL]     = 0,      /* (not used) */
    .c_cc[VEOL2]    = 0,      /* (not used) */
    .c_cc[VREPRINT] = 0x12,   /* Ctrl‑R */
    .c_cc[VDISCARD] = 0x0F,   /* Ctrl‑O */
    .c_cc[VWERASE]  = 0x17,   /* Ctrl‑W */
    .c_cc[VLNEXT]   = 0x16,   /* Ctrl‑V */
    .c_cc[VEOL]     = 0,      /* (repeated, kept for compatibility) */
};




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

			if ( copy_to_user( (int __user *)a_arg,(l_rc = 0, &l_rc), sizeof(l_rc)))
				return -EFAULT;

			break;

		case TIOCGSERIAL:
		case TIOCSSERIAL:
		case FIONREAD:
			break;

		//default:
		//	return -ENOTTY;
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
 *   DESCRIPTION: Create the device class, then for every context: a char device /dev/ser2netNN and its network worker.
 *	On a failure everything created so far is removed again.
 *
 *   INPUTS:
 *	NONE
 *
 *   IMPLICIT INPUTS:
 *	p_ser2net_max
 *
 *   OUTPUTS:
 *	NONE
 *
 *   RETURNS:
 *	0 or negative error code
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
		 * Create worker thread to hand network I/O operations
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




static int __init s_module_init(void)
{
int	l_rc;
unsigned l_port;
char	*l_cp;

	$LOG(KERN_INFO, __MODULE__ " Rev: " __IDENT__ " %s", s_author_desc);

	$SHOW_INT(p_ser2net_trace);
	$SHOW_INT(p_ser2net_max);
	$SHOW_INT(p_ser2net_peer_nr);
	$SHOW_INT(p_ser2net_tmo);

	if ( (p_ser2net_max < 1) || (p_ser2net_max > SER2NET$K_MAXDEV) )		/* s_ser2net_ctxs[] has SER2NET$K_MAXDEV entries */
		{
		$LOG(KERN_ERR, "p_ser2net_max=%d is out of range 1-%d", p_ser2net_max, SER2NET$K_MAXDEV);
		return	-EINVAL;
		}

	if ( (p_ser2net_tmo < 0) || (p_ser2net_tmo > 3600) )
		{
		$LOG(KERN_ERR, "p_ser2net_tmo=%d is out of range 0-3600", p_ser2net_tmo);
		return	-EINVAL;
		}

	if ( p_ser2net_peer_nr > p_ser2net_max )
		{
		$LOG(KERN_ERR, "p_ser2net_peer has %d end-points for %d devices", p_ser2net_peer_nr, p_ser2net_max);
		return	-EINVAL;
		}

	for (int i = 0; i < p_ser2net_peer_nr; i++)
		{
		if ( !(l_cp = strnchr(p_ser2net_peer[i], 32, ':')) )		/* Expect <IP>:<port> */
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s> --- expect: <IP>:<port> pair", p_ser2net_peer[i]);
			return	-EINVAL;
			}

		*l_cp = '\0';								/* Convert IP-address part into internal representative */

		if ( !in4_pton(p_ser2net_peer[i], -1, (u8 *) &s_ser2net_ctxs[i].sk.sin_addr.s_addr, -1, NULL)
			|| (!s_ser2net_ctxs[i].sk.sin_addr.s_addr && !p_ser2net_hub) )	/* Hub: 0.0.0.0 is all interfaces */
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s> --- expect: <IP>:<port> pair", p_ser2net_peer[i]);
			return	-EINVAL;
			}

		l_cp += 1;							/* Convert TCP-port part to NBO */

		if ( kstrtouint(l_cp, 10, &l_port) || !l_port || (l_port > 65535) )
			{
			$LOG(KERN_ERR, "Illformed/illegal end-point: <%s> --- expect: <IP>:<port> pair", p_ser2net_peer[i]);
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
#if 1
	if ( (l_rc = s_ser2net_ctxs_init()) )
		{
		$LOG(KERN_ERR, "Initialization of context failed, errno: %d", l_rc);
		s_ser2net$ctl_shut();
		return	l_rc;
		}

#endif
	$LOG(KERN_INFO, "%d contexts is initialized", p_ser2net_max);

	return	0;
}


static void __exit s_module_exit(void)
{
	s_ser2net_ctxs_shut(p_ser2net_max);
	s_ser2net$ctl_shut();

	$LOG(KERN_INFO, "Unloaded");
}

module_init(s_module_init);
module_exit(s_module_exit);




#else


#endif
