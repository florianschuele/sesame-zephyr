/*
 * Sesame – message types for the zbus channels.
 *
 * This file is the contract between the modules. Modules do not know each
 * other, only these types and the channels in channels.h.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_PROTOCOL_H_
#define SESAME_PROTOCOL_H_

#include <stdbool.h>
#include <stdint.h>
#include <sesame/faces.h>

/* ---- Servos ---------------------------------------------------------- */

/* Order = order of the PWM channels in the devicetree (node "servos"). */
enum servo_id {
	SERVO_R1 = 0,
	SERVO_R2 = 1,
	SERVO_L1 = 2,
	SERVO_L2 = 3,
	SERVO_R4 = 4,
	SERVO_R3 = 5,
	SERVO_L3 = 6,
	SERVO_L4 = 7,
	SERVO_COUNT,
	SERVO_ALL = 0xff,
};

/* ---- Movements ------------------------------------------------------- */

/* X(ID, "name", continuous)
 * continuous = runs until a different command arrives (e.g. walking).
 * All other movements are played once.
 *
 * Everything up to SERVO is not a movement of the original. OFF sits the
 * robot down and switches the servos off; only the system asks for it,
 * when the battery is empty.
 */
#define MOTION_ACTION_LIST                                                                         \
	X(NONE, "none", false)                                                                     \
	X(STOP, "stop", false)                                                                     \
	X(OFF, "off", false)                                                                       \
	X(SERVO, "servo", false)                                                                   \
	X(FORWARD, "forward", true)                                                                \
	X(BACKWARD, "backward", true)                                                              \
	X(LEFT, "left", true)                                                                      \
	X(RIGHT, "right", true)                                                                    \
	X(REST, "rest", false)                                                                     \
	X(STAND, "stand", false)                                                                   \
	X(WAVE, "wave", false)                                                                     \
	X(DANCE, "dance", false)                                                                   \
	X(SWIM, "swim", false)                                                                     \
	X(POINT, "point", false)                                                                   \
	X(PUSHUP, "pushup", false)                                                                 \
	X(BOW, "bow", false)                                                                       \
	X(CUTE, "cute", false)                                                                     \
	X(FREAKY, "freaky", false)                                                                 \
	X(WORM, "worm", false)                                                                     \
	X(SHAKE, "shake", false)                                                                   \
	X(SHRUG, "shrug", false)                                                                   \
	X(DEAD, "dead", false)                                                                     \
	X(CRAB, "crab", false)

enum motion_action {
#define X(id, name, cont) MOTION_##id,
	MOTION_ACTION_LIST
#undef X
	MOTION_ACTION_COUNT
};

/* ---- Messages -------------------------------------------------------- */

/* motion_cmd_chan: System -> Motion control */
struct motion_msg {
	enum motion_action action;
	uint8_t servo; /* MOTION_SERVO only: enum servo_id or SERVO_ALL */
	int16_t angle; /* MOTION_SERVO only: 0..180 degrees */
};

/* motion_state_chan: Motion control -> everyone */
struct motion_state_msg {
	enum motion_action action; /* MOTION_NONE = idle */
};

/* face_state_chan: Display -> everyone. The face that is really on screen,
 * including the automatic ones (idle, idle_blink). Faces without a bitmap
 * are reported as FACE_DEFAULT, as in the original.
 */
struct face_state_msg {
	enum face_id face;
};

/* face_chan: System/Motion control -> Display */
struct face_msg {
	enum face_id face; /* FACE_IDLE enables idle mode with blinking */
	enum face_mode mode;
};

/* settings_chan: System -> everyone. Global state: read on demand,
 * not subscribed to. Only the system writes.
 */
struct settings_msg {
	uint16_t frame_delay_ms; /* step interval of the walking movements */
	uint16_t motor_delay_ms; /* pause after each servo command to avoid current spikes */
	/* Kept for the HTTP settings API of the original (walkCycles, faceFps).
	 * The original stores them, but its sequences never use them either.
	 */
	uint16_t walk_cycles;
	uint8_t face_fps;
	int8_t subtrim[SERVO_COUNT];
};

/* input_chan: Communication -> System. The channel that communication
 * modules (shell, HTTP) write robot commands to.
 */
enum input_type {
	INPUT_MOTION,  /* uses .action */
	INPUT_FACE,    /* uses .face */
	INPUT_SERVO,   /* uses .servo */
	INPUT_SETTING, /* uses .setting */
};

enum input_source {
	INPUT_SRC_SHELL,
	INPUT_SRC_HTTP,
};

enum setting_id {
	SETTING_FRAME_DELAY,
	SETTING_MOTOR_DELAY,
	SETTING_SUBTRIM, /* .index = Servo */
	SETTING_WALK_CYCLES,
	SETTING_FACE_FPS,
	SETTING_COUNT,
};

struct input_msg {
	enum input_type type;
	enum input_source source;
	union {
		enum motion_action action;
		enum face_id face;
		struct {
			uint8_t id; /* enum servo_id or SERVO_ALL */
			int16_t angle;
		} servo;
		struct {
			enum setting_id id;
			uint8_t index;
			int32_t value;
		} setting;
	};
};

/* ---- Network --------------------------------------------------------- */

#define WIFI_SSID_MAX 32
#define WIFI_PSK_MAX  64

/* Result of the last attempt to join a network. */
enum wifi_error {
	WIFI_ERR_NONE,
	WIFI_ERR_NOT_FOUND,
	WIFI_ERR_REJECTED, /* wrong password or connection rejected */
	WIFI_ERR_TIMEOUT,
};

/* net_state_chan: Network -> everyone. Addresses are IPv4 in network order,
 * all zero = not available.
 */
struct net_state_msg {
	uint8_t ap_ip[4];
	uint8_t sta_ip[4];
	bool sta_connected;
	bool connecting; /* a join attempt is queued or running */
	bool mdns;       /* <hostname>.local is announced */
	int8_t rssi;
	uint8_t last_error; /* enum wifi_error */
	char ssid[WIFI_SSID_MAX + 1];
};

/* wifi_cmd_chan: Communication -> Network. */
enum wifi_cmd_type {
	WIFI_CMD_NONE,
	WIFI_CMD_SCAN,         /* start a scan unless one is running */
	WIFI_CMD_SCAN_RELEASE, /* results were delivered, drop them */
	WIFI_CMD_CONNECT,      /* join .ssid with .psk (empty = open network) */
	WIFI_CMD_FORGET,       /* do not join the stored network after a restart */
	WIFI_CMD_COUNT,
};

struct wifi_cmd_msg {
	enum wifi_cmd_type type;
	char ssid[WIFI_SSID_MAX + 1];
	char psk[WIFI_PSK_MAX + 1];
};

/* wifi_scan_chan: Network -> everyone. Global state, read on demand. */
#define WIFI_SCAN_MAX 16

enum wifi_scan_state {
	WIFI_SCAN_IDLE, /* no results */
	WIFI_SCAN_RUNNING,
	WIFI_SCAN_DONE, /* .count entries are valid */
};

struct wifi_scan_msg {
	enum wifi_scan_state state;
	uint8_t count;
	struct {
		char ssid[WIFI_SSID_MAX + 1];
		int8_t rssi;
		bool secure;
	} ap[WIFI_SCAN_MAX];
};

/* ---- Battery --------------------------------------------------------- */

enum battery_level {
	BATTERY_UNKNOWN,  /* not measured, or no battery connected */
	BATTERY_OK,
	BATTERY_LOW,      /* charge soon */
	BATTERY_CRITICAL, /* too low to move; stays until the restart */
	BATTERY_LEVEL_COUNT,
};

/* battery_chan: Battery monitor -> everyone. */
struct battery_msg {
	uint16_t millivolts; /* smoothed, 0 = not measured */
	uint8_t level;       /* enum battery_level */
};

/* ---- Display overlay ------------------------------------------------- */

/* info_text_chan: System -> Display. Global state, read on demand. */
#define INFO_TEXT_MAX 192

struct info_text_msg {
	char text[INFO_TEXT_MAX];
};

/* overlay_chan: System -> Display. Scrolls info_text_chan over the face. */
struct overlay_msg {
	bool show;
};

/* ---- Helper functions (protocol.c) ----------------------------------- */

const char *motion_action_name(enum motion_action action);
int motion_action_from_name(const char *name); /* < 0 for an unknown name */
bool motion_action_is_continuous(enum motion_action action);

const char *face_name(enum face_id face);
int face_from_name(const char *name); /* ignores case, < 0 for an unknown name */

/* "R1".."L4" -> enum servo_id, < 0 for an unknown name */
int servo_from_name(const char *name);
uint8_t face_fps(enum face_id face);

/* "-", "ok", "low", "empty" */
const char *battery_level_name(enum battery_level level);

#endif /* SESAME_PROTOCOL_H_ */
