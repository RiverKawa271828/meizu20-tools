/* SPDX-License-Identifier: GPL-3.0-or-later */
/* svqmi — raw AF_QIPCRTR QMI LOC side-channel for the BeiDou/GNSS
 * constellation page.
 *
 * Why this exists: the modem's LOC engine emits per-constellation "GNSS SV
 * info" indications (msg id 0x25) only to clients registered with the full
 * event mask. libqmi's wire format is a u64 mask, but its typed API takes a
 * 32-bit enum, so the stock upper bits (0x71220 << 32 — the SV-info enable
 * family) can never be set through it (measured 2026-12-06: NURA + low-32
 * mask 0xE060A24B yields position reports but no SV info; the raw 48-bit
 * mask 0x71220e060a24b — the value stock's loc_open uses — yields SV
 * records). So the GUI runs this tiny hand-rolled QRTR client next to
 * ModemManager's own LOC client (two sessions = stock shape; engine
 * ownership stays with the MM GPS switch).
 *
 * Wire truths (pinned 2026-12-06 from kernel net/qrtr + libqmi sources):
 *  - QRTR service frames carry NO QMUX header: [u8 flags][u16 txn LE]
 *    [u16 msg LE][u16 tlv_len LE][TLVs]; flags 0x00 request, 0x02 response,
 *    0x04 indication. TLV = [u8 type][u16 len LE][value]. There is no
 *    client-id byte on QRTR — client identity is the local socket port.
 *  - Service discovery = NEW_LOOKUP ctrl packet (kernel net/qrtr ns.c)
 *    broadcast to node 0xffffffff port 0xfffffffe; answers come back to the
 *    same socket as NEW_SERVER ctrl packets. Closing the socket makes the
 *    kernel announce DEL_CLIENT for us.
 *  - QMI CTL does not exist on QRTR transports (libqmi emulates it); no
 *    allocation handshake is needed here.
 *
 * The client registers as an AFW client with a unique string id — the
 * identity string is the indication-delivery key: registering as "MHAL"
 * (ModemManager's own string) makes the engine treat both registrants as
 * one client and the first one starves (measured 2026-12-06). We use
 * "NURA".
 */
#ifndef SVQMI_H
#define SVQMI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct svqmi_report {
	unsigned total;
	int gps, glo, bds, gal, sbas, other;
	float max_snr; /* dBHz; 0.0 everywhere = indoor signature */
};

typedef void (*svqmi_report_fn)(void *ud, const struct svqmi_report *r);
typedef void (*svqmi_log_fn)(void *ud, const char *line);

/* Create the raw client and broadcast the service lookup. Requests are
 * pipelined as soon as the LOC service is discovered (first drain).
 * Returns an fd to poll (POLLIN) and pass to svqmi_drain, or -errno. */
int svqmi_open(const char *client_name, svqmi_report_fn report,
	       void *ud, svqmi_log_fn log, void *log_ud);

/* Read everything pending. Handles NEW_SERVER answers, pipelined request
 * responses and SV-info indications (each fires the report callback). */
void svqmi_drain(int fd);

/* Best-effort LOC STOP then close. */
void svqmi_stop(int fd);

/* Override the REG_EVENTS mask (default = stock full 48-bit mask). For
 * headless mask-matrix experiments; the GUI keeps the stock value. */
void svqmi_set_mask(unsigned long long mask);

#ifdef __cplusplus
}
#endif

#endif /* SVQMI_H */
