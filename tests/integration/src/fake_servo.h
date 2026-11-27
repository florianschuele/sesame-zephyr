/*
 * Sesame – recorder that takes the place of the servo driver in the tests.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_FAKE_SERVO_H_
#define SESAME_FAKE_SERVO_H_

#include <stdbool.h>
#include <stdint.h>
#include <sesame/protocol.h>

/* Forgets everything that was recorded. */
void fake_servo_reset(void);

/* Last angle the servo was set to (without subtrim), -1 if never. */
int fake_servo_angle(enum servo_id id);

/* Subtrim the motion control handed over for the servo. */
int fake_servo_trim(enum servo_id id);

/* Number of servo_set() calls since the reset. */
int fake_servo_sets(void);

/* True if the servo was set to exactly this angle at any time since the reset. */
bool fake_servo_saw(enum servo_id id, int angle);

/* True if the servos were switched off and not set since. */
bool fake_servo_is_off(void);

/* True if the servos are in the stand pose of the original. */
bool fake_servo_is_standing(void);

#endif /* SESAME_FAKE_SERVO_H_ */
