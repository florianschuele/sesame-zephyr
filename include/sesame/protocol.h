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
 */
#define MOTION_ACTION_LIST                                                                         \
	X(NONE, "none", false)                                                                     \
	X(STOP, "stop", false)                                                                     \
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
	int8_t subtrim[SERVO_COUNT];
};

/* input_chan: Communication -> System. The only channel that
 * communication modules (shell, later HTTP) write to.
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

/* ---- Helper functions (protocol.c) ----------------------------------- */

const char *motion_action_name(enum motion_action action);
int motion_action_from_name(const char *name); /* < 0 for an unknown name */
bool motion_action_is_continuous(enum motion_action action);

const char *face_name(enum face_id face);
int face_from_name(const char *name); /* < 0 for an unknown name */
uint8_t face_fps(enum face_id face);

#endif /* SESAME_PROTOCOL_H_ */
