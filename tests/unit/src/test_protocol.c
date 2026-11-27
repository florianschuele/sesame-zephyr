/*
 * Sesame – tests of the name tables. The names are part of the interface
 * to the outside: clients send them and read them back.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/ztest.h>

#include <sesame/protocol.h>

ZTEST_SUITE(protocol, NULL, NULL, NULL, NULL, NULL);

ZTEST(protocol, test_commands_of_the_original)
{
	static const char *const commands[] = {
		"forward", "backward", "left",   "right", "rest", "stand", "wave",
		"dance",   "swim",     "point",  "pushup", "bow",  "cute",  "freaky",
		"worm",    "shake",    "shrug",  "dead",   "crab",
	};

	for (size_t i = 0; i < ARRAY_SIZE(commands); i++) {
		int action = motion_action_from_name(commands[i]);

		zassert_true(action > MOTION_SERVO, "%s", commands[i]);
		zassert_str_equal(motion_action_name(action), commands[i]);
	}
	zassert_equal(motion_action_from_name("stop"), MOTION_STOP);
	zassert_true(motion_action_from_name("off") < MOTION_SERVO,
		     "not a movement a client can ask for");
}

ZTEST(protocol, test_only_walking_is_continuous)
{
	for (int action = 0; action < MOTION_ACTION_COUNT; action++) {
		bool walking = action == MOTION_FORWARD || action == MOTION_BACKWARD ||
			       action == MOTION_LEFT || action == MOTION_RIGHT;

		zassert_equal(motion_action_is_continuous(action), walking, "%s",
			      motion_action_name(action));
	}
}

ZTEST(protocol, test_unknown_commands)
{
	zassert_true(motion_action_from_name("idle") < 0);
	zassert_true(motion_action_from_name("") < 0);
	zassert_true(motion_action_from_name("Forward") < 0, "commands are case sensitive");
	zassert_str_equal(motion_action_name(MOTION_ACTION_COUNT), "?");
	zassert_str_equal(motion_action_name(-1), "?");
	zassert_false(motion_action_is_continuous(MOTION_ACTION_COUNT));
}

ZTEST(protocol, test_faces_of_the_original)
{
	static const char *const faces[] = {
		"default",   "walk",           "rest",       "swim",          "dance",
		"wave",      "point",          "stand",      "cute",          "pushup",
		"freaky",    "bow",            "worm",       "shake",         "shrug",
		"dead",      "crab",           "idle",       "idle_blink",    "happy",
		"talk_happy", "sad",           "talk_sad",   "angry",         "talk_angry",
		"surprised", "talk_surprised", "sleepy",     "talk_sleepy",   "love",
		"talk_love", "excited",        "talk_excited", "confused",    "talk_confused",
		"thinking",  "talk_thinking",
	};

	zassert_equal(ARRAY_SIZE(faces), FACE_COUNT, "a face was added or removed");

	for (size_t i = 0; i < ARRAY_SIZE(faces); i++) {
		int face = face_from_name(faces[i]);

		zassert_true(face >= 0, "%s", faces[i]);
		zassert_str_equal(face_name(face), faces[i]);
		zassert_true(face_fps(face) >= 1, "%s", faces[i]);
	}
}

ZTEST(protocol, test_face_names_ignore_case)
{
	/* The original compares with equalsIgnoreCase(). */
	zassert_equal(face_from_name("HAPPY"), FACE_HAPPY);
	zassert_equal(face_from_name("Talk_Sad"), FACE_TALK_SAD);
	zassert_true(face_from_name("happy ") < 0);
	zassert_true(face_from_name("") < 0);
	zassert_str_equal(face_name(FACE_COUNT), "?");
}

ZTEST(protocol, test_face_speeds_of_the_original)
{
	zassert_equal(face_fps(FACE_POINT), 5);
	zassert_equal(face_fps(FACE_DEAD), 2);
	zassert_equal(face_fps(FACE_IDLE_BLINK), 7);
	zassert_equal(face_fps(FACE_REST), 1);
	zassert_equal(face_fps(FACE_COUNT), 1, "never 0, it is a divisor");
}

ZTEST(protocol, test_servo_names)
{
	/* Same order as servoPins[] in the original. */
	zassert_equal(servo_from_name("R1"), 0);
	zassert_equal(servo_from_name("R2"), 1);
	zassert_equal(servo_from_name("L1"), 2);
	zassert_equal(servo_from_name("L2"), 3);
	zassert_equal(servo_from_name("R4"), 4);
	zassert_equal(servo_from_name("R3"), 5);
	zassert_equal(servo_from_name("L3"), 6);
	zassert_equal(servo_from_name("L4"), 7);

	zassert_true(servo_from_name("r1") < 0, "servo names are case sensitive");
	zassert_true(servo_from_name("R5") < 0);
	zassert_true(servo_from_name("1") < 0);
	zassert_true(servo_from_name("") < 0);
}
