/*
 * Sesame – system control.
 *
 * Own thread. Sole observer of input_chan: all commands end up here,
 * whether from the shell or from the web server. The system decides
 * what to do with them and is the only writer of motion_cmd_chan and
 * settings_chan.
 *
 * The settings are stored two seconds after the last change and restored
 * at startup (CONFIG_SESAME_PERSIST_SETTINGS).
 *
 * It also decides when the network information scrolls over the face:
 * as in the original after 30 seconds without any input since startup,
 * until the first input arrives, and again right after a network was
 * joined through the web interface.
 *
 * And it decides what a low battery means (battery_chan): a warning over
 * the face, and when the battery is empty the robot sits down, the servos
 * are switched off and movements are no longer carried out.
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
ZBUS_CHAN_ADD_OBS(battery_chan, system_sub, 3);

#define PUB_TIMEOUT K_MSEC(100)

/* Without input for this long after startup, the network info is shown. */
#define INFO_IDLE_MS 30000

#ifdef CONFIG_NET_HOSTNAME
#define HOSTNAME CONFIG_NET_HOSTNAME
#else
#define HOSTNAME "sesame-robot"
#endif

/* A slider on the web page sends many values: store once it is quiet. */
#define SAVE_DELAY_MS 2000

static int64_t last_input_ms;
static int64_t save_at_ms; /* 0 = nothing to store */
static bool first_input;  /* an input arrived, the info stays hidden */
static bool info_showing;
static bool info_available; /* the network module has reported an address */
static struct net_state_msg net;
static enum battery_level battery = BATTERY_UNKNOWN;

/* The battery warning takes the place of the network information. */
static bool battery_warning(void)
{
	return battery == BATTERY_LOW || battery == BATTERY_CRITICAL;
}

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

/* ---- Settings storage ------------------------------------------------ */

#ifdef CONFIG_SESAME_PERSIST_SETTINGS

#include <zephyr/settings/settings.h>

#define SETTINGS_KEY "sesame/settings"

/* Called by settings_load_subtree() with what is stored. */
static int on_stored_settings(const char *name, size_t len, settings_read_cb read_cb,
			      void *cb_arg)
{
	struct settings_msg s;

	ARG_UNUSED(name);

	/* Another size: stored by a firmware with other settings. The
	 * validator of the channel refuses values that are out of range.
	 */
	if (len != sizeof(s) || read_cb(cb_arg, &s, sizeof(s)) != sizeof(s) ||
	    zbus_chan_pub(&settings_chan, &s, PUB_TIMEOUT) != 0) {
		LOG_WRN("Stored settings ignored");
	}
	return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(sesame_settings, SETTINGS_KEY, NULL, on_stored_settings, NULL,
			       NULL);

static void load_settings(void)
{
	if (settings_subsys_init() != 0 || settings_load_subtree(SETTINGS_KEY) != 0) {
		LOG_WRN("Settings storage not available");
	}
}

static void store_settings(void)
{
	struct settings_msg s;

	zbus_chan_read(&settings_chan, &s, PUB_TIMEOUT);

	int err = settings_save_one(SETTINGS_KEY, &s, sizeof(s));

	if (err) {
		LOG_WRN("Settings not stored (%d)", err);
	} else {
		LOG_INF("Settings stored");
	}
}

#else

static void load_settings(void)
{
}

static void store_settings(void)
{
}

#endif /* CONFIG_SESAME_PERSIST_SETTINGS */

static void apply_setting(enum setting_id id, uint8_t index, int32_t value)
{
	struct settings_msg s;
	struct settings_msg before;

	/* Only the system writes settings_chan, so read-modify-write is safe. */
	zbus_chan_read(&settings_chan, &s, PUB_TIMEOUT);
	before = s;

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

	if (memcmp(&s, &before, sizeof(s)) == 0) {
		return; /* nothing new, nothing to store */
	}

	int err = zbus_chan_pub(&settings_chan, &s, PUB_TIMEOUT);

	if (err) {
		LOG_ERR("settings_chan: %d", err);
	} else if (IS_ENABLED(CONFIG_SESAME_PERSIST_SETTINGS)) {
		save_at_ms = k_uptime_get() + SAVE_DELAY_MS;
	}
}

/* ---- Network info on the display ------------------------------------- */

static void update_info_text(void)
{
	static struct info_text_msg info; /* too large for the stack */
	static char previous[INFO_TEXT_MAX];
	const uint8_t *ap = net.ap_ip;
	const uint8_t *sta = net.sta_ip;

	if (battery == BATTERY_CRITICAL) {
		snprintf(info.text, sizeof(info.text),
			 "Battery empty  |  Servos are off  |  Charge the robot  |  ");
	} else if (battery == BATTERY_LOW) {
		snprintf(info.text, sizeof(info.text), "Battery low  |  Charge the robot  |  ");
	} else if (net.sta_connected) {
		/* Same wording as the original. */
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
	if (info_showing && !battery_warning()) {
		send_overlay(false);
	}
}

/* ---- Battery --------------------------------------------------------- */

static void handle_battery(const struct battery_msg *msg)
{
	bool warned = battery_warning();

	if (msg->level == battery) {
		return; /* only the voltage changed */
	}
	battery = msg->level;
	LOG_INF("Battery %s (%u mV)", battery_level_name(battery), msg->millivolts);

	update_info_text();

	if (battery == BATTERY_CRITICAL) {
		send_motion(MOTION_OFF, 0, 0);
	}
	if (battery_warning() && !info_showing) {
		send_overlay(true);
	} else if (!battery_warning() && warned) {
		/* The network information comes back by itself if it is due. */
		send_overlay(false);
	}
}

/* Time until the thread has something to do without a message: show the
 * info or store the settings.
 */
static k_timeout_t next_timeout(void)
{
	int64_t now = k_uptime_get();
	int64_t at = INT64_MAX;

	if (!first_input && !info_showing && info_available) {
		at = last_input_ms + INFO_IDLE_MS;
	}
	if (save_at_ms != 0) {
		at = MIN(at, save_at_ms);
	}
	return at == INT64_MAX ? K_FOREVER : K_MSEC(MAX(at - now, 0));
}

/* ---- Input ----------------------------------------------------------- */

static void handle_input(const struct input_msg *in)
{
	if (battery == BATTERY_CRITICAL &&
	    (in->type == INPUT_MOTION || in->type == INPUT_SERVO)) {
		LOG_WRN("Battery empty: not moving");
		return;
	}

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
		struct battery_msg battery;
	} msg;

	load_settings();

	/* As in the original: show the rest face at startup, do not move the servos. */
	send_face(FACE_REST, FACE_MODE_LOOP);
	last_input_ms = k_uptime_get();
	LOG_INF("Sesame ready");

	for (;;) {
		int err = zbus_sub_wait_msg(&system_sub, &chan, &msg, next_timeout());

		if (err == 0 && chan == &input_chan) {
			handle_input(&msg.input);
		} else if (err == 0 && chan == &net_state_chan) {
			handle_net(&msg.net);
		} else if (err == 0 && chan == &battery_chan) {
			handle_battery(&msg.battery);
		}

		if (!first_input && !info_showing && info_available &&
		    k_uptime_get() - last_input_ms >= INFO_IDLE_MS) {
			send_overlay(true);
		}
		if (save_at_ms != 0 && k_uptime_get() >= save_at_ms) {
			save_at_ms = 0;
			store_settings();
		}
	}
}

K_THREAD_DEFINE(system_tid, 3072, system_thread, NULL, NULL, NULL, 6, 0, 0);
