/*
 * Sesame – movements: what a client sees of them (state, face) and what
 * the servos are told.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "fake_servo.h"
#include "helpers.h"

static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	settle_robot();
	fake_servo_reset();
}

ZTEST_SUITE(s3_motion, NULL, NULL, before, NULL, NULL);

ZTEST(s3_motion, test_wave_runs_once_and_ends_standing)
{
	zassert_ok(send_motion(MOTION_WAVE));

	zassert_true(wait_motion(MOTION_WAVE, 200), "state shows the movement");
	zassert_true(wait_face(FACE_WAVE, 200), "the movement brings its face");

	zassert_true(wait_motion(MOTION_NONE, 15000), "ends by itself");
	zassert_true(fake_servo_is_standing(), "ends in the stand pose");
	zassert_true(wait_face(FACE_IDLE, 200), "idle face afterwards");
}

ZTEST(s3_motion, test_rest_puts_all_servos_to_90)
{
	zassert_ok(send_motion(MOTION_REST));
	zassert_true(wait_motion(MOTION_REST, 200));
	zassert_true(wait_motion(MOTION_NONE, 2000));

	for (int i = 0; i < SERVO_COUNT; i++) {
		zassert_equal(fake_servo_angle(i), 90, "servo %d", i);
	}
	zassert_equal(fake_servo_sets(), SERVO_COUNT, "each servo once");
	zassert_equal(face_now(), FACE_REST);
}

ZTEST(s3_motion, test_every_movement_of_the_original_runs)
{
	static const enum motion_action once[] = {
		MOTION_REST,  MOTION_STAND,  MOTION_WAVE, MOTION_DANCE, MOTION_SWIM,
		MOTION_POINT, MOTION_PUSHUP, MOTION_BOW,  MOTION_CUTE,  MOTION_FREAKY,
		MOTION_WORM,  MOTION_SHAKE,  MOTION_SHRUG, MOTION_DEAD, MOTION_CRAB,
	};

	for (size_t i = 0; i < ARRAY_SIZE(once); i++) {
		const char *name = motion_action_name(once[i]);

		fake_servo_reset();
		zassert_ok(send_motion(once[i]), "%s", name);
		zassert_true(wait_motion(once[i], 200), "%s starts", name);
		zassert_true(wait_motion(MOTION_NONE, 30000), "%s ends by itself", name);
		zassert_true(fake_servo_sets() >= SERVO_COUNT, "%s moves the servos", name);
		k_sleep(SETTLE);
	}
}

ZTEST(s3_motion, test_walking_goes_on_until_stop)
{
	static const enum motion_action walks[] = {
		MOTION_FORWARD, MOTION_BACKWARD, MOTION_LEFT, MOTION_RIGHT,
	};

	for (size_t i = 0; i < ARRAY_SIZE(walks); i++) {
		const char *name = motion_action_name(walks[i]);

		zassert_ok(send_motion(walks[i]));
		zassert_true(wait_motion(walks[i], 200), "%s starts", name);
		zassert_true(wait_face(FACE_WALK, 200), "%s shows the walk face", name);

		/* Much longer than one cycle of steps. */
		k_sleep(K_SECONDS(20));
		zassert_equal(motion_now(), walks[i], "%s goes on", name);

		fake_servo_reset();
		zassert_ok(send_motion(MOTION_STOP));
		zassert_true(wait_motion(MOTION_NONE, 2000), "%s stops", name);
		zassert_true(fake_servo_is_standing(), "%s ends in the stand pose", name);
		zassert_true(wait_face(FACE_IDLE, 200));
	}
}

ZTEST(s3_motion, test_stop_is_quick)
{
	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 1000));
	k_sleep(SETTLE);
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	k_sleep(K_MSEC(300)); /* in the middle of a step of one second */

	int64_t start = k_uptime_get();

	zassert_ok(send_motion(MOTION_STOP));
	zassert_true(wait_motion(MOTION_NONE, 2000));
	/* Does not wait for the step to end; the stand pose takes 8 x 20 ms. */
	zassert_true(k_uptime_get() - start < 400, "took %lld ms", k_uptime_get() - start);

	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 100));
	k_sleep(SETTLE);
}

ZTEST(s3_motion, test_single_servo_does_not_interrupt_walking)
{
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	k_sleep(K_MSEC(700));

	/* 77 is an angle the walk never uses. */
	zassert_false(fake_servo_saw(SERVO_L3, 77));
	zassert_ok(send_servo(SERVO_L3, 77));
	k_sleep(K_MSEC(150));
	zassert_true(fake_servo_saw(SERVO_L3, 77), "the servo is set at once");

	k_sleep(K_SECONDS(3));
	zassert_equal(motion_now(), MOTION_FORWARD, "still walking");
	zassert_equal(face_now(), FACE_WALK);
}

ZTEST(s3_motion, test_single_servo_while_standing_still)
{
	zassert_ok(send_servo(SERVO_R2, 33));
	k_sleep(SETTLE);

	zassert_equal(fake_servo_angle(SERVO_R2), 33);
	zassert_equal(fake_servo_sets(), 1, "no other servo moves");
	zassert_equal(motion_now(), MOTION_NONE, "not a movement, as in the original");

	zassert_ok(send_servo(SERVO_ALL, 60));
	k_sleep(K_MSEC(400));
	for (int i = 0; i < SERVO_COUNT; i++) {
		zassert_equal(fake_servo_angle(i), 60, "servo %d", i);
	}
	zassert_equal(motion_now(), MOTION_NONE);
}

ZTEST(s3_motion, test_new_command_replaces_walking)
{
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	k_sleep(K_MSEC(500));

	zassert_ok(send_motion(MOTION_REST));
	zassert_true(wait_motion(MOTION_REST, 2000), "the new command starts");
	zassert_true(wait_motion(MOTION_NONE, 2000));
	zassert_equal(fake_servo_angle(SERVO_R1), 90, "and is carried out");
	zassert_equal(face_now(), FACE_REST);
}

ZTEST(s3_motion, test_command_during_a_movement_runs_afterwards)
{
	/* Bow takes a few seconds and cannot be interrupted. */
	zassert_ok(send_motion(MOTION_BOW));
	zassert_true(wait_motion(MOTION_BOW, 200));
	k_sleep(K_MSEC(300));

	zassert_ok(send_motion(MOTION_REST));
	k_sleep(K_MSEC(300));
	zassert_equal(motion_now(), MOTION_BOW, "bow is not interrupted");

	zassert_true(wait_motion(MOTION_REST, 15000), "rest follows");
	zassert_true(wait_motion(MOTION_NONE, 2000));
	zassert_equal(fake_servo_angle(SERVO_L4), 90);
}

ZTEST(s3_motion, test_repeated_command_does_not_restart)
{
	/* The web page repeats a command while its button is held. */
	zassert_ok(send_motion(MOTION_WAVE));
	zassert_true(wait_motion(MOTION_WAVE, 200));
	for (int i = 0; i < 5; i++) {
		k_sleep(K_MSEC(100));
		zassert_ok(send_motion(MOTION_WAVE));
	}

	zassert_true(wait_motion(MOTION_NONE, 15000));
	k_sleep(K_MSEC(500));
	zassert_equal(motion_now(), MOTION_NONE, "wave ran once");
}

ZTEST(s3_motion, test_stop_while_standing_still_does_nothing)
{
	zassert_ok(send_motion(MOTION_STOP));
	k_sleep(K_MSEC(500));

	zassert_equal(fake_servo_sets(), 0);
	zassert_equal(motion_now(), MOTION_NONE);
}

ZTEST(s3_motion, test_frame_delay_sets_the_walking_speed)
{
	int slow;
	int fast;

	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 400));
	k_sleep(SETTLE);
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	fake_servo_reset();
	k_sleep(K_SECONDS(10));
	slow = fake_servo_sets();
	settle_robot();

	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 50));
	k_sleep(SETTLE);
	zassert_ok(send_motion(MOTION_FORWARD));
	zassert_true(wait_motion(MOTION_FORWARD, 200));
	fake_servo_reset();
	k_sleep(K_SECONDS(10));
	fast = fake_servo_sets();
	settle_robot();

	zassert_true(slow > 0);
	zassert_true(fast > 2 * slow, "%d steps with 50 ms, %d with 400 ms", fast, slow);

	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 100));
	k_sleep(SETTLE);
}
