/* Render-only actor movement interpolation. GPL-2.0-or-later. */
#ifndef EXULT_ACTOR_MOVEMENT_H
#define EXULT_ACTOR_MOVEMENT_H

#include <cstdint>

class Actor_movement {
	int      x = 0, y = 0;
	uint32_t started = 0, duration = 0;

public:
	void reset() {
		x = y    = 0;
		duration = 0;
	}

	void offset(uint32_t now, int& dx, int& dy) const {
		const uint32_t elapsed = now - started;
		if (!duration || elapsed >= duration) {
			dx = dy = 0;
			return;
		}
		dx = int(int64_t(x) * (duration - elapsed) / duration);
		dy = int(int64_t(y) * (duration - elapsed) / duration);
	}

	void start(int dx, int dy, uint32_t now, uint32_t ms) {
		int old_x, old_y;
		offset(now, old_x, old_y);
		x        = dx + old_x;
		y        = dy + old_y;
		started  = now;
		duration = ms;
	}

	// Pacing and formation steps need not have a walking action/frame timer.
	static uint32_t step_duration(int own, int leader, int standard, int percentage) {
		if (percentage <= 0) {
			return 0;
		}
		const int ms      = own > 0 ? own : leader > 0 ? leader : standard;
		const int percent = percentage > 100 ? 100 : percentage;
		const auto scaled = int64_t(ms) * percent / 100;
		return scaled > 0 ? uint32_t(scaled) : 1;
	}

	static bool is_step(int dx, int dy, int dz, bool party) {
		const int limit = party ? 2 : 1;    // Formation followers can catch up two tiles.
		return dx >= -limit && dx <= limit && dy >= -limit && dy <= limit && dz >= -4 && dz <= 4;
	}

	static int tile_delta(int from, int to, int world_size) {
		int delta = from - to;
		if (delta > world_size / 2) {
			delta -= world_size;
		}
		if (delta < -world_size / 2) {
			delta += world_size;
		}
		return delta;
	}
};
#endif
