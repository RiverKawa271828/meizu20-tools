/* SPDX-License-Identifier: GPL-3.0-or-later */
/* All six lamps share one current level, including fade-out. */
#include "core.h"
#include "effects.h"

#include <stdio.h>

static void run(void);

const effect_t eff_breath = { "breath", "all-lamp uniform breathing, gamma u^2", run };

static void run(void) {
	const int floor_level = 1;
	const int peak_level = 7;
	const int tick_ms = 20;           /* 50Hz smooth pacing */
	const int N = 55;                 /* 1100ms per rise / fall leg */
	const int peak_ms = 120;
	const int rest_ms = 220;

	int tbl[N];
	long long denom = (long long)(N - 1) * (N - 1);
	for (int i = 0; i < N; i++) {
		long long num = (long long)i * i * (peak_level - floor_level);
		tbl[i] = floor_level + (int)((num + denom / 2) / denom);
	}

	int cycle = N * tick_ms * 2 + peak_ms + rest_ms;
	fprintf(stderr,
		"ringlight: breath v15 uniform %dx%dms level=%d..%d+%dms rest=%dms cycle=%dms\n",
		N, tick_ms, floor_level, peak_level, peak_ms, rest_ms, cycle);

	int level = 0;
	long long deadline = now_us();
	while (!ringlight_should_stop()) {
		for (int i = 0; i < N && !ringlight_should_stop(); i++) { /* rise */
			level = tbl[i];
			sinks_set_all(level);
			if (!wait_frame(&deadline, tick_ms * 1000))
				goto fade;
		}
		if (ringlight_should_stop())
			break;
		level = peak_level;
		sinks_set_all(level);
		if (!wait_frame(&deadline, peak_ms * 1000))
			goto fade;

		for (int i = N - 1; i >= 0 && !ringlight_should_stop(); i--) { /* fall */
			level = tbl[i];
			sinks_set_all(level);
			if (!wait_frame(&deadline, tick_ms * 1000))
				goto fade;
		}
		if (ringlight_should_stop())
			break;
		level = floor_level;
		sinks_set_all(level);
		if (!wait_frame(&deadline, rest_ms * 1000))
			goto fade;
	}

fade:
	if (!level)
		return;
	deadline = now_us();
	/* Reach the minimum together, then disable all sinks after 320 ms. */
	const int fade_n = 16;
	long long fdenom = (long long)fade_n * fade_n;
	for (int i = 1; i <= fade_n; i++) {
		long long rem = fade_n - i;
		int s = floor_level + (int)((rem * rem * (level - floor_level) + fdenom / 2) / fdenom);
		sinks_set_all(s);
		if (!wait_fade_frame(&deadline, tick_ms * 1000))
			break;
	}
	sinks_clear();
}
