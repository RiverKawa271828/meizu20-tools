/* SPDX-License-Identifier: GPL-3.0-or-later */
/* eff_breath2.c — v2: alternating group 3x sub-step anti-phase breathing.
 * Lamps 1/3/5 (chip B) and 2/4/6 (chip A) breathe 180 degrees out of phase.
 * Each 3-lamp group steps across 18 fine constant-current sub-steps
 * (level 1..7 = sub 3..21) along a quadratic gamma curve (u^2) using
 * monotonic frame timing. No PWM anywhere.
 */
#include "core.h"
#include "effects.h"

#include <stdio.h>

static void run(void);

const effect_t eff_breath2 = { "breath2", "1/3/5 ↔ 2/4/6 3x sub-step anti-phase breathing", run };

static void apply_groups(int sub_a, int sub_b) {
	int c[RING_N];
	int base_a = sub_a / 3, rem_a = sub_a % 3;
	int base_b = sub_b / 3, rem_b = sub_b % 3;

	for (int g = 0; g < 3; g++) {
		c[g * 2] = base_a + (g < rem_a ? 1 : 0);     /* lamps 1, 3, 5 */
		c[g * 2 + 1] = base_b + (g < rem_b ? 1 : 0); /* lamps 2, 4, 6 */
	}
	sinks_apply(c);
}

static void run(void) {
	const int floor_sub = 3;  /* 3 lamps at level 1 */
	const int peak_sub = 21;  /* 3 lamps at level 7 (18 sub-steps per group) */
	const int tick_ms = 20;   /* 50Hz smooth pacing */
	const int N = 70;         /* 1400ms half-cycle -> 2800ms full cycle */

	int tbl[N];
	long long denom = (long long)(N - 1) * (N - 1);
	for (int i = 0; i < N; i++) {
		long long num = (long long)i * i * (peak_sub - floor_sub);
		tbl[i] = floor_sub + (int)((num + denom / 2) / denom);
	}
	fprintf(stderr, "ringlight: breath2 v2 3x-substep %dx%dms sub=%d..%d\n",
		N, tick_ms, floor_sub, peak_sub);

	int cur_a = floor_sub, cur_b = peak_sub;
	long long k = 0;
	long long deadline = now_us();
	while (!ringlight_should_stop()) {
		int idx = (int)(k % (2 * N));
		cur_a = tbl[idx < N ? idx : 2 * N - 1 - idx];
		int j = (idx + N) % (2 * N);
		cur_b = tbl[j < N ? j : 2 * N - 1 - j];
		apply_groups(cur_a, cur_b);
		if (!wait_frame(&deadline, tick_ms * 1000))
			goto fade;
		k++;
	}

fade:
	deadline = now_us();
	/* Soft fade out both groups (~240ms) */
	const int fade_n = 12;
	long long fdenom = (long long)fade_n * fade_n;
	for (int i = 1; i <= fade_n; i++) {
		long long rem = fade_n - i;
		int sa = (int)((rem * rem * cur_a + fdenom / 2) / fdenom);
		int sb = (int)((rem * rem * cur_b + fdenom / 2) / fdenom);
		apply_groups(sa, sb);
		if (!wait_fade_frame(&deadline, tick_ms * 1000))
			break;
	}
	sinks_clear();
}
