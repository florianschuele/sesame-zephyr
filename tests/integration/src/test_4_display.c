/*
 * Sesame – faces: what /api/status reports as currentFace.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "helpers.h"

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	settle_robot();
}

ZTEST_SUITE(s4_display, NULL, NULL, before, NULL, NULL);

/* Stand pose: afterwards the robot is in the idle mode. */
static void stand_still(void)
{
	zassert_ok(send_motion(MOTION_STAND));
	zassert_true(wait_motion(MOTION_STAND, 200));
	zassert_true(wait_motion(MOTION_NONE, 2000));
	zassert_true(wait_face(FACE_IDLE, 200), "standing still: idle face");
}

ZTEST(s4_display, test_requested_face_is_shown)
{
	static const enum face_id faces[] = {
		FACE_HAPPY, FACE_TALK_HAPPY, FACE_SAD, FACE_LOVE, FACE_THINKING, FACE_DANCE,
	};

	for (size_t i = 0; i < ARRAY_SIZE(faces); i++) {
		zassert_ok(send_face(faces[i]));
		zassert_true(wait_face(faces[i], 200), "%s", face_name(faces[i]));
	}
}

ZTEST(s4_display, test_face_without_bitmap_is_default)
{
	/* "stand" and "default" have no bitmap in the original either; it
	 * then reports "default" and leaves the screen as it is.
	 */
	zassert_ok(send_face(FACE_HAPPY));
	zassert_true(wait_face(FACE_HAPPY, 200));

	zassert_ok(send_face(FACE_STAND));
	zassert_true(wait_face(FACE_DEFAULT, 200));

	zassert_ok(send_face(FACE_DEFAULT));
	k_sleep(SETTLE);
	zassert_equal(face_now(), FACE_DEFAULT);
}

ZTEST(s4_display, test_idle_face_blinks)
{
	bool blinked = false;
	int blinks = 0;

	stand_still();

	/* Blinks every 3 to 7 seconds, sometimes twice. */
	for (int t = 0; t < 60000; t += 10) {
		bool blinking = face_now() == FACE_IDLE_BLINK;

		if (blinking && !blinked) {
			blinks++;
		} else if (!blinking) {
			zassert_equal(face_now(), FACE_IDLE, "nothing but idle and blink");
		}
		blinked = blinking;
		k_msleep(10);
	}
	/* 60 s / 7 s = at least 8; 60 s / 3 s = at most 20, each maybe double. */
	zassert_between_inclusive(blinks, 8, 40, "%d blinks in a minute", blinks);
}

ZTEST(s4_display, test_a_face_ends_the_blinking)
{
	stand_still();

	zassert_ok(send_face(FACE_EXCITED));
	zassert_true(wait_face(FACE_EXCITED, 200));

	/* Stays, see "Compatibility" in the README. */
	for (int t = 0; t < 20000; t += 10) {
		zassert_equal(face_now(), FACE_EXCITED, "after %d ms", t);
		k_msleep(10);
	}
}

ZTEST(s4_display, test_a_movement_ends_the_blinking)
{
	stand_still();

	zassert_ok(send_motion(MOTION_DEAD));
	zassert_true(wait_motion(MOTION_DEAD, 200));
	zassert_true(wait_motion(MOTION_NONE, 5000));

	/* "dead" ends lying down with its own face, not in the idle mode. */
	for (int t = 0; t < 20000; t += 10) {
		zassert_equal(face_now(), FACE_DEAD, "after %d ms", t);
		k_msleep(10);
	}
}
