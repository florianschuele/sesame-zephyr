/*
 * Sesame – definition of all zbus channels.
 *
 * The validators run in the publisher's context when publishing.
 * Invalid messages are rejected with -ENOMSG and do not reach any
 * observer. This way no module has to check foreign input itself.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/zbus/zbus.h>
#include <sesame/channels.h>

/* With message subscribers, zbus copies every published message into a
 * buffer of fixed size – whether a subscriber takes it or not. A message
 * that does not fit would be written beyond the buffer.
 */
#define MSG_FITS(type)                                                                             \
	BUILD_ASSERT(sizeof(type) <= CONFIG_ZBUS_MSG_SUBSCRIBER_NET_BUF_STATIC_DATA_SIZE,          \
		     #type " is larger than CONFIG_ZBUS_MSG_SUBSCRIBER_NET_BUF_STATIC_DATA_SIZE")

MSG_FITS(struct input_msg);
MSG_FITS(struct motion_msg);
MSG_FITS(struct motion_state_msg);
MSG_FITS(struct face_msg);
MSG_FITS(struct face_state_msg);
MSG_FITS(struct settings_msg);
MSG_FITS(struct wifi_cmd_msg);
MSG_FITS(struct net_state_msg);
MSG_FITS(struct wifi_scan_msg);
MSG_FITS(struct info_text_msg);
MSG_FITS(struct overlay_msg);
MSG_FITS(struct battery_msg);

static bool input_valid(const void *msg, size_t size)
{
	const struct input_msg *in = msg;

	ARG_UNUSED(size);

	switch (in->type) {
	case INPUT_MOTION:
		/* Switching the servos off is up to the system alone. */
		return in->action > MOTION_NONE && in->action < MOTION_ACTION_COUNT &&
		       in->action != MOTION_SERVO && in->action != MOTION_OFF;
	case INPUT_FACE:
		return (unsigned int)in->face < FACE_COUNT;
	case INPUT_SERVO:
		return (in->servo.id < SERVO_COUNT || in->servo.id == SERVO_ALL) &&
		       in->servo.angle >= 0 && in->servo.angle <= 180;
	case INPUT_SETTING:
		/* Value ranges are checked by the settings_chan validator. */
		return (unsigned int)in->setting.id < SETTING_COUNT &&
		       in->setting.index < SERVO_COUNT;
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
	    s->motor_delay_ms > SETTINGS_MOTOR_DELAY_MAX ||
	    s->walk_cycles > SETTINGS_WALK_CYCLES_MAX ||
	    s->face_fps < SETTINGS_FACE_FPS_MIN || s->face_fps > SETTINGS_FACE_FPS_MAX) {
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

ZBUS_CHAN_DEFINE(face_state_chan, struct face_state_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.face = FACE_DEFAULT));

/* Initial values as in the Arduino original (frameDelay = 100, motorCurrentDelay = 20,
 * walkCycles = 10, faceFps = 8).
 */
ZBUS_CHAN_DEFINE(settings_chan, struct settings_msg, settings_valid, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.frame_delay_ms = 100, .motor_delay_ms = 20, .walk_cycles = 10,
			       .face_fps = 8, .subtrim = {0}));

static bool wifi_cmd_valid(const void *msg, size_t size)
{
	const struct wifi_cmd_msg *cmd = msg;

	ARG_UNUSED(size);

	/* Both strings must end inside their buffers. */
	return cmd->type >= WIFI_CMD_SCAN && cmd->type < WIFI_CMD_COUNT &&
	       memchr(cmd->ssid, 0, sizeof(cmd->ssid)) != NULL &&
	       memchr(cmd->psk, 0, sizeof(cmd->psk)) != NULL &&
	       (cmd->type != WIFI_CMD_CONNECT || cmd->ssid[0] != 0);
}

ZBUS_CHAN_DEFINE(wifi_cmd_chan, struct wifi_cmd_msg, wifi_cmd_valid, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.type = WIFI_CMD_NONE));

ZBUS_CHAN_DEFINE(net_state_chan, struct net_state_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(0));

ZBUS_CHAN_DEFINE(wifi_scan_chan, struct wifi_scan_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.state = WIFI_SCAN_IDLE));

ZBUS_CHAN_DEFINE(info_text_chan, struct info_text_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.text = ""));

ZBUS_CHAN_DEFINE(overlay_chan, struct overlay_msg, NULL, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.show = false));

static bool battery_valid(const void *msg, size_t size)
{
	const struct battery_msg *battery = msg;

	ARG_UNUSED(size);

	return battery->level < BATTERY_LEVEL_COUNT;
}

ZBUS_CHAN_DEFINE(battery_chan, struct battery_msg, battery_valid, NULL, ZBUS_OBSERVERS_EMPTY,
		 ZBUS_MSG_INIT(.millivolts = 0, .level = BATTERY_UNKNOWN));
