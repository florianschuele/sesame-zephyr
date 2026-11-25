/*
 * Sesame – what the tests share.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "helpers.h"

#define WAIT K_MSEC(100)

static int send(struct input_msg *in)
{
	in->source = INPUT_SRC_SHELL;
	return zbus_chan_pub(&input_chan, in, WAIT);
}

int send_motion(enum motion_action action)
{
	struct input_msg in = {.type = INPUT_MOTION, .action = action};

	return send(&in);
}

int send_face(enum face_id face)
{
	struct input_msg in = {.type = INPUT_FACE, .face = face};

	return send(&in);
}

int send_servo(uint8_t id, int angle)
{
	struct input_msg in = {.type = INPUT_SERVO, .servo = {.id = id, .angle = angle}};

	return send(&in);
}

int send_setting(enum setting_id id, uint8_t index, int32_t value)
{
	struct input_msg in = {.type = INPUT_SETTING,
			       .setting = {.id = id, .index = index, .value = value}};

	return send(&in);
}

enum motion_action motion_now(void)
{
	struct motion_state_msg state;

	zassert_ok(zbus_chan_read(&motion_state_chan, &state, WAIT));
	return state.action;
}

enum face_id face_now(void)
{
	struct face_state_msg state;

	zassert_ok(zbus_chan_read(&face_state_chan, &state, WAIT));
	return state.face;
}

struct settings_msg settings_now(void)
{
	struct settings_msg settings;

	zassert_ok(zbus_chan_read(&settings_chan, &settings, WAIT));
	return settings;
}

bool overlay_now(void)
{
	struct overlay_msg overlay;

	zassert_ok(zbus_chan_read(&overlay_chan, &overlay, WAIT));
	return overlay.show;
}

bool wait_motion(enum motion_action action, int timeout_ms)
{
	for (int t = 0; t <= timeout_ms; t += 5) {
		if (motion_now() == action) {
			return true;
		}
		k_msleep(5);
	}
	return false;
}

bool wait_face(enum face_id face, int timeout_ms)
{
	for (int t = 0; t <= timeout_ms; t += 5) {
		if (face_now() == face) {
			return true;
		}
		k_msleep(5);
	}
	return false;
}

void settle_robot(void)
{
	send_motion(MOTION_STOP);
	zassert_true(wait_motion(MOTION_NONE, 20000), "robot does not come to rest");
	k_sleep(SETTLE);
	zassert_true(wait_motion(MOTION_NONE, 20000), "robot does not come to rest");
}
