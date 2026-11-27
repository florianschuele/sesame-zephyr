/*
 * Sesame – name tables for the protocol.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <strings.h>
#include <zephyr/sys/util.h>
#include <sesame/protocol.h>

static const char *const action_names[] = {
#define X(id, name, cont) [MOTION_##id] = name,
	MOTION_ACTION_LIST
#undef X
};

static const bool action_continuous[] = {
#define X(id, name, cont) [MOTION_##id] = cont,
	MOTION_ACTION_LIST
#undef X
};

static const char *const face_names[] = {
#define X(id, name, fps) [FACE_##id] = name,
	FACE_LIST
#undef X
};

static const uint8_t face_fps_table[] = {
#define X(id, name, fps) [FACE_##id] = fps,
	FACE_LIST
#undef X
};

const char *motion_action_name(enum motion_action action)
{
	return (unsigned int)action < MOTION_ACTION_COUNT ? action_names[action] : "?";
}

const char *battery_level_name(enum battery_level level)
{
	static const char *const names[BATTERY_LEVEL_COUNT] = {
		[BATTERY_UNKNOWN] = "-",
		[BATTERY_OK] = "ok",
		[BATTERY_LOW] = "low",
		[BATTERY_CRITICAL] = "empty",
	};

	return (unsigned int)level < BATTERY_LEVEL_COUNT ? names[level] : "?";
}

int motion_action_from_name(const char *name)
{
	for (int i = 0; i < MOTION_ACTION_COUNT; i++) {
		if (strcmp(name, action_names[i]) == 0) {
			return i;
		}
	}
	return -1;
}

bool motion_action_is_continuous(enum motion_action action)
{
	return (unsigned int)action < MOTION_ACTION_COUNT && action_continuous[action];
}

const char *face_name(enum face_id face)
{
	return (unsigned int)face < FACE_COUNT ? face_names[face] : "?";
}

int face_from_name(const char *name)
{
	for (int i = 0; i < FACE_COUNT; i++) {
		/* The original compares with equalsIgnoreCase(). */
		if (strcasecmp(name, face_names[i]) == 0) {
			return i;
		}
	}
	return -1;
}

int servo_from_name(const char *name)
{
	static const char *const names[SERVO_COUNT] = {
		[SERVO_R1] = "R1", [SERVO_R2] = "R2", [SERVO_L1] = "L1", [SERVO_L2] = "L2",
		[SERVO_R4] = "R4", [SERVO_R3] = "R3", [SERVO_L3] = "L3", [SERVO_L4] = "L4",
	};

	for (int i = 0; i < SERVO_COUNT; i++) {
		if (strcmp(name, names[i]) == 0) {
			return i;
		}
	}
	return -1;
}

uint8_t face_fps(enum face_id face)
{
	return (unsigned int)face < FACE_COUNT ? MAX(face_fps_table[face], 1) : 1;
}
