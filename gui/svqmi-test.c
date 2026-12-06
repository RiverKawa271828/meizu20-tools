/* SPDX-License-Identifier: GPL-3.0-or-later */
/* svqmi-test — headless harness for gui/svqmi.c: same protocol path the
 * GUI uses, printable evidence. Not packaged. Build (aarch64 chroot):
 *   gcc -O2 -o svqmi-test svqmi.c svqmi-test.c
 * Device-side verification: GPS ON (mmcli or GUI) then
 *   ./svqmi-test NURA    # expect "LOC service at", "requests pipelined",
 *                        # "response msg 0x21 ok", then SV reports (1/s
 *                        # while the engine runs; SNR 0 indoors) */
#include "svqmi.h" /* same-dir sibling (repo gui/ and flat staging alike) */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

static void on_report(void *ud, const struct svqmi_report *r)
{
	(void) ud;
	printf("SV# GPS %d GLO %d BDS %d GAL %d SBAS %d other %d total %u "
	       "maxSNR %.1f\n",
		r->gps, r->glo, r->bds, r->gal, r->sbas, r->other, r->total,
		r->max_snr);
	fflush(stdout);
}

static void on_log(void *ud, const char *line)
{
	(void) ud;
	printf("log: %s\n", line);
	fflush(stdout);
}

int main(int argc, char **argv)
{
	const char *name = argc > 1 ? argv[1] : "NURA";
	/* optional mask override, hex: svqmi-test <name> <mask-hex> */
	if (argc > 2)
		svqmi_set_mask(strtoull(argv[2], NULL, 16));
	int fd = svqmi_open(name, on_report, NULL, on_log, NULL);
	if (fd < 0) {
		printf("open failed: %d\n", fd);
		return 1;
	}
	printf("open ok (fd %d), draining 60s — flip GPS ON/OFF to see the "
	       "engine gate\n", fd);
	for (int i = 0; i < 600; i++) {
		svqmi_drain(fd);
		usleep(100 * 1000);
	}
	svqmi_stop(fd);
	printf("stopped\n");
	return 0;
}
