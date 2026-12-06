/*
**++
**
**  MODULE: SER2NET-DEFS,  IDENT: X.01-02,  REV: 01.02.00
**
**  FACILITY: A yet another Linux driver to pass serial I/O over network
**
**  ENVIRONMENT: Linux kernel
**
**  DESCRIPTION: Data structures and constant definitions of the SER2NET driver: the I/O ring and its routines,
**	the device context, the codes of the control requests.
**
**  AUTHORS: StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  13-JAN-2026
**
**  MODIFICATION HISTORY:
**
**	 6-DEC-2026	RRL	X.01-01: The I/O ring: free-running <head>/<tail> with acquire/release, no <fl_full>, no reset;
**				s_iobuf_getdata2(); the context: ser2net_drop_to/seq, sk_data_ready_orig. SER2NET$WATCHDOG.
**
**	 6-DEC-2026	RRL	X.01-02 / REV: 01.02.00 - A style pass, no change of the code: the MODULE/IDENT/REV line,
**				a routine header for s_iobuf_getdata(), comments to the constants, the flags and the
**				context fields (what is used and what is not), the control codes are marked as not
**				implemented; the unused $IPv4_BYTES/$IPv4_ADDR macros are removed.
**
**--
*/

#ifndef	__SERIAL2NET_DEFS__
#define __SERIAL2NET_DEFS__	1


#include	<linux/mutex.h>
#include	<linux/wait.h>
#include	<net/sock.h>

#define	SER2NET$K_MAXDEV	32				/* The maximum of the /dev/ser2netNN devices (p_ser2net_max) */
#define	SER2NET$SZ_DEVNAME	32				/* The room for a device name */
#define SER2NET$T_DEVNAME	"ser2net"			/* The class name and the prefix of the device names */
#define SER2NET$SZ_IOBUF	4096				/* The size of an I/O ring, a power of 2 */
#define SER2NET$K_SNDTMO	5				/* Seconds: send/connect timeout of the worker's sockets */
#define SER2NET$K_DEFTMO	15				/* Seconds: default of p_ser2net_tmo (dead connection detection) */


#ifdef	__SER2NET_KERNEL



/*
 * A ring of one producer and one consumer without locks: each side moves only its own counter, nobody resets the ring
 * while the other side may use it (open and close ask the worker to drop the old <ser2net> data, see s_ser2net_drop()).
 * <head> (the consumer) and <tail> (the producer) are free-running counters, an index in <data> is a counter modulo
 * SER2NET$SZ_IOBUF (a power of 2); <tail> - <head> is the amount of data, so a full ring and an empty one differ without
 * a flag both sides would write. Every routine takes the counter of the other side once (smp_load_acquire), so a value
 * that moves under it cannot make a negative or an oversized length; a side publishes its counter by smp_store_release()
 * after it has copied the data.
 */
typedef struct ser2net_iobuf_t {
	unsigned	head,					/* Consumer: the next octet to take */
			tail;					/* Producer: the next octet to put */
	char		data[SER2NET$SZ_IOBUF];
} SER2NET$IOBUF;

static_assert( !(SER2NET$SZ_IOBUF & (SER2NET$SZ_IOBUF - 1)), "SER2NET$SZ_IOBUF must be a power of 2");

#define	SER2NET$M_IOBUF		(SER2NET$SZ_IOBUF - 1)

/*
 * The stall watchdog of a worker (s_network_stalled()): the socket it watches, the last <snd_una> seen and since when there is no progress
 */
typedef struct ser2net_watchdog_t {
	struct socket	*sock;
	u32		una;
	unsigned long	stamp;					/* jiffies: the first check that saw no progress */
	int		stalling;				/* 1 - <stamp> is set, no progress since */
} SER2NET$WATCHDOG;


/*
 *  DESCRIPTION: Check for data in the given ring (either side may call it, the answer may be stale at once)
 *
 *  INPUTS:
 *	a_iobuf:	Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	NONE
 *
 *  RETURNS:
 *	0:	No data
 *	1:	There are data in the ring
 */
static inline size_t s_iobuf_isdata (
		SER2NET$IOBUF	*a_iobuf
		)
{
	return	READ_ONCE(a_iobuf->tail) != READ_ONCE(a_iobuf->head);
}



/*
 *  DESCRIPTION: Producer: return the continuous free space in the ring: from <tail> up to the end of the data area
 *	or up to <head>, what comes first.
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	a_free:		The address of the first free octet in the ring
 *
 *  RETURNS:
 *	Size of the space (0 - the ring is full)
 */
static inline int s_iobuf_getfree (
		SER2NET$IOBUF	*a_ring,
			char	**a_free
		)
{
unsigned	l_head = smp_load_acquire(&a_ring->head),			/* The consumer has done with the data before it */
		l_tail = a_ring->tail,
		l_idx = l_tail & SER2NET$M_IOBUF;

	*a_free = &a_ring->data[l_idx];

	return	min_t(unsigned, SER2NET$SZ_IOBUF - (l_tail - l_head), SER2NET$SZ_IOBUF - l_idx);
}

/*
 *  DESCRIPTION: Producer: publish <a_count> octets put into the space returned by s_iobuf_getfree()
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *	a_count:	A count of the octets put into the ring
 *
 *  OUTPUTS:
 *	NONE
 *
 *  RETURNS:
 *	NONE
 */
static inline void s_iobuf_adjfree (
		SER2NET$IOBUF	*a_ring,
			int	a_count
		)
{
	smp_store_release(&a_ring->tail, a_ring->tail + a_count);		/* The data are in place before the new <tail> */
}



/*
 *  DESCRIPTION: Consumer: return the data in the ring: the continuous piece at <head>, and the length of the second
 *	piece at the start of the data area when the data wrap around the end, both from one look at <tail>.
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	a_data:		The address of the first piece
 *	a_len2:		(optional) Length of the second piece (at a_ring->data), 0 - no wrap
 *
 *  RETURNS:
 *	Length of the first piece (0 - the ring is empty)
 */
static inline int s_iobuf_getdata2 (
		SER2NET$IOBUF	*a_ring,
			char	**a_data,
			int	*a_len2
		)
{
unsigned	l_tail = smp_load_acquire(&a_ring->tail),			/* The producer has put the data before it */
		l_head = a_ring->head,
		l_idx = l_head & SER2NET$M_IOBUF,
		l_used = l_tail - l_head,
		l_len1 = min_t(unsigned, l_used, SER2NET$SZ_IOBUF - l_idx);

	*a_data = &a_ring->data[l_idx];

	if ( a_len2 )
		*a_len2 = l_used - l_len1;

	return	l_len1;
}

/*
 *  DESCRIPTION: Consumer: return the continuous piece of data at <head> (the part after a wrap is not counted)
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	a_data:		The address of the piece
 *
 *  RETURNS:
 *	Length of the piece (0 - the ring is empty)
 */
static inline int s_iobuf_getdata (
		SER2NET$IOBUF	*a_ring,
			char	**a_data
		)
{
	return	s_iobuf_getdata2(a_ring, a_data, NULL);
}

/*
 *  DESCRIPTION: Consumer: release <a_count> octets taken from the ring
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *	a_count:	A count of the taken octets
 *
 *  OUTPUTS:
 *	NONE
 *
 *  RETURNS:
 *	NONE
 */
static inline void s_iobuf_adjdata (
		SER2NET$IOBUF	*a_ring,
			int	a_count
		)
{
	smp_store_release(&a_ring->head, a_ring->head + a_count);		/* The data are taken before the space is given back */
}



enum {
	SER2NET$M_SER_OPEN = (1 << 0),			/* The device is open by a process */
	SER2NET$M_NET_OPEN = (1 << 1),			/* Not used */
	SER2NET$M_NET_HUB = (1 << 2),			/* Hub mode: the end-point is a local TCP-listener */
};

enum {
	SER2NET$K_SEQ_CUR = 0,				/* indata_seq[]: bumped by the worker when <net2ser> has data */
	SER2NET$K_SEQ_OLD,				/*  --//-- the value the reader has seen last */

	SER2NET$K_SEQ_MAX
};


typedef struct ser2net_ctx_t {
	int	flags;					/* SER2NET$M_* */

	char	devname[SER2NET$SZ_DEVNAME + 1];	/* Device name like "ser2netXX" */


	SER2NET$IOBUF	ser2net,			/* I/O buffer for serial-to-network direction */
			net2ser;			/*  --//--        network-to-serial --//--    */

	struct wait_queue_head proc_que,		/* The worker waits here: data to send, a socket event, an open */
			readq;				/* read() and poll() wait here for data in <net2ser> */

	struct sockaddr_in sk;				/* The end-point: a remote peer, or a local address in the hub mode */

	struct task_struct *net_task;			/* A kernel thread to perform the network I/O */

		dev_t	devt;
	struct cdev	scdev;

	struct tty_struct tty;				/* Only <termios> is used: TCGETS/TCSETS keep it, nothing applies it */


	int		skread_seq,			/* Bumped on a socket event and when read() frees space in <net2ser> */
			indata_seq[SER2NET$K_SEQ_MAX],	/* See SER2NET$K_SEQ_* */
			outdata_seq;			/* Bumped by write() */

	unsigned	ser2net_drop_to,			/* s_ser2net_drop(): the worker drops <ser2net> up to it */
			ser2net_drop_seq;			/*  --//-- a request, the worker takes it on change */

	void		(*sk_data_ready_orig)(struct sock *);	/* The callback of a socket before s_network_sock_hook() */
} SER2NET$CTX;


#endif	/* __SER2NET_KERNEL */


/*
 * The codes of the control requests to /dev/ser2net. Reserved: the driver does not implement them,
 * an ioctl() on /dev/ser2net returns EOPNOTSUPP.
 */
enum {
	SER2NET$K_CTL_GETINFO = 0,			/* Get general information about the module */
	SER2NET$K_CTL_TRACE,				/* Set TRACE=ON|OFF */
	SER2NET$K_CTL_SETDVI,				/* Set Device Information vector for specified <ser2netXX> */
	SER2NET$K_CTL_GETDVI,				/* Get --//-- */


	SER2NET$K_CTL_EOL				/* End-of-list marker */
};

#define	IOCTL$K_GETINFO		_IOWR(135,	SER2NET$K_CTL_GETINFO, char *)
#define	IOCTL$K_TRACE		_IO(135,	SER2NET$K_CTL_TRACE, int)
#define	IOCTL$K_SETDVI		_IOWR(135,	SER2NET$K_CTL_SETDVI, char *)
#define	IOCTL$K_GETDVI		_IOWR(135,	SER2NET$K_CTL_GETDVI, char *)



#endif	/* __SERIAL2NET_DEFS__ */
