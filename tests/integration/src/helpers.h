/*
 * Sesame – what the tests share: they act like a communication module
 * (send to input_chan) and look at the state channels like one.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_TEST_HELPERS_H_
#define SESAME_TEST_HELPERS_H_

#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include <sesame/channels.h>

/* Time for the other threads to take a message and react. */
#define SETTLE K_MSEC(50)

/* All return what zbus_chan_pub() returns: 0, or -ENOMSG if a validator
 * rejects the message.
 */
int send_motion(enum motion_action action);
int send_face(enum face_id face);
int send_servo(uint8_t id, int angle);
int send_setting(enum setting_id id, uint8_t index, int32_t value);

enum motion_action motion_now(void);
enum face_id face_now(void);
struct settings_msg settings_now(void);
bool overlay_now(void);

/* Wait until the state is reached; false if it is not within timeout_ms. */
bool wait_motion(enum motion_action action, int timeout_ms);
bool wait_face(enum face_id face, int timeout_ms);

/* Stops whatever runs and waits until the robot stands still. For the
 * start of a test, so tests do not depend on each other.
 */
void settle_robot(void);

#endif /* SESAME_TEST_HELPERS_H_ */
