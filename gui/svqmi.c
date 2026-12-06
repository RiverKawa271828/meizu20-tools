/* SPDX-License-Identifier: GPL-3.0-or-later */
/* svqmi — see svqmi.h for the why and the wire truths. */
#include "svqmi.h"

#include <errno.h>
#include <linux/qrtr.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef AF_QIPCRTR
#define AF_QIPCRTR 42
#endif

#define LOC_SERVICE 16 /* QMI_SERVICE_LOC */

/* --- QMI LOC message ids / TLV ids / values (libqmi data/qmi-service-loc.json) --- */
#define MSG_REG_EVENTS 0x0021
#define MSG_START 0x0022
#define MSG_STOP 0x0023
#define MSG_SV_INFO 0x0025
#define MSG_OP_MODE 0x004A

#define TLV_MASK 0x01
#define TLV_SESSION_ID 0x01
#define TLV_FIX_RECURRENCE 0x10
#define TLV_CLIENT_STRING 0x10
#define TLV_CLIENT_TYPE 0x11
#define TLV_INTERMEDIATE 0x12
#define TLV_MIN_INTERVAL 0x13
#define TLV_OP_MODE 0x01
#define TLV_SV_LIST 0x10
#define TLV_RESULT 0x02

#define CLIENT_TYPE_AFW 1
#define OP_MODE_MSB 2
#define FIX_RECURRENCE_PERIODIC 1
#define INTERMEDIATE_DISABLE 2

/* Full stock event mask: loc_open with mQmiMask=0x71220e060a24b. The low
 * 32 bits are the classic registration flags; the 0x71220 family in the
 * upper word carries the SV-info gate libqmi's 32-bit enum can't name. */
#define STOCK_MASK 0x00071220E060A24BULL
/* registration mask, settable for headless mask-matrix experiments
 * (svqmi_set_mask; the GUI keeps the stock full mask) */
static unsigned long long svqmi_mask = STOCK_MASK;

void svqmi_set_mask(unsigned long long mask)
{
	svqmi_mask = mask;
}

/* one SV list element, 28 bytes packed:
 * [u32 valid][u32 system][u16 id][u8 health][u32 status][u8 navdata]
 * [f32 elevation][f32 azimuth][f32 snr] */
#define SV_ELEM_SIZE 28
#define SYS_GPS 1
#define SYS_GALILEO 2
#define SYS_SBAS 3
#define SYS_COMPASS 4
#define SYS_GLONASS 5

#define MAX_CLIENTS 4
struct svqmi {
	int fd;
	int loc_found;
	unsigned loc_node, loc_port;
	unsigned short txn;
	char name[8];
	svqmi_report_fn report;
	void *ud;
	svqmi_log_fn log;
	void *log_ud;
};
static struct svqmi S[MAX_CLIENTS];

static struct svqmi *by_fd(int fd)
{
	for (int i = 0; i < MAX_CLIENTS; i++)
		if (S[i].fd == fd && fd >= 0)
			return &S[i];
	return NULL;
}

static void slog(struct svqmi *c, const char *fmt, ...)
{
	va_list ap;
	char line[256];
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (c && c->log)
		c->log(c->log_ud, line);
}

/* --- little-endian builders (wire is LE everywhere) --- */
static void put_le16(uint8_t *b, unsigned v)
{
	b[0] = v & 0xff;
	b[1] = (v >> 8) & 0xff;
}
static void put_le32(uint8_t *b, uint32_t v)
{
	put_le16(b, v);
	put_le16(b + 2, v >> 16);
}
static void put_le64(uint8_t *b, uint64_t v)
{
	put_le32(b, (uint32_t)v);
	put_le32(b + 4, (uint32_t)(v >> 32));
}
static unsigned get_le32(const uint8_t *b)
{
	return b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24;
}
static float get_f32(const uint8_t *b)
{
	float f;
	memcpy(&f, b, 4); /* device is LE; wire is LE */
	return f;
}

/* TLV into buf, returns bytes appended */
static unsigned put_tlv(uint8_t *b, uint8_t type, const uint8_t *v,
			unsigned len)
{
	b[0] = type;
	put_le16(b + 1, len);
	if (len)
		memcpy(b + 3, v, len);
	return 3 + len;
}
static unsigned put_tlv_u8(uint8_t *b, uint8_t type, uint8_t v)
{
	return put_tlv(b, type, &v, 1);
}
static unsigned put_tlv_u32(uint8_t *b, uint8_t type, uint32_t v)
{
	uint8_t tmp[4];
	put_le32(tmp, v);
	return put_tlv(b, type, tmp, 4);
}
static unsigned put_tlv_u64(uint8_t *b, uint8_t type, uint64_t v)
{
	uint8_t tmp[8];
	put_le64(tmp, v);
	return put_tlv(b, type, tmp, 8);
}

/* request frame: [flags=0][txn LE][msg LE][tlv_len LE][TLVs] — no QMUX
 * header on QRTR transports */
static unsigned build_req(uint8_t *b, struct svqmi *c, uint16_t msg,
			  const uint8_t *tlvs, unsigned tlv_len)
{
	if (++c->txn == 0)
		c->txn = 1;
	b[0] = 0x00;
	put_le16(b + 1, c->txn);
	put_le16(b + 3, msg);
	put_le16(b + 5, tlv_len);
	if (tlv_len)
		memcpy(b + 7, tlvs, tlv_len);
	return 7 + tlv_len;
}

static void send_svc(struct svqmi *c, const uint8_t *frame, unsigned len)
{
	struct sockaddr_qrtr to = { .sq_family = AF_QIPCRTR,
				    .sq_node = c->loc_node,
				    .sq_port = c->loc_port };
	if (sendto(c->fd, frame, len, 0, (struct sockaddr *)&to, sizeof(to)) <
	    0) {
		slog(c, "sendto failed: %s", strerror(errno));
		return;
	}
}

/* pipeline REG_EVENTS -> SET_OPERATION_MODE -> START (in-order per
 * client; each answer is logged on drain) */
static void pipeline_requests(struct svqmi *c)
{
	uint8_t b[128];
	uint8_t t[96];
	unsigned n, off;

	/* REG_EVENTS: mask (u64!) + client string id + client type AFW */
	n = put_tlv_u64(t, TLV_MASK, svqmi_mask);
	off = n;
	n += put_tlv(t + off, TLV_CLIENT_STRING, (const uint8_t *)c->name,
		     strlen(c->name));
	n += put_tlv_u32(t + off + n - off, TLV_CLIENT_TYPE, CLIENT_TYPE_AFW);
	send_svc(c, b, build_req(b, c, MSG_REG_EVENTS, t, n));

	send_svc(c, b, build_req(b, c, MSG_OP_MODE,
				 t, put_tlv_u32(t, TLV_OP_MODE, OP_MODE_MSB)));

	/* START: session id 1, periodic fixes, no intermediate reports,
	 * 1s between position reports (same shape as svprobe/libqmi) */
	n = put_tlv_u8(t, TLV_SESSION_ID, 1);
	off = n;
	n += put_tlv_u32(t + off, TLV_FIX_RECURRENCE, FIX_RECURRENCE_PERIODIC);
	n += put_tlv_u32(t + off + n - off, TLV_INTERMEDIATE,
			 INTERMEDIATE_DISABLE);
	n += put_tlv_u32(t + off + n - off, TLV_MIN_INTERVAL, 1000);
	send_svc(c, b, build_req(b, c, MSG_START, t, n));

	slog(c, "requests pipelined (REG/OPMODE/START, mask %012llx)",
	     svqmi_mask);
}

static void handle_ctrl(struct svqmi *c, const uint8_t *b, unsigned len)
{
	/* qrtr_ctrl_pkt: [u32 cmd LE] union{ server{service,instance,node,
	 * port}, client{node,port} } — 8 or 20 bytes packed */
	if (len != 8 && len != 20)
		return;
	unsigned cmd = get_le32(b);
	if (cmd != 4 /* QRTR_TYPE_NEW_SERVER */)
		return;
	unsigned service = get_le32(b + 4);
	if (service != LOC_SERVICE)
		return;
	unsigned node = get_le32(b + 12), port = get_le32(b + 16);
	if (c->loc_found && c->loc_node == node && c->loc_port == port)
		return;
	c->loc_node = node;
	c->loc_port = port;
	slog(c, "LOC service at %u:%u%s", node, port,
	     c->loc_found ? " (re-announced: engine restart?)" : "");
	c->loc_found = 1;
	/* first discovery or a moved endpoint: (re)send the registration
	 * pipeline — a re-announcement means the engine dropped our
	 * client along with the old service */
	pipeline_requests(c);
}

static void handle_sv_info(struct svqmi *c, const uint8_t *tlv_val,
			   unsigned tlv_len)
{
	if (tlv_len < 1)
		return;
	unsigned n = tlv_val[0];
	if (1 + n * SV_ELEM_SIZE > tlv_len)
		return;
	struct svqmi_report r;
	memset(&r, 0, sizeof(r));
	r.total = n;
	for (unsigned i = 0; i < n; i++) {
		const uint8_t *e = tlv_val + 1 + i * SV_ELEM_SIZE;
		unsigned system = get_le32(e + 4);
		float snr = get_f32(e + 24);
		switch (system) {
		case SYS_GPS: r.gps++; break;
		case SYS_GLONASS: r.glo++; break;
		case SYS_COMPASS: r.bds++; break;
		case SYS_GALILEO: r.gal++; break;
		case SYS_SBAS: r.sbas++; break;
		default: r.other++; break;
		}
		if (snr > r.max_snr)
			r.max_snr = snr;
	}
	if (c->report)
		c->report(c->ud, &r);
}

/* walk QMI TLVs of an indication/response body */
static void handle_qmi(struct svqmi *c, const uint8_t *b, unsigned len)
{
	if (len < 7)
		return;
	unsigned flags = b[0];
	unsigned txn = b[1] | b[2] << 8;
	unsigned msg = b[3] | b[4] << 8;
	unsigned tlv_len = b[5] | b[6] << 8;
	if (7 + tlv_len > len)
		return;
	(void)txn;
	if (flags == 0x04 && msg != MSG_SV_INFO) {
		/* unknown indication: walk TLVs so the log identifies the
		 * payload structure (vendor SV carrier hunt, 2026-12-06) */
		static int blk_dumped = 0;
		const uint8_t *t = b + 7;
		unsigned left = tlv_len;
		const uint8_t *big = NULL;
		unsigned big_len = 0;
		unsigned big_type = 0;
		for (int i = 0; i < 32 && left >= 3; i++) {
			unsigned tl = t[1] | t[2] << 8;
			if (3 + tl > left)
				break;
			if (tl > big_len) {
				big_len = tl;
				big = t + 3;
				big_type = t[0];
			}
			if (tl <= 12) {
				char hx[27];
				unsigned k;
				for (k = 0; k < tl; k++)
					sprintf(hx + 3 * k, "%02x ", t[3 + k]);
				hx[3 * k] = 0;
				slog(c, "ind 0x%x tlv 0x%x len %u: %s",
				     msg, t[0], tl, hx);
			} else {
				slog(c, "ind 0x%x tlv 0x%x len %u", msg,
				     t[0], tl);
			}
			if (t[0] == 0x1b && !blk_dumped) {
				/* first per-SV block of the 0xe6 carrier,
				 * raw: decode offline once */
				char big[3 * 108 + 1];
				unsigned n2 = 108;
				if (3 + n2 > left)
					n2 = left - 3;
				for (unsigned k2 = 0; k2 < n2; k2++)
					sprintf(big + 3 * k2, "%02x ", t[k2]);
				big[3 * n2] = 0;
				slog(c, "0xe6 blk0 %s", big);
				blk_dumped = 1;
			}
			t += 3 + tl;
			left -= 3 + tl;
		}
		if (big && big_len > 64) {
			/* interior sample of the big TLV: header + a
			 * suspected per-SV record boundary */
			char hx[97];
			unsigned k;
			for (k = 0; k < 32; k++)
				sprintf(hx + 3 * k, "%02x ", big[k]);
			hx[3 * 32] = 0;
			slog(c, "ind 0x%x tlv 0x%x[%u] head %s", msg,
			     big_type, big_len, hx);
			/* stride probe: bytes at the first 28B marks */
			for (unsigned off = 0;
			     off + 28 <= big_len && off < 3 * 28; off += 28) {
				for (k = 0; k < 8; k++)
					sprintf(hx + 3 * k, "%02x ",
						big[off + k]);
				hx[3 * 8] = 0;
				slog(c, "  +%u %s", off, hx);
			}
		}
	}
	if (flags == 0x04 && msg == MSG_SV_INFO) {
		/* find TLV SV_LIST */
		const uint8_t *t = b + 7;
		unsigned left = tlv_len;
		while (left >= 3) {
			unsigned tl = t[1] | t[2] << 8;
			if (3 + tl > left)
				break;
			if (t[0] == TLV_SV_LIST)
				handle_sv_info(c, t + 3, tl);
			t += 3 + tl;
			left -= 3 + tl;
		}
	} else if (flags == 0x02) {
		/* response: parse the mandatory result TLV 0x02
		 * [u16 qmi_result][u16 qmi_error] and, for LOC, the status
		 * TLV 0x01 [u32] if present */
		const uint8_t *t = b + 7;
		unsigned left = tlv_len;
		int qmi_res = -1, qmi_err = -1;
		unsigned loc_status = 0;
		int have_loc = 0;
		while (left >= 3) {
			unsigned tl = t[1] | t[2] << 8;
			if (3 + tl > left)
				break;
			if (t[0] == TLV_RESULT && tl >= 4) {
				qmi_res = t[3] | t[4] << 8;
				qmi_err = t[5] | t[6] << 8;
			} else if (t[0] == 0x01 && tl >= 4) {
				loc_status = get_le32(t + 3);
				have_loc = 1;
			}
			t += 3 + tl;
			left -= 3 + tl;
		}
		if (qmi_res != 0)
			slog(c, "response msg 0x%x FAILED qmi=%d err=%d%s "
				"loc_status=%u", msg, qmi_res, qmi_err,
				have_loc ? "" : " (no loc status)",
				loc_status);
		else
			slog(c, "response msg 0x%x ok%s%u", msg,
			     have_loc ? " loc_status=" : "", loc_status);
	}
}

void svqmi_drain(int fd)
{
	struct svqmi *c = by_fd(fd);
	if (!c)
		return;
	uint8_t buf[4096];
	for (;;) {
		struct sockaddr_qrtr from;
		socklen_t fl = sizeof(from);
		ssize_t n = recvfrom(fd, buf, sizeof(buf), 0,
				     (struct sockaddr *)&from, &fl);
		if (n < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				return;
			if (errno == EINTR)
				continue;
			slog(c, "recvfrom failed: %s", strerror(errno));
			return;
		}
		/* control packets start with a small LE32 command and have
		 * no transaction; QMI frames carry our nonzero txn at
		 * bytes[1..2] — disambiguate by length + zero txn */
		if ((n == 8 || n == 20) && buf[1] == 0 && buf[2] == 0 &&
		    buf[3] == 0) {
			handle_ctrl(c, buf, (unsigned)n);
			continue;
		}
		handle_qmi(c, buf, (unsigned)n);
	}
}

int svqmi_open(const char *client_name, svqmi_report_fn report, void *ud,
	       svqmi_log_fn log, void *log_ud)
{
	struct svqmi *c = NULL;
	for (int i = 0; i < MAX_CLIENTS; i++)
		if (S[i].fd < 0) {
			c = &S[i];
			break;
		}
	if (!c)
		return -ENOSPC;

	int fd = socket(AF_QIPCRTR, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
			0);
	if (fd < 0)
		return -errno;
	/* No explicit bind: the kernel seeds us.sq_node = qrtr_local_nid at
	 * socket creation and qrtr_bind() rejects any other node, so
	 * bind{0,0} is a guaranteed -EINVAL (device-measured 2026-12-06;
	 * upstream shape since qrtr's nameservice moved in-kernel). The
	 * first sendto() autobinds us to {local_nid, ephemeral port},
	 * which is exactly what we want. */

	memset(c, 0, sizeof(*c));
	c->fd = fd;
	c->report = report;
	c->ud = ud;
	c->log = log;
	c->log_ud = log_ud;
	snprintf(c->name, sizeof(c->name), "%s", client_name);
	c->txn = 0; /* build_req pre-increments: first request uses 1 */

	/* NEW_LOOKUP broadcast: kernel name service answers with matching
	 * NEW_SERVER ctrl packets on this socket */
	uint8_t pkt[20];
	put_le32(pkt, 10 /* QRTR_TYPE_NEW_LOOKUP */);
	put_le32(pkt + 4, LOC_SERVICE);
	put_le32(pkt + 8, 0); /* instance: any */
	put_le32(pkt + 12, 0);
	put_le32(pkt + 16, 0);
	struct sockaddr_qrtr to = { .sq_family = AF_QIPCRTR,
				    .sq_node = 0xffffffff /* QRTR_NODE_BCAST */,
				    .sq_port = 0xfffffffe /* QRTR_PORT_CTRL */ };
	if (sendto(fd, pkt, sizeof(pkt), 0, (struct sockaddr *)&to,
		   sizeof(to)) < 0) {
		int e = errno;
		close(fd);
		memset(c, 0, sizeof(*c));
		c->fd = -1;
		return -e;
	}
	return fd;
}

void svqmi_stop(int fd)
{
	struct svqmi *c = by_fd(fd);
	if (!c)
		return;
	if (c->loc_found) {
		uint8_t b[16], t[4];
		send_svc(c, b, build_req(b, c, MSG_STOP,
					 t, put_tlv_u8(t, TLV_SESSION_ID, 1)));
	}
	close(fd);
	memset(c, 0, sizeof(*c));
	c->fd = -1;
}

/* static table init: fd -1 = free slot */
__attribute__((constructor)) static void svqmi_init(void)
{
	for (int i = 0; i < MAX_CLIENTS; i++)
		S[i].fd = -1;
}
