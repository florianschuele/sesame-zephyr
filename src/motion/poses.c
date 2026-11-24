/*
 * Sesame – movement sequences.
 *
 * Taken 1:1 from movement-sequences.h of the Arduino firmware
 * (https://github.com/dorianborian/sesame-robot, Apache-2.0).
 * Only the helper functions were replaced, see pose_api.h.
 * The angles are unchanged.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>
#include "pose_api.h"

/* Short names as in the original, only in this file. */
#define R1 SERVO_R1
#define R2 SERVO_R2
#define R3 SERVO_R3
#define R4 SERVO_R4
#define L1 SERVO_L1
#define L2 SERVO_L2
#define L3 SERVO_L3
#define L4 SERVO_L4

static void pose_rest(void)
{
	pose_face(FACE_REST, FACE_MODE_BOOMERANG);
	for (int i = 0; i < SERVO_COUNT; i++) {
		pose_servo(i, 90);
	}
}

void pose_stand(bool with_face)
{
	if (with_face) {
		pose_face(FACE_STAND, FACE_MODE_ONCE);
	}
	pose_servo(R1, 135);
	pose_servo(R2, 45);
	pose_servo(L1, 45);
	pose_servo(L2, 135);
	pose_servo(R4, 0);
	pose_servo(R3, 180);
	pose_servo(L3, 0);
	pose_servo(L4, 180);
	if (with_face) {
		pose_idle();
	}
}

static void pose_wave(void)
{
	pose_face(FACE_WAVE, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(R4, 80); pose_servo(L3, 180);
	pose_servo(L2, 90); pose_servo(R1, 100);
	pose_sleep(200);
	pose_servo(L3, 180);
	pose_sleep(300);
	for (int i = 0; i < 4; i++) {
		pose_servo(L3, 180); pose_sleep(300);
		pose_servo(L3, 100); pose_sleep(300);
	}
	pose_stand(true);
}

static void pose_dance(void)
{
	pose_face(FACE_DANCE, FACE_MODE_LOOP);
	pose_servo(R1, 90); pose_servo(R2, 90);
	pose_servo(L1, 90); pose_servo(L2, 90);
	pose_servo(R4, 160); pose_servo(R3, 160);
	pose_servo(L3, 10); pose_servo(L4, 10);
	pose_sleep(300);
	for (int i = 0; i < 5; i++) {
		pose_servo(R4, 115); pose_servo(R3, 115);
		pose_servo(L3, 10); pose_servo(L4, 10);
		pose_sleep(300);
		pose_servo(R4, 160); pose_servo(R3, 160);
		pose_servo(L3, 65); pose_servo(L4, 65);
		pose_sleep(300);
	}
	pose_stand(true);
}

static void pose_swim(void)
{
	pose_face(FACE_SWIM, FACE_MODE_ONCE);
	for (int i = 0; i < SERVO_COUNT; i++) {
		pose_servo(i, 90);
	}
	for (int i = 0; i < 4; i++) {
		pose_servo(R1, 135); pose_servo(R2, 45);
		pose_servo(L1, 45); pose_servo(L2, 135);
		pose_sleep(400);
		pose_servo(R1, 90); pose_servo(R2, 90);
		pose_servo(L1, 90); pose_servo(L2, 90);
		pose_sleep(400);
	}
	pose_stand(true);
}

static void pose_point(void)
{
	pose_face(FACE_POINT, FACE_MODE_BOOMERANG);
	pose_servo(L2, 90); pose_servo(R1, 135);
	pose_servo(R2, 100); pose_servo(L4, 180);
	pose_servo(L1, 25); pose_servo(L3, 145);
	pose_servo(R4, 80); pose_servo(R3, 170);
	pose_sleep(2000);
	pose_stand(true);
}

static void pose_pushup(void)
{
	pose_face(FACE_PUSHUP, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(L1, 0);
	pose_servo(R1, 180);
	pose_servo(L3, 90);
	pose_servo(R3, 90);
	pose_sleep(500);
	for (int i = 0; i < 4; i++) {
		pose_servo(L3, 0);
		pose_servo(R3, 180);
		pose_sleep(600);
		pose_servo(L3, 90);
		pose_servo(R3, 90);
		pose_sleep(500);
	}
	pose_stand(true);
}

static void pose_bow(void)
{
	pose_face(FACE_BOW, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(L1, 0);
	pose_servo(R1, 180);
	pose_servo(L3, 0);
	pose_servo(R3, 180);
	pose_servo(L2, 180);
	pose_servo(R2, 0);
	pose_servo(R4, 0);
	pose_servo(L4, 180);
	pose_sleep(600);
	pose_servo(L3, 90);
	pose_servo(R3, 90);
	pose_sleep(3000);
	pose_stand(true);
}

static void pose_cute(void)
{
	pose_face(FACE_CUTE, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(L2, 160);
	pose_servo(R2, 20);
	pose_servo(R4, 180);
	pose_servo(L4, 0);

	pose_servo(L1, 0);
	pose_servo(R1, 180);
	pose_servo(L3, 180);
	pose_servo(R3, 0);
	pose_sleep(200);
	for (int i = 0; i < 5; i++) {
		pose_servo(R4, 180);
		pose_servo(L4, 45);
		pose_sleep(300);
		pose_servo(R4, 135);
		pose_servo(L4, 0);
		pose_sleep(300);
	}
	pose_stand(true);
}

static void pose_freaky(void)
{
	pose_face(FACE_FREAKY, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(L1, 0);
	pose_servo(R1, 180);
	pose_servo(L2, 180);
	pose_servo(R2, 0);
	pose_servo(R4, 90);
	pose_servo(R3, 0);
	pose_sleep(200);
	for (int i = 0; i < 3; i++) {
		pose_servo(R3, 25);
		pose_sleep(400);
		pose_servo(R3, 0);
		pose_sleep(400);
	}
	pose_stand(true);
}

static void pose_worm(void)
{
	pose_face(FACE_WORM, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(R1, 180); pose_servo(R2, 0); pose_servo(L1, 0); pose_servo(L2, 180);
	pose_servo(R4, 90); pose_servo(R3, 90); pose_servo(L3, 90); pose_servo(L4, 90);
	pose_sleep(200);
	for (int i = 0; i < 5; i++) {
		pose_servo(R3, 45); pose_servo(L3, 135); pose_servo(R4, 45); pose_servo(L4, 135);
		pose_sleep(300);
		pose_servo(R3, 135); pose_servo(L3, 45); pose_servo(R4, 135); pose_servo(L4, 45);
		pose_sleep(300);
	}
	pose_stand(true);
}

static void pose_shake(void)
{
	pose_face(FACE_SHAKE, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(R1, 135); pose_servo(L1, 45); pose_servo(L3, 90); pose_servo(R3, 90);
	pose_servo(L2, 90); pose_servo(R2, 90);
	pose_sleep(200);
	for (int i = 0; i < 5; i++) {
		pose_servo(R4, 45); pose_servo(L4, 135);
		pose_sleep(300);
		pose_servo(R4, 0); pose_servo(L4, 180);
		pose_sleep(300);
	}
	pose_stand(true);
}

static void pose_shrug(void)
{
	pose_stand(false);
	pose_face(FACE_DEAD, FACE_MODE_ONCE);
	pose_sleep(200);
	pose_servo(R3, 90); pose_servo(R4, 90); pose_servo(L3, 90); pose_servo(L4, 90);
	pose_sleep(1000);
	pose_face(FACE_SHRUG, FACE_MODE_ONCE);
	pose_servo(R3, 0); pose_servo(R4, 180); pose_servo(L3, 180); pose_servo(L4, 0);
	pose_sleep(1500);
	pose_stand(true);
}

static void pose_dead(void)
{
	pose_stand(false);
	pose_face(FACE_DEAD, FACE_MODE_BOOMERANG);
	pose_sleep(200);
	pose_servo(R3, 90); pose_servo(R4, 90); pose_servo(L3, 90); pose_servo(L4, 90);
}

static void pose_crab(void)
{
	pose_face(FACE_CRAB, FACE_MODE_ONCE);
	pose_stand(false);
	pose_sleep(200);
	pose_servo(R1, 90); pose_servo(R2, 90); pose_servo(L1, 90); pose_servo(L2, 90);
	pose_servo(R4, 0); pose_servo(R3, 180); pose_servo(L3, 45); pose_servo(L4, 135);
	for (int i = 0; i < 5; i++) {
		pose_servo(R4, 45); pose_servo(R3, 135); pose_servo(L3, 0); pose_servo(L4, 180);
		pose_sleep(300);
		pose_servo(R4, 0); pose_servo(R3, 180); pose_servo(L3, 45); pose_servo(L4, 135);
		pose_sleep(300);
	}
	pose_stand(true);
}

// --- MOVEMENT ANIMATIONS ---
// --- REMASTERED MOVEMENT BY @SAIREOUS ---

static void pose_forward(void)
{
	pose_face(FACE_WALK, FACE_MODE_LOOP);

	if (!pose_step()) {
		return;
	}

	pose_servo(R3, 143);
	pose_servo(L4, 148);
	if (!pose_step()) {
		return;
	}

	while (pose_active()) {
		// A swings forward while grounded B pushes the body forward.
		// Front legs use a slightly longer stride than rear legs.
		pose_servo(R1, 170);
		pose_servo(L2, 106);
		pose_servo(L1, 78);
		pose_servo(R2, 18);
		if (!pose_step()) {
			return;
		}

		// Soft, simultaneous support exchange: A lands while B lifts.
		pose_servo(R3, 171);
		pose_servo(L4, 176);
		pose_servo(L3, 38);
		pose_servo(R4, 42);
		if (!pose_step()) {
			return;
		}

		// B swings forward while grounded A pushes the body forward.
		pose_servo(L1, 10);
		pose_servo(R2, 76);
		pose_servo(R1, 102);
		pose_servo(L2, 164);
		if (!pose_step()) {
			return;
		}

		// B lands while A lifts. The next cycle continues immediately without
		// returning to the rigid stand pose.
		pose_servo(L3, 10);
		pose_servo(R4, 14);
		pose_servo(R3, 143);
		pose_servo(L4, 148);
		if (!pose_step()) {
			return;
		}
	}

	pose_stand(true);
}

static void pose_backward(void)
{
	pose_face(FACE_WALK, FACE_MODE_LOOP);

	if (!pose_step()) {
		return;
	}

	pose_servo(R3, 143);
	pose_servo(L4, 148);
	if (!pose_step()) {
		return;
	}

	while (pose_active()) {
		// A swings backward while grounded B pushes the body backward.
		pose_servo(R1, 102);
		pose_servo(L2, 164);
		pose_servo(L1, 10);
		pose_servo(R2, 76);
		if (!pose_step()) {
			return;
		}

		// A lands while B lifts.
		pose_servo(R3, 171);
		pose_servo(L4, 176);
		pose_servo(L3, 38);
		pose_servo(R4, 42);
		if (!pose_step()) {
			return;
		}

		// B swings backward while grounded A pushes the body backward.
		pose_servo(L1, 78);
		pose_servo(R2, 18);
		pose_servo(R1, 170);
		pose_servo(L2, 106);
		if (!pose_step()) {
			return;
		}

		// B lands while A lifts for the next uninterrupted cycle.
		pose_servo(L3, 10);
		pose_servo(R4, 14);
		pose_servo(R3, 143);
		pose_servo(L4, 148);
		if (!pose_step()) {
			return;
		}
	}

	pose_stand(true);
}

static void pose_left(void)
{
	pose_face(FACE_WALK, FACE_MODE_LOOP);

	if (!pose_step()) {
		return;
	}

	pose_servo(R3, 143);
	pose_servo(L4, 148);
	if (!pose_step()) {
		return;
	}

	while (pose_active()) {
		// Lifted A resets for a left turn. Grounded B twists the body left:
		// the right side pushes forward and the left side pushes backward.
		pose_servo(R1, 166);
		pose_servo(L2, 160);
		pose_servo(L1, 12);
		pose_servo(R2, 18);
		if (!pose_step()) {
			return;
		}

		// A lands and B lifts without pausing the rhythm.
		pose_servo(R3, 171);
		pose_servo(L4, 176);
		pose_servo(L3, 38);
		pose_servo(R4, 42);
		if (!pose_step()) {
			return;
		}

		// Lifted B resets; grounded A completes the same leftward twist.
		pose_servo(L1, 78);
		pose_servo(R2, 76);
		pose_servo(R1, 102);
		pose_servo(L2, 106);
		if (!pose_step()) {
			return;
		}

		pose_servo(L3, 10);
		pose_servo(R4, 14);
		pose_servo(R3, 143);
		pose_servo(L4, 148);
		if (!pose_step()) {
			return;
		}
	}

	pose_stand(true);
}

static void pose_right(void)
{
	pose_face(FACE_WALK, FACE_MODE_LOOP);
	if (!pose_step()) {
		return;
	}

	pose_servo(R3, 143);
	pose_servo(L4, 148);
	if (!pose_step()) {
		return;
	}

	while (pose_active()) {
		// Exact opposite of the left turn: grounded B twists the body right.
		pose_servo(R1, 102);
		pose_servo(L2, 106);
		pose_servo(L1, 78);
		pose_servo(R2, 76);
		if (!pose_step()) {
			return;
		}

		pose_servo(R3, 171);
		pose_servo(L4, 176);
		pose_servo(L3, 38);
		pose_servo(R4, 42);
		if (!pose_step()) {
			return;
		}

		// Grounded A completes the rightward twist while B resets.
		pose_servo(L1, 10);
		pose_servo(R2, 18);
		pose_servo(R1, 170);
		pose_servo(L2, 164);
		if (!pose_step()) {
			return;
		}

		pose_servo(L3, 10);
		pose_servo(R4, 14);
		pose_servo(R3, 143);
		pose_servo(L4, 148);
		if (!pose_step()) {
			return;
		}
	}

	pose_stand(true);
}

/* ---- Mapping command -> sequence ------------------------------------- */

static void pose_stand_cmd(void)
{
	pose_stand(true);
}

typedef void (*pose_fn)(void);

static const pose_fn poses[MOTION_ACTION_COUNT] = {
	[MOTION_FORWARD] = pose_forward,
	[MOTION_BACKWARD] = pose_backward,
	[MOTION_LEFT] = pose_left,
	[MOTION_RIGHT] = pose_right,
	[MOTION_REST] = pose_rest,
	[MOTION_STAND] = pose_stand_cmd,
	[MOTION_WAVE] = pose_wave,
	[MOTION_DANCE] = pose_dance,
	[MOTION_SWIM] = pose_swim,
	[MOTION_POINT] = pose_point,
	[MOTION_PUSHUP] = pose_pushup,
	[MOTION_BOW] = pose_bow,
	[MOTION_CUTE] = pose_cute,
	[MOTION_FREAKY] = pose_freaky,
	[MOTION_WORM] = pose_worm,
	[MOTION_SHAKE] = pose_shake,
	[MOTION_SHRUG] = pose_shrug,
	[MOTION_DEAD] = pose_dead,
	[MOTION_CRAB] = pose_crab,
};

void pose_run(enum motion_action action)
{
	if ((unsigned int)action < MOTION_ACTION_COUNT && poses[action] != NULL) {
		poses[action]();
	}
}
