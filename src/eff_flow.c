/* SPDX-License-Identifier: GPL-3.0-or-later */
/* eff_flow.c — flow: comet with bright head, dim tail and a dark gap. */
#include "core.h"
#include "effects.h"

#include <stdio.h>

static void run(void);

const effect_t eff_flow = { "flow", "comet head + tapering 2-lamp tail + dark gap (60ms)", run };

/* Columns start at the current head and run backwards around the ring.
 * Transfer one level to the leading lamp every 20 ms, taking it from
 * the tail tip, head, then inner tail. Each frame totals six levels.
 * The next rotated keyframe completes the transfer (2,1,0,0,0,3). */
static const int profile[][RING_N] = {
	{ 3, 2, 1, 0, 0, 0 },
	{ 3, 2, 0, 0, 0, 1 },
	{ 2, 2, 0, 0, 0, 2 },
};

static void run(void) {
	fprintf(stderr, "ringlight: flow, 3 frames/step, 60ms/step\n");
	long long deadline = now_us();
	int codes[RING_N];
	for (int head = 0; !ringlight_should_stop(); head = (head + 1) % RING_N) {
		for (int frame = 0; frame < 3; frame++) {
			for (int i = 0; i < RING_N; i++)
				codes[i] = profile[frame][(head - i + RING_N) % RING_N];
			sinks_apply(codes);
			if (!wait_frame(&deadline, 20000) || ringlight_should_stop())
				return;
		}
	}
}
