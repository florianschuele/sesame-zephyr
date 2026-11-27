/*
 * Sesame – servo driver (use only within motion control).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_SERVO_H_
#define SESAME_SERVO_H_

#include <sesame/protocol.h>

int servo_init(void);

/* Angle 0..180 degrees, subtrim is added and the result is clamped. */
void servo_set(enum servo_id id, int angle);

/* No more pulses: the servos stop holding their position, until the next
 * servo_set().
 */
void servo_off(void);

void servo_set_subtrim(const int8_t subtrim[SERVO_COUNT]);

#endif /* SESAME_SERVO_H_ */
