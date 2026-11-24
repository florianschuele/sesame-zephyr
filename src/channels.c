/*
 * Sesame – definition of all zbus channels.
 *
 * The validators run in the publisher's context when publishing.
 * Invalid messages are rejected with -ENOMSG and do not reach any
 * observer. This way no module has to check foreign input itself.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/zbus/zbus.h>
#include <sesame/channels.h>

static bool input_valid(const void *msg, size_t size)
{
	const struct input_msg *in = msg;

	ARG_UNUSED(size);

	switch (in->type) {
	case INPUT_MOTION:
		return in->action > MOTION_NONE && in->action < MOTION_ACTION_COUNT &&
		       in->action != MOTION_SERVO;
	case INPUT_FACE:
		return (unsigned int)in->face < FACE_COUNT;
	case INPUT_SERVO:
		return (in->servo.id < SERVO_COUNT || in->servo.id == SERVO_ALL) &&
		       in->servo.angle >= 0 && in->servo.angle <= 180;
	case INPUT_SETTING:
		/* Value ranges are checked by the settings_chan validator. */
		return in->setting.id <= SETTING_SUBTRIM && in->setting.index < SERVO_COUNT;
	default:
		return false;
	}
}

static bool settings_valid(const void *msg, size_t size)
{
	const struct settings_msg *s = msg;

	ARG_UNUSED(size);

	if (s->frame_delay_ms < SETTINGS_FRAME_DELAY_MIN ||
	    s->frame_delay_ms > SETTINGS_FRAME_DELAY_MAX ||
	    s->motor_delay_ms > SETTINGS_MOTOR_DELAY_MAX) {
		return false;
	}

	for (int i = 0; i < SERVO_COUNT; i++) {
		if (s->subtrim[i] < -SETTINGS_SUBTRIM_MAX || s->subtrim[i] > SETTINGS_SUBTRIM_MAX) {
			return false;
		}
	}

	return true;
}

ZBUS_CHAN_DEFINE(input_chan, struct input_msg, input_valid, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(0));

ZBUS_CHAN_DEFINE(motion_cmd_chan, struct motion_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.action = MOTION_NONE));

ZBUS_CHAN_DEFINE(motion_state_chan, struct motion_state_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.action = MOTION_NONE));

ZBUS_CHAN_DEFINE(face_chan, struct face_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.face = FACE_DEFAULT, .mode = FACE_MODE_LOOP));

/* Initial values as in the Arduino original (frameDelay = 100, motorCurrentDelay = 20). */
ZBUS_CHAN_DEFINE(settings_chan, struct settings_msg, settings_valid, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.frame_delay_ms = 100, .motor_delay_ms = 20, .subtrim = {0}));
