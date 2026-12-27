/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cc -Isrc tests/breath.c src/eff_breath*.c -o /tmp/test-breath */
#include "core.h"
#include "effects.h"
#include <assert.h>

extern const effect_t eff_breath, eff_breath2;
static int remaining, alternating, fade_ticks, cleared, last[RING_N];

long long now_us(void) { return 0; }
int ringlight_should_stop(void) { return remaining == 0; }

int wait_frame(long long *deadline, int period_us) {
	*deadline += period_us;
	return --remaining > 0;
}

int wait_fade_frame(long long *deadline, int period_us) {
	assert(!remaining && period_us == 20000);
	*deadline += period_us;
	fade_ticks++;
	return 1;
}

void sinks_apply(const int c[RING_N]) {
	assert(!cleared);
	for (int i = 0; i < RING_N; i++) {
		assert(c[i] >= 1 && c[i] <= 7);
		assert(c[i] == c[alternating ? i % 2 : 0]);
		if (!remaining)
			assert(c[i] <= last[i]);
		last[i] = c[i];
	}
}

void sinks_set_all(unsigned level) {
	int c[RING_N];
	for (int i = 0; i < RING_N; i++)
		c[i] = level;
	sinks_apply(c);
}

void sinks_clear(void) {
	assert(fade_ticks == (alternating ? 12 : 16));
	for (int i = 0; i < RING_N; i++)
		assert(last[i] == 1);
	cleared++;
}

int main(void) {
	/* Stop after each possible frame of a complete cycle. */
	for (alternating = 0; alternating <= 1; alternating++) {
		for (int i = 1; i <= (alternating ? 140 : 112); i++) {
			remaining = i;
			fade_ticks = cleared = 0;
			(alternating ? eff_breath2 : eff_breath).run();
			assert(cleared == 1);
		}
	}
}
