/*
 * Sesame – from the battery voltage to the battery level.
 *
 * Pure function without hardware, so it can be tested on its own.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_BATTERY_LEVEL_H_
#define SESAME_BATTERY_LEVEL_H_

#include <stdint.h>
#include <sesame/protocol.h>

struct battery_limits {
	uint16_t absent_mv;     /* below: no battery connected (powered over USB) */
	uint16_t critical_mv;   /* below: servos have to be switched off */
	uint16_t low_mv;        /* below: warning */
	uint16_t hysteresis_mv; /* the warning ends this much above low_mv */
	/* Measurements in a row below critical_mv before the level is
	 * critical. Until then the level is low. Switching the robot off
	 * while it is powered over USB passes through this range as well.
	 */
	uint8_t critical_samples;
};

struct battery_state {
	enum battery_level level;
	uint8_t critical_count;
};

/* Takes the next measurement and returns the new level, which is also kept
 * in the state. A critical level stays until the restart: without load the
 * voltage of an empty battery recovers, and the robot would stand up only
 * to drop again.
 */
enum battery_level battery_level_update(struct battery_state *state, int32_t millivolts,
					const struct battery_limits *limits);

#endif /* SESAME_BATTERY_LEVEL_H_ */
