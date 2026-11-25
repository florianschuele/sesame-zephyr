/*
 * Sesame – system control.
 *
 * Own thread. Sole observer of input_chan: all commands end up here,
 * whether from the shell or from the web server. The system decides
 * what to do with them and is the only writer of motion_cmd_chan and
 * settings_chan.
 *
 * It also decides when the network information scrolls over the face:
 * as in the original after 30 seconds without any input since startup,
 * until the first input arrives, and again right after a network was
 * joined through the web interface.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>

LOG_MODULE_REGISTER(system, LOG_LEVEL_INF);

ZBUS_MSG_SUBSCRIBER_DEFINE(system_sub);
ZBUS_CHAN_ADD_OBS(input_chan, system_sub, 3);
ZBUS_CHAN_ADD_OBS(net_state_chan, system_sub, 3);

#define PUB_TIMEOUT K_MSEC(100)

/* Without input for this long after startup, the network info is shown. */
#define INFO_IDLE_MS 30000

#ifdef CONFIG_NET_HOSTNAME
#define HOSTNAME CONFIG_NET_HOSTNAME
#else
#define HOSTNAME "sesame-robot"
#endif

static int64_t last_input_ms;
static bool first_input;  /* an input arrived, the info stays hidden */
static bool info_showing;
static bool info_available; /* the network module has reported an address */
static struct net_state_msg net;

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

static void send_overlay(bool show)
{
	struct overlay_msg msg = {.show = show};

	info_showing = show;
	zbus_chan_pub(&overlay_chan, &msg, PUB_TIMEOUT);
}

static void apply_setting(enum setting_id id, uint8_t index, int32_t value)
{
	struct settings_msg s;

	/* Only the system writes settings_chan, so read-modify-write is safe. */
	zbus_chan_read(&settings_chan, &s, PUB_TIMEOUT);

	/* Clamp instead of reject: the original takes any number. */
	switch (id) {
	case SETTING_FRAME_DELAY:
		s.frame_delay_ms = CLAMP(value, SETTINGS_FRAME_DELAY_MIN, SETTINGS_FRAME_DELAY_MAX);
		break;
	case SETTING_MOTOR_DELAY:
		s.motor_delay_ms = CLAMP(value, 0, SETTINGS_MOTOR_DELAY_MAX);
		break;
	case SETTING_SUBTRIM:
		s.subtrim[index] = CLAMP(value, -SETTINGS_SUBTRIM_MAX, SETTINGS_SUBTRIM_MAX);
		break;
	case SETTING_WALK_CYCLES:
		s.walk_cycles = CLAMP(value, 0, SETTINGS_WALK_CYCLES_MAX);
		break;
	case SETTING_FACE_FPS:
		s.face_fps = CLAMP(value, SETTINGS_FACE_FPS_MIN, SETTINGS_FACE_FPS_MAX);
		break;
	default:
		return;
	}

	int err = zbus_chan_pub(&settings_chan, &s, PUB_TIMEOUT);

	if (err) {
		LOG_ERR("settings_chan: %d", err);
	}
}

/* ---- Network info on the display ------------------------------------- */

static void update_info_text(void)
{
	static struct info_text_msg info; /* too large for the stack */
	static char previous[INFO_TEXT_MAX];
	const uint8_t *ap = net.ap_ip;
	const uint8_t *sta = net.sta_ip;

	/* Same wording as the original. */
	if (net.sta_connected) {
		snprintf(info.text, sizeof(info.text),
			 "AP: " CONFIG_SESAME_AP_SSID " (%u.%u.%u.%u)  |  "
			 "Network: %s (%u.%u.%u.%u) or " HOSTNAME ".local  |  ",
			 ap[0], ap[1], ap[2], ap[3], net.ssid, sta[0], sta[1], sta[2], sta[3]);
	} else {
		snprintf(info.text, sizeof(info.text),
			 "Connect to WiFi: " CONFIG_SESAME_AP_SSID "  |  Pass: " CONFIG_SESAME_AP_PSK
			 "  |  IP: %u.%u.%u.%u  |  Captive Portal will auto-open!  |  ",
			 ap[0], ap[1], ap[2], ap[3]);
	}

	if (strcmp(info.text, previous) == 0) {
		return;
	}
	strcpy(previous, info.text);

	zbus_chan_pub(&info_text_chan, &info, PUB_TIMEOUT);
	if (info_showing) {
		send_overlay(true); /* makes the display pick up the new text */
	}
}

static void handle_net(const struct net_state_msg *state)
{
	bool joined = net.connecting && !state->connecting && state->sta_connected;

	net = *state;
	info_available = true;
	update_info_text();

	if (joined) {
		/* Show the new address even if the robot was already driven. */
		first_input = false;
		last_input_ms = k_uptime_get() - INFO_IDLE_MS;
	}
}

static void record_input(void)
{
	last_input_ms = k_uptime_get();
	first_input = true;
	if (info_showing) {
		send_overlay(false);
	}
}

/* Time until the info has to be shown, K_FOREVER if that will not happen. */
static k_timeout_t info_timeout(void)
{
	if (first_input || info_showing || !info_available) {
		return K_FOREVER;
	}
	return K_MSEC(MAX(last_input_ms + INFO_IDLE_MS - k_uptime_get(), 0));
}

/* ---- Input ----------------------------------------------------------- */

static void handle_input(const struct input_msg *in)
{
	switch (in->type) {
	case INPUT_MOTION:
		record_input();
		send_motion(in->action, 0, 0);
		break;
	case INPUT_FACE:
		record_input();
		send_face(in->face, FACE_MODE_LOOP);
		break;
	case INPUT_SERVO:
		record_input();
		send_motion(MOTION_SERVO, in->servo.id, in->servo.angle);
		break;
	case INPUT_SETTING:
		/* Not an input in the sense of the original: the info stays. */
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
	union {
		struct input_msg input;
		struct net_state_msg net;
	} msg;

	/* As in the original: show the rest face at startup, do not move the servos. */
	send_face(FACE_REST, FACE_MODE_LOOP);
	last_input_ms = k_uptime_get();
	LOG_INF("Sesame ready");

	for (;;) {
		int err = zbus_sub_wait_msg(&system_sub, &chan, &msg, info_timeout());

		if (err == 0 && chan == &input_chan) {
			handle_input(&msg.input);
		} else if (err == 0 && chan == &net_state_chan) {
			handle_net(&msg.net);
		}

		if (!first_input && !info_showing && info_available &&
		    k_uptime_get() - last_input_ms >= INFO_IDLE_MS) {
			send_overlay(true);
		}
	}
}

K_THREAD_DEFINE(system_tid, 2048, system_thread, NULL, NULL, NULL, 6, 0, 0);
