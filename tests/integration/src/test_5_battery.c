/*
 * Sesame – what the robot does when the battery runs low. The test takes
 * the place of the battery monitor and reports the levels itself.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "fake_servo.h"
#include "helpers.h"

static void report(enum battery_level level, uint16_t millivolts)
{
	struct battery_msg msg = {.millivolts = millivolts, .level = level};

	zassert_ok(zbus_chan_pub(&battery_chan, &msg, K_MSEC(100)));
	k_sleep(SETTLE);
}

static const char *info_text(void)
{
	static struct info_text_msg info;

	zassert_ok(zbus_chan_read(&info_text_chan, &info, K_MSEC(100)));
	return info.text;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	report(BATTERY_OK, 8000);
	settle_robot();
	fake_servo_reset();
}

static void after(void *fixture)
{
	ARG_UNUSED(fixture);

	/* The suites after this one need a robot that moves. */
	report(BATTERY_OK, 8000);
}

ZTEST_SUITE(s5_battery, NULL, NULL, before, after, NULL);

ZTEST(s5_battery, test_low_battery_warns_and_the_robot_keeps_working)
{
	zassert_false(overlay_now());

	report(BATTERY_LOW, 6900);
	zassert_true(overlay_now(), "warning over the face");
	zassert_not_null(strstr(info_text(), "Battery low"), "%s", info_text());

	/* Unlike the network information, the warning stays when the robot
	 * is used.
	 */
	zassert_ok(send_motion(MOTION_WAVE));
	zassert_true(wait_motion(MOTION_WAVE, 200), "still moves");
	zassert_true(overlay_now(), "input does not hide the warning");
	zassert_true(wait_motion(MOTION_NONE, 15000));

	report(BATTERY_OK, 7300);
	zassert_false(overlay_now(), "warning gone");
	zassert_is_null(strstr(info_text(), "Battery"), "%s", info_text());
}

ZTEST(s5_battery, test_empty_battery_sits_the_robot_down_and_switches_the_servos_off)
{
	zassert_ok(send_motion(MOTION_STAND));
	zassert_true(wait_motion(MOTION_NONE, 2000));
	zassert_false(fake_servo_is_off());

	report(BATTERY_CRITICAL, 6500);
	zassert_true(wait_motion(MOTION_OFF, 200));
	zassert_true(wait_motion(MOTION_NONE, 5000));

	for (int i = 0; i < SERVO_COUNT; i++) {
		zassert_equal(fake_servo_angle(i), 90, "servo %d sat down first", i);
	}
	zassert_true(fake_servo_is_off(), "no more pulses");
	zassert_true(overlay_now());
	zassert_not_null(strstr(info_text(), "Battery empty"), "%s", info_text());
}

ZTEST(s5_battery, test_empty_battery_stops_a_walk)
{
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	k_sleep(K_SECONDS(2));

	report(BATTERY_CRITICAL, 6500);
	zassert_true(wait_motion(MOTION_OFF, 10000), "the walk ends");
	zassert_true(wait_motion(MOTION_NONE, 5000));
	zassert_true(fake_servo_is_off());
}

ZTEST(s5_battery, test_empty_battery_ignores_movements_but_not_faces)
{
	report(BATTERY_CRITICAL, 6500);
	zassert_true(wait_motion(MOTION_OFF, 200));
	zassert_true(wait_motion(MOTION_NONE, 5000));
	k_sleep(SETTLE);
	zassert_true(fake_servo_is_off());
	fake_servo_reset();

	zassert_ok(send_motion(MOTION_WAVE), "accepted as before, the client need not know");
	k_sleep(K_SECONDS(1));
	zassert_equal(motion_now(), MOTION_NONE, "but not carried out");

	zassert_ok(send_servo(SERVO_R1, 45));
	zassert_ok(send_servo(SERVO_ALL, 90));
	k_sleep(K_SECONDS(1));
	zassert_equal(fake_servo_sets(), 0, "no servo is moved");

	zassert_ok(send_face(FACE_SAD));
	zassert_true(wait_face(FACE_SAD, 200), "faces still work");
	zassert_true(overlay_now(), "the warning stays");
}

ZTEST(s5_battery, test_switching_the_servos_off_is_not_a_command)
{
	zassert_equal(send_motion(MOTION_OFF), -ENOMSG, "only the system may ask for it");
}
