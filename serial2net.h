/*
**++
**
**  FACILITY: A yet another Linux driver to pass serial I/O over network
**
**  ENVIRONMENT: Linux
**
**  DESCRIPTION: Data Srtuctures and constant definitions is supposed to be used across all  modules
**
**
**  AUTHORS: Ruslan R. (The BadAss Sysman) Laishev
**
**  CREATION DATE:  13-JAN-2026
**
**  MODIFICATION HISTORY:
**
**	 6-DEC-2026	RRL	X.01-01: The I/O ring: free-running <head>/<tail> with acquire/release, no <fl_full>, no reset;
**				s_iobuf_getdata2(); the context: ser2net_drop_to/seq, sk_data_ready_orig. SER2NET$WATCHDOG.
**
**--
*/

#ifndef	__SERIAL2NET_DEFS__
#define __SERIAL2NET_DEFS__	1


#include	<linux/mutex.h>
#include	<linux/wait.h>
#include	<net/sock.h>

#define	SER2NET$K_MAXDEV	32
#define	SER2NET$SZ_DEVNAME	32
#define SER2NET$T_DEVNAME	"ser2net"
#define SER2NET$SZ_IOBUF	4096
#define SER2NET$K_SNDTMO	5			/* Seconds: send/connect timeout of the worker's sockets */
#define SER2NET$K_DEFTMO	15			/* Seconds: default of p_ser2net_tmo (dead connection detection) */


#ifdef	__SER2NET_KERNEL



/*
 * A ring of one producer and one consumer without locks: each side moves only its own counter, nobody resets the ring
 * while the other side may use it (open/close ask the worker to drop the old <ser2net> data, see s_ser2net_drop()). <head> (the consumer) and <tail> (the producer) are free-running
 * counters, an index in <data> is a counter modulo SER2NET$SZ_IOBUF (a power of 2); <tail> - <head> is the amount of data,
 * so a full ring and an empty one differ without a flag both sides would write. Every routine takes the counter of the other
 * side once (smp_load_acquire), so a value that moves under it cannot make a negative or an oversized length; a side publishes
 * its counter by smp_store_release() after it has copied the data.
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
 *   DESCRIPTION: Check for data in the given buffer
 *
 *   INPUTS:
 *	a_iobuf:	A buffer to check
 *
 *   OUTPUTS:
 *	NONE:
 *
 *   RETURNS:
 *	0:	No data
 *	1:	Data is in buffer
 */
static inline size_t s_iobuf_isdata(
		SER2NET$IOBUF	*a_iobuf
		)
{
	return	READ_ONCE(a_iobuf->tail) != READ_ONCE(a_iobuf->head);
}



/*
 *  DESCRIPTION: Producer: return a continuous free space in the I/O buffer
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	a_free:		An address of first free byte in the buffer
 *
 *  RETURNS:
 *	Size of the space (0 - the buffer is full)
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
 *	a_count:	A count of has been used octets in the buffer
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
 *  DESCRIPTION: Consumer: return the data in the I/O buffer: the continuous piece at <head>, and the length of the second
 *	piece at the start of the buffer when the data wrap around the end, both from one look at <tail>.
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *
 *  OUTPUTS:
 *	a_data:		An address of the first piece
 *	a_len2:		(optional) Length of the second piece (at a_ring->data), 0 - no wrap
 *
 *  RETURNS:
 *	Length of the first piece (0 - the buffer is empty)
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

static inline int s_iobuf_getdata (
		SER2NET$IOBUF	*a_ring,
			char	**a_data
		)
{
	return	s_iobuf_getdata2(a_ring, a_data, NULL);
}

/*
 *  DESCRIPTION: Consumer: release <a_count> octets taken from the buffer
 *
 *  INPUTS:
 *	a_ring:		Address of the ring I/O buffer
 *	a_count:	A count of taken octets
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
	SER2NET$M_SER_OPEN = (1 << 0),
	SER2NET$M_NET_OPEN = (1 << 1),
	SER2NET$M_NET_HUB = (1 << 2),
};

enum {
	SER2NET$K_SEQ_CUR = 0,
	SER2NET$K_SEQ_OLD,

	SER2NET$K_SEQ_MAX
};


typedef struct ser2net_ctx_t {
	int	flags;

	char	devname[SER2NET$SZ_DEVNAME + 1];	/* Device name like "ser2netXX" */


	SER2NET$IOBUF	ser2net,			/* I/O buffer for serial-to-network direction */
			net2ser;			/*  --//--        network-to-serial --//--    */

	struct wait_queue_head proc_que,		/* Outgoing data in the <ser2net> buffer is ready */
			readq;				/* Incoming data in the <net2ser> buffer is ready */

	struct sockaddr_in sk;				/* Socket for remote peer */

	struct task_struct *net_task;			/* A task\thread to performs network I/O */

		dev_t	devt;
	struct cdev	scdev;

	struct tty_struct tty;


	int		skread_seq,
			indata_seq[SER2NET$K_SEQ_MAX],
			outdata_seq;

	unsigned	ser2net_drop_to,			/* s_ser2net_drop(): the worker drops <ser2net> up to it */
			ser2net_drop_seq;			/*  --//-- a request, the worker takes it on change */

	void		(*sk_data_ready_orig)(struct sock *);	/* The callback of a socket before s_network_sock_hook() */
} SER2NET$CTX;


#endif	/* __SER2NET_KERNEL */


enum {
	SER2NET$K_CTL_GETINFO = 0,			/* Get generaL about of the module */
	SER2NET$K_CTL_TRACE,				/* Set TRACE=ON|OFF */
	SER2NET$K_CTL_SETDVI,				/* Set Device Information vector for specified <ser2netXX>*/
	SER2NET$K_CTL_GETDVI,				/* Get --//-- */


	SER2NET$K_CTL_EOL				/* End-of-list marker */
};

#define	IOCTL$K_GETINFO		_IOWR(135,	SER2NET$K_CTL_GETINFO, char *)
#define	IOCTL$K_TRACE		_IO(135,	SER2NET$K_CTL_TRACE, int)
#define	IOCTL$K_SETDVI		_IOWR(135,	SER2NET$K_CTL_SETDVI, char *)
#define	IOCTL$K_GETDVI		_IOWR(135,	SER2NET$K_CTL_GETDVI, char *)



#ifndef $IPv4_BYTES
#define $IPv4_BYTES_FMT "%u.%u.%u.%u"
#define $IPv4_BYTES(addr) \
		(uint8_t) ((addr) & 0xFF), \
		(uint8_t) (((addr) >> 8) & 0xFF),\
		(uint8_t) (((addr) >> 16) & 0xFF),\
		(uint8_t) (((addr) >> 24) & 0xFF)
#endif

#ifndef $IPv4_ADDR
#define $IPv4_ADDR(a,b,c,d) htonl(( \
    ((uint32_t)(a) << 24) | \
    ((uint32_t)(b) << 16) | \
    ((uint32_t)(c) <<  8) | \
    ((uint32_t)(d)      )) \
)

#endif



#endif	/* __SERIAL2NET_DEFS__ */
