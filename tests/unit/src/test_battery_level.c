/*
 * Sesame – tests of the battery level.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/ztest.h>

#include "battery_level.h"

/* As on the Quadruped Power board: 2S battery, 3 measurements to be sure. */
static const struct battery_limits limits = {
	.absent_mv = 3000,
	.critical_mv = 6600,
	.low_mv = 7000,
	.hysteresis_mv = 200,
	.critical_samples = 3,
};

static struct battery_state state;

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	state = (struct battery_state){.level = BATTERY_UNKNOWN};
}

ZTEST_SUITE(battery_level, NULL, NULL, before, NULL, NULL);

static enum battery_level at(int32_t mv)
{
	enum battery_level level = battery_level_update(&state, mv, &limits);

	zassert_equal(level, state.level, "the state keeps the level");
	return level;
}

ZTEST(battery_level, test_levels_of_a_full_battery_running_empty)
{
	zassert_equal(at(8400), BATTERY_OK);
	zassert_equal(at(7000), BATTERY_OK, "the limit itself is not low yet");
	zassert_equal(at(6999), BATTERY_LOW);
	zassert_equal(at(6600), BATTERY_LOW);
}

ZTEST(battery_level, test_warning_ends_only_above_the_hysteresis)
{
	zassert_equal(at(6900), BATTERY_LOW);
	zassert_equal(at(7100), BATTERY_LOW, "the voltage recovers when the robot stands still");
	zassert_equal(at(7199), BATTERY_LOW);
	zassert_equal(at(7200), BATTERY_OK);
	zassert_equal(at(7100), BATTERY_OK, "no warning again before the limit");
}

ZTEST(battery_level, test_critical_needs_several_measurements_in_a_row)
{
	zassert_equal(at(7400), BATTERY_OK);
	zassert_equal(at(6500), BATTERY_LOW, "first");
	zassert_equal(at(6500), BATTERY_LOW, "second");
	zassert_equal(at(6700), BATTERY_LOW, "back above: the count starts again");
	zassert_equal(at(6500), BATTERY_LOW);
	zassert_equal(at(6500), BATTERY_LOW);
	zassert_equal(at(6500), BATTERY_CRITICAL, "third in a row");
}

ZTEST(battery_level, test_critical_stays_until_restart)
{
	for (int i = 0; i < 3; i++) {
		at(6000);
	}
	zassert_equal(state.level, BATTERY_CRITICAL);

	zassert_equal(at(7000), BATTERY_CRITICAL, "recovers without load");
	zassert_equal(at(8400), BATTERY_CRITICAL);
	zassert_equal(at(0), BATTERY_CRITICAL);
}

ZTEST(battery_level, test_no_battery_is_not_an_empty_battery)
{
	zassert_equal(at(0), BATTERY_UNKNOWN, "powered over USB, switch off");
	zassert_equal(at(2999), BATTERY_UNKNOWN);
	zassert_equal(at(3000), BATTERY_LOW, "a battery, and far too low");

	/* Switched on. */
	zassert_equal(at(7800), BATTERY_OK);
}

ZTEST(battery_level, test_switching_off_does_not_look_like_an_empty_battery)
{
	zassert_equal(at(7800), BATTERY_OK);

	/* The voltage falls through the critical range in less time than
	 * the limit asks for.
	 */
	zassert_equal(at(6000), BATTERY_LOW);
	zassert_equal(at(4000), BATTERY_LOW);
	zassert_equal(at(1000), BATTERY_UNKNOWN);

	/* Switched on again: the count started again as well. */
	zassert_equal(at(6500), BATTERY_LOW);
	zassert_equal(at(6500), BATTERY_LOW);
	zassert_equal(at(7800), BATTERY_OK);
}
