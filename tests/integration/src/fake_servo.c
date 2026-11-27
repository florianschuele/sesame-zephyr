/*
 * Sesame – recorder that takes the place of the servo driver in the tests.
 * Implements servo.h of the motion module.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include "fake_servo.h"
#include "servo.h"

static int angles[SERVO_COUNT];
static int8_t trims[SERVO_COUNT];
static int sets;
static bool off;
/* One bit per angle 0..180 that the servo was set to. */
static ATOMIC_DEFINE(seen[SERVO_COUNT], 181);

int servo_init(void)
{
	fake_servo_reset();
	return 0;
}

void servo_set(enum servo_id id, int angle)
{
	if ((unsigned int)id >= SERVO_COUNT) {
		return;
	}
	angles[id] = angle;
	off = false;
	sets++;
	if (angle >= 0 && angle <= 180) {
		atomic_set_bit(seen[id], angle);
	}
}

void servo_off(void)
{
	off = true;
}

void servo_set_subtrim(const int8_t subtrim[SERVO_COUNT])
{
	memcpy(trims, subtrim, sizeof(trims));
}

void fake_servo_reset(void)
{
	for (int i = 0; i < SERVO_COUNT; i++) {
		angles[i] = -1;
		for (size_t w = 0; w < ARRAY_SIZE(seen[i]); w++) {
			atomic_clear(&seen[i][w]);
		}
	}
	sets = 0;
	off = false;
}

bool fake_servo_is_off(void)
{
	return off;
}

int fake_servo_angle(enum servo_id id)
{
	return angles[id];
}

int fake_servo_trim(enum servo_id id)
{
	return trims[id];
}

int fake_servo_sets(void)
{
	return sets;
}

bool fake_servo_saw(enum servo_id id, int angle)
{
	return atomic_test_bit(seen[id], angle);
}

bool fake_servo_is_standing(void)
{
	static const int stand[SERVO_COUNT] = {
		[SERVO_R1] = 135, [SERVO_R2] = 45, [SERVO_L1] = 45, [SERVO_L2] = 135,
		[SERVO_R4] = 0,   [SERVO_R3] = 180, [SERVO_L3] = 0, [SERVO_L4] = 180,
	};

	return memcmp(angles, stand, sizeof(stand)) == 0;
}
