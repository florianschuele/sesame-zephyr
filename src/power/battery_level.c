/*
 * Sesame – from the battery voltage to the battery level.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "battery_level.h"

static enum battery_level level_of(struct battery_state *state, int32_t mv,
				   const struct battery_limits *limits)
{
	if (state->level == BATTERY_CRITICAL) {
		return BATTERY_CRITICAL;
	}

	if (mv < limits->absent_mv) {
		state->critical_count = 0;
		return BATTERY_UNKNOWN;
	}

	if (mv < limits->critical_mv) {
		if (state->critical_count < UINT8_MAX) {
			state->critical_count++;
		}
		return state->critical_count >= limits->critical_samples ? BATTERY_CRITICAL
									  : BATTERY_LOW;
	}
	state->critical_count = 0;

	if (mv < limits->low_mv) {
		return BATTERY_LOW;
	}
	if (state->level == BATTERY_LOW && mv < limits->low_mv + limits->hysteresis_mv) {
		return BATTERY_LOW;
	}
	return BATTERY_OK;
}

enum battery_level battery_level_update(struct battery_state *state, int32_t millivolts,
					const struct battery_limits *limits)
{
	state->level = level_of(state, millivolts, limits);
	return state->level;
}
