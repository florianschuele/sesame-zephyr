/*
 * Sesame – name tables for the protocol.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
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
		if (strcmp(name, face_names[i]) == 0) {
			return i;
		}
	}
	return -1;
}

uint8_t face_fps(enum face_id face)
{
	return (unsigned int)face < FACE_COUNT ? MAX(face_fps_table[face], 1) : 1;
}
