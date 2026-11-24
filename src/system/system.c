/*
 * Sesame – system control.
 *
 * Own thread. Sole observer of input_chan: all commands end up here,
 * whether from the shell or later from the web server. The system
 * decides what to do with them and is the only writer of
 * motion_cmd_chan and settings_chan.
 *
 * Later this is also the place for: timeouts without input,
 * Wi-Fi info on the display, battery monitoring, sleep mode.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>

LOG_MODULE_REGISTER(system, LOG_LEVEL_INF);

ZBUS_MSG_SUBSCRIBER_DEFINE(system_sub);
ZBUS_CHAN_ADD_OBS(input_chan, system_sub, 3);

#define PUB_TIMEOUT K_MSEC(100)

static int64_t last_input_ms;

static void send_motion(enum motion_action action, uint8_t servo, int16_t angle)
{
	struct motion_msg msg = {.action = action, .servo = servo, .angle = angle};

	zbus_chan_pub(&motion_cmd_chan, &msg, PUB_TIMEOUT);
}

static void send_face(enum face_id face, enum face_mode mode)
{
	struct face_msg msg = {.face = face, .mode = mode};

	zbus_chan_pub(&face_chan, &msg, PUB_TIMEOUT);
}

static void apply_setting(enum setting_id id, uint8_t index, int32_t value)
{
	struct settings_msg s;

	/* Only the system writes settings_chan, so read-modify-write is safe. */
	zbus_chan_read(&settings_chan, &s, PUB_TIMEOUT);

	switch (id) {
	case SETTING_FRAME_DELAY:
		s.frame_delay_ms = CLAMP(value, 0, UINT16_MAX);
		break;
	case SETTING_MOTOR_DELAY:
		s.motor_delay_ms = CLAMP(value, 0, UINT16_MAX);
		break;
	case SETTING_SUBTRIM:
		s.subtrim[index] = CLAMP(value, INT8_MIN, INT8_MAX);
		break;
	}

	int err = zbus_chan_pub(&settings_chan, &s, PUB_TIMEOUT);

	if (err == -ENOMSG) {
		LOG_WRN("Setting %d = %d outside the allowed range", id, value);
	} else if (err) {
		LOG_ERR("settings_chan: %d", err);
	}
}

static void handle(const struct input_msg *in)
{
	last_input_ms = k_uptime_get();

	switch (in->type) {
	case INPUT_MOTION:
		send_motion(in->action, 0, 0);
		break;
	case INPUT_FACE:
		send_face(in->face, FACE_MODE_LOOP);
		break;
	case INPUT_SERVO:
		send_motion(MOTION_SERVO, in->servo.id, in->servo.angle);
		break;
	case INPUT_SETTING:
		apply_setting(in->setting.id, in->setting.index, in->setting.value);
		break;
	}
}

static void system_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	const struct zbus_channel *chan;
	struct input_msg in;

	/* As in the original: show the rest face at startup, do not move the servos. */
	send_face(FACE_REST, FACE_MODE_LOOP);
	LOG_INF("Sesame ready");

	for (;;) {
		if (zbus_sub_wait_msg(&system_sub, &chan, &in, K_FOREVER) == 0) {
			handle(&in);
		}
	}
}

K_THREAD_DEFINE(system_tid, 1536, system_thread, NULL, NULL, NULL, 6, 0, 0);
