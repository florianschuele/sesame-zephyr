/*
 * Sesame – settings and the validators of the channels.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "fake_servo.h"
#include "helpers.h"

static void restore_defaults(void *fixture)
{
	ARG_UNUSED(fixture);

	send_setting(SETTING_FRAME_DELAY, 0, 100);
	send_setting(SETTING_MOTOR_DELAY, 0, 20);
	send_setting(SETTING_WALK_CYCLES, 0, 10);
	send_setting(SETTING_FACE_FPS, 0, 8);
	for (int i = 0; i < SERVO_COUNT; i++) {
		send_setting(SETTING_SUBTRIM, i, 0);
		k_sleep(K_MSEC(5)); /* do not flood the mailbox of the system */
	}
	k_sleep(SETTLE);
}

ZTEST_SUITE(s2_settings, NULL, NULL, restore_defaults, restore_defaults, NULL);

/* Sets and returns what the system made of it. */
static struct settings_msg set(enum setting_id id, uint8_t index, int32_t value)
{
	zassert_ok(send_setting(id, index, value));
	k_sleep(SETTLE);
	return settings_now();
}

ZTEST(s2_settings, test_defaults_of_the_original)
{
	struct settings_msg s = settings_now();

	zassert_equal(s.frame_delay_ms, 100);
	zassert_equal(s.motor_delay_ms, 20);
	zassert_equal(s.walk_cycles, 10);
	zassert_equal(s.face_fps, 8);
	for (int i = 0; i < SERVO_COUNT; i++) {
		zassert_equal(s.subtrim[i], 0);
	}
}

ZTEST(s2_settings, test_values_are_stored)
{
	zassert_equal(set(SETTING_FRAME_DELAY, 0, 120).frame_delay_ms, 120);
	zassert_equal(set(SETTING_MOTOR_DELAY, 0, 0).motor_delay_ms, 0);
	zassert_equal(set(SETTING_WALK_CYCLES, 0, 15).walk_cycles, 15);
	zassert_equal(set(SETTING_FACE_FPS, 0, 12).face_fps, 12);
	zassert_equal(set(SETTING_SUBTRIM, 3, -7).subtrim[3], -7);

	/* One setting does not touch the others. */
	struct settings_msg s = settings_now();

	zassert_equal(s.frame_delay_ms, 120);
	zassert_equal(s.walk_cycles, 15);
	zassert_equal(s.subtrim[2], 0);
}

ZTEST(s2_settings, test_whole_range_of_the_web_page)
{
	/* The page offers frameDelay 1..1000 and motorCurrentDelay 0..500. */
	zassert_equal(set(SETTING_FRAME_DELAY, 0, 1).frame_delay_ms, 1);
	zassert_equal(set(SETTING_FRAME_DELAY, 0, 1000).frame_delay_ms, 1000);
	zassert_equal(set(SETTING_MOTOR_DELAY, 0, 500).motor_delay_ms, 500);
	zassert_equal(set(SETTING_WALK_CYCLES, 0, 50).walk_cycles, 50);
	/* The serial console of the original takes subtrim -90..90. */
	zassert_equal(set(SETTING_SUBTRIM, 0, -90).subtrim[0], -90);
	zassert_equal(set(SETTING_SUBTRIM, 7, 90).subtrim[7], 90);
}

ZTEST(s2_settings, test_values_out_of_range_are_clamped)
{
	/* The original takes any number, so nothing is rejected. A frame
	 * delay of 0 would make walking a busy loop, hence at least 1.
	 */
	zassert_equal(set(SETTING_FRAME_DELAY, 0, 0).frame_delay_ms, 1);
	zassert_equal(set(SETTING_FRAME_DELAY, 0, -50).frame_delay_ms, 1);
	zassert_equal(set(SETTING_FRAME_DELAY, 0, 1000000).frame_delay_ms,
		      SETTINGS_FRAME_DELAY_MAX);
	zassert_equal(set(SETTING_MOTOR_DELAY, 0, -1).motor_delay_ms, 0);
	zassert_equal(set(SETTING_MOTOR_DELAY, 0, 70000).motor_delay_ms,
		      SETTINGS_MOTOR_DELAY_MAX);
	zassert_equal(set(SETTING_WALK_CYCLES, 0, -3).walk_cycles, 0);
	zassert_equal(set(SETTING_FACE_FPS, 0, 0).face_fps, 1, "faceFps is at least 1");
	zassert_equal(set(SETTING_FACE_FPS, 0, 1000).face_fps, SETTINGS_FACE_FPS_MAX);
	zassert_equal(set(SETTING_SUBTRIM, 1, 200).subtrim[1], 90);
	zassert_equal(set(SETTING_SUBTRIM, 1, -200).subtrim[1], -90);
}

ZTEST(s2_settings, test_invalid_input_is_rejected)
{
	struct input_msg in = {0};

	/* Never reaches the system: the validator of input_chan refuses. */
	zassert_equal(send_servo(8, 90), -ENOMSG, "servo 8");
	zassert_equal(send_servo(0, 181), -ENOMSG, "angle 181");
	zassert_equal(send_servo(0, -1), -ENOMSG, "angle -1");
	zassert_equal(send_motion(MOTION_NONE), -ENOMSG);
	zassert_equal(send_motion(MOTION_SERVO), -ENOMSG, "servo is not a movement");
	zassert_equal(send_motion(MOTION_ACTION_COUNT), -ENOMSG);
	zassert_equal(send_face(FACE_COUNT), -ENOMSG);
	zassert_equal(send_setting(SETTING_COUNT, 0, 1), -ENOMSG);
	zassert_equal(send_setting(SETTING_SUBTRIM, SERVO_COUNT, 1), -ENOMSG, "subtrim 8");

	in.type = 99;
	zassert_equal(zbus_chan_pub(&input_chan, &in, K_MSEC(100)), -ENOMSG);

	zassert_ok(send_servo(SERVO_ALL, 90), "all servos is valid");
	zassert_ok(send_servo(7, 180));
	zassert_ok(send_servo(0, 0));
	k_sleep(K_MSEC(500));
}

ZTEST(s2_settings, test_invalid_settings_cannot_be_published)
{
	struct settings_msg s = settings_now();

	/* Whoever writes settings_chan: values out of range do not get in. */
	s.frame_delay_ms = 0;
	zassert_equal(zbus_chan_pub(&settings_chan, &s, K_MSEC(100)), -ENOMSG);
	s = settings_now();
	s.subtrim[4] = 91;
	zassert_equal(zbus_chan_pub(&settings_chan, &s, K_MSEC(100)), -ENOMSG);
	s = settings_now();
	s.face_fps = 0;
	zassert_equal(zbus_chan_pub(&settings_chan, &s, K_MSEC(100)), -ENOMSG);

	zassert_equal(settings_now().frame_delay_ms, 100, "nothing was changed");
}

ZTEST(s2_settings, test_wifi_commands_are_checked)
{
	static struct wifi_cmd_msg cmd;

	memset(&cmd, 0, sizeof(cmd));
	cmd.type = WIFI_CMD_SCAN;
	zassert_ok(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)));

	cmd.type = WIFI_CMD_CONNECT;
	zassert_equal(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), -ENOMSG,
		      "joining needs a name");

	strcpy(cmd.ssid, "HomeNet");
	zassert_ok(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), "open network");

	/* Longest name and password */
	memset(cmd.ssid, 'n', WIFI_SSID_MAX);
	memset(cmd.psk, 'p', WIFI_PSK_MAX);
	zassert_ok(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)));

	/* Not terminated: would be read beyond the buffer. */
	memset(cmd.ssid, 'n', sizeof(cmd.ssid));
	zassert_equal(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), -ENOMSG);
	cmd.ssid[WIFI_SSID_MAX] = 0;
	memset(cmd.psk, 'p', sizeof(cmd.psk));
	zassert_equal(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), -ENOMSG);

	memset(&cmd, 0, sizeof(cmd));
	zassert_equal(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), -ENOMSG, "no command");
	cmd.type = WIFI_CMD_FORGET;
	zassert_ok(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)));
	cmd.type = WIFI_CMD_COUNT;
	zassert_equal(zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100)), -ENOMSG);
}

ZTEST(s2_settings, test_subtrim_reaches_the_servos)
{
	set(SETTING_SUBTRIM, 2, 7);
	set(SETTING_SUBTRIM, 5, -12);

	/* The motion control reads the settings with the next command. */
	zassert_ok(send_servo(2, 90));
	k_sleep(SETTLE);

	zassert_equal(fake_servo_trim(2), 7);
	zassert_equal(fake_servo_trim(5), -12);
	zassert_equal(fake_servo_trim(0), 0);
}
