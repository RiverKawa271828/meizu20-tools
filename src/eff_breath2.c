/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Keep each alternating triangle at one current level, including fade-out. */
#include "core.h"
#include "effects.h"

#include <stdio.h>

static void run(void);

const effect_t eff_breath2 = { "breath2", "1/3/5 ↔ 2/4/6 anti-phase breathing", run };

static void apply_groups(int odd, int even) {
	int c[RING_N];
	for (int i = 0; i < RING_N; i++)
		c[i] = (i % 2) ? even : odd;
	sinks_apply(c);
}

static void run(void) {
	const int floor_level = 1;
	const int peak_level = 7;
	const int tick_ms = 20;   /* 50Hz smooth pacing */
	const int N = 70;         /* 1400ms half-cycle -> 2800ms full cycle */

	int tbl[N];
	long long denom = (long long)(N - 1) * (N - 1);
	for (int i = 0; i < N; i++) {
		long long num = (long long)i * i * (peak_level - floor_level);
		tbl[i] = floor_level + (int)((num + denom / 2) / denom);
	}
	fprintf(stderr, "ringlight: breath2 v3 uniform groups %dx%dms level=%d..%d\n",
		N, tick_ms, floor_level, peak_level);

	int cur_a = 0, cur_b = 0;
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
	if (!cur_a)
		return;
	deadline = now_us();
	/* Both groups stay lit until the common cutoff at 240 ms. */
	const int fade_n = 12;
	long long fdenom = (long long)fade_n * fade_n;
	for (int i = 1; i <= fade_n; i++) {
		long long rem = fade_n - i;
		int sa = floor_level + (int)((rem * rem * (cur_a - floor_level) + fdenom / 2) / fdenom);
		int sb = floor_level + (int)((rem * rem * (cur_b - floor_level) + fdenom / 2) / fdenom);
		apply_groups(sa, sb);
		if (!wait_fade_frame(&deadline, tick_ms * 1000))
			break;
	}
	sinks_clear();
}
