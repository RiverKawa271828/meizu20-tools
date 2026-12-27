/* SPDX-License-Identifier: GPL-3.0-or-later */
/* eff_breath.c — v14: whole-ring 6x staggered sub-step breathing with
 * quadratic gamma curve (u^2) and monotonic frame timing.
 *
 * All 6 lamps stay lit at >= level 1 (floor_sub = 6, 360-degree even floor)
 * and climb across 36 fine constant-current sub-steps to level 7 (peak_sub = 42),
 * staggering increments across the two interleaved equilateral triangles
 * {0, 2, 4} and {1, 3, 5}. Each micro-step changes only one lamp by 17.58mA
 * (1/6 of the v13 whole-ring jump) and writes a single 2-byte I2C register.
 * No PWM anywhere; stop path smoothly fades current sub-level down to 0.
 */
#include "core.h"
#include "effects.h"

#include <stdio.h>

static void run(void);

const effect_t eff_breath = { "breath", "all-lamp 6x sub-step breathing, gamma u^2", run };

/* Two interleaved equilateral triangles (B chip 1/3/5 then A chip 2/4/6)
 * so partial sub-steps stay balanced around the diffuser ring. */
static const int ORDER[RING_N] = { 0, 2, 4, 1, 3, 5 };

static void apply_sub(int sub) {
	if (sub < 0)
		sub = 0;
	int base = sub / RING_N;
	int rem = sub % RING_N;
	int c[RING_N];
	for (int i = 0; i < RING_N; i++)
		c[i] = base;
	for (int r = 0; r < rem; r++)
		c[ORDER[r]] = base + 1;
	sinks_apply(c);
}

static void run(void) {
	const int floor_sub = RING_N * 1; /* 6: all 6 lamps at level 1 */
	const int peak_sub = RING_N * 7;  /* 42: all 6 lamps at level 7 (36 sub-steps) */
	const int tick_ms = 20;           /* 50Hz smooth pacing */
	const int N = 55;                 /* 1100ms per rise / fall leg */
	const int peak_ms = 120;
	const int rest_ms = 220;

	int tbl[N];
	long long denom = (long long)(N - 1) * (N - 1);
	for (int i = 0; i < N; i++) {
		long long num = (long long)i * i * (peak_sub - floor_sub);
		tbl[i] = floor_sub + (int)((num + denom / 2) / denom);
	}

	int cycle = N * tick_ms * 2 + peak_ms + rest_ms;
	fprintf(stderr,
		"ringlight: breath v14 6x-substep %dx%dms sub=%d..%d+%dms rest=%dms cycle=%dms\n",
		N, tick_ms, floor_sub, peak_sub, peak_ms, rest_ms, cycle);

	int cur_sub = floor_sub;
	long long deadline = now_us();
	while (!ringlight_should_stop()) {
		for (int i = 0; i < N && !ringlight_should_stop(); i++) { /* rise */
			cur_sub = tbl[i];
			apply_sub(cur_sub);
			if (!wait_frame(&deadline, tick_ms * 1000))
				goto fade;
		}
		if (ringlight_should_stop())
			break;
		cur_sub = peak_sub;
		apply_sub(cur_sub);
		if (!wait_frame(&deadline, peak_ms * 1000))
			goto fade;

		for (int i = N - 1; i >= 0 && !ringlight_should_stop(); i--) { /* fall */
			cur_sub = tbl[i];
			apply_sub(cur_sub);
			if (!wait_frame(&deadline, tick_ms * 1000))
				goto fade;
		}
		if (ringlight_should_stop())
			break;
		cur_sub = floor_sub;
		apply_sub(cur_sub);
		if (!wait_frame(&deadline, rest_ms * 1000))
			goto fade;
	}

fade:
	deadline = now_us();
	/* Soft stop fade from current sub-level down to dark (~320ms, gamma u^2) */
	const int fade_n = 16;
	long long fdenom = (long long)fade_n * fade_n;
	for (int i = 1; i <= fade_n; i++) {
		long long rem = fade_n - i;
		int s = (int)((rem * rem * cur_sub + fdenom / 2) / fdenom);
		apply_sub(s);
		if (!wait_fade_frame(&deadline, tick_ms * 1000))
			break;
	}
	sinks_clear();
}
