/* SPDX-License-Identifier: GPL-3.0-or-later */
/* eff_random.c — router-style random blinks (user round 135+2): each round
 * picks 1..6 lamps at random; every picked lamp blinks 1..3 times with
 * random on/off windows at level 1 (17.6mA floor); when all lamps are done
 * the round ends and a new random round begins.
 */
#include "core.h"
#include "effects.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static void run(void);

const effect_t eff_random = { "random", "router-style random blinks, 1-6 lamps per round", run };

#define TICK_MS 50
#define MAX_BLINKS 3

static void run(void) {
	fprintf(stderr, "ringlight: random level=1 tick=%dms\n", TICK_MS);
	srand((unsigned)time(0));
	long long deadline = now_us();

	while (!ringlight_should_stop()) {
		int codes[RING_N] = { 0 };
		int blinks[RING_N] = { 0 };
		int next[RING_N] = { 0 };
		int active = 1 + rand() % RING_N;
		for (int n = 0; n < active; n++) {
			int lamp;
			do {
				lamp = rand() % RING_N;
			} while (blinks[lamp]);
			blinks[lamp] = 1 + rand() % MAX_BLINKS;
			next[lamp] = rand() % (800 / TICK_MS + 1);
		}

		/* Sleep until the next actual edge. A round ends when the last
		 * selected lamp switches off, without a second random estimate. */
		int tick = 0;
		while (active) {
			int earliest = INT_MAX;
			for (int i = 0; i < RING_N; i++) {
				if (!blinks[i])
					continue;
				if (next[i] == tick) {
					codes[i] ^= 1;
					if (!codes[i] && --blinks[i] == 0) {
						active--;
						continue;
					}
					next[i] = tick + 1 + rand() % 3; /* 50, 100 or 150 ms */
				}
				if (next[i] < earliest)
					earliest = next[i];
			}
			sinks_apply(codes);
			if (!active)
				break;
			if (!wait_frame(&deadline, (earliest - tick) * TICK_MS * 1000))
				return;
			tick = earliest;
		}
		if (!wait_frame(&deadline, 400000))
			return;
	}
}
