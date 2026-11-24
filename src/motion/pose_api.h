/*
 * Sesame – toolbox for movement sequences (poses.c).
 *
 * The sequences are pure choreography: servo angles, pauses, faces.
 * How this is implemented (PWM, zbus, abort on new commands) lives
 * in motion.c. Corresponds to the Arduino functions:
 *
 *   setServoAngle()                 -> pose_servo()
 *   delayWithFace()                 -> pose_sleep()
 *   pressingCheck(cmd, frameDelay)  -> pose_step()
 *   while (currentCommand == cmd)   -> while (pose_active())
 *   setFaceWithMode()               -> pose_face()
 *   enterIdle()                     -> pose_idle()
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_POSE_API_H_
#define SESAME_POSE_API_H_

#include <stdbool.h>
#include <sesame/protocol.h>

/* Set a servo and then wait briefly (setting motor_delay_ms). */
void pose_servo(enum servo_id id, int angle);

/* Wait. New commands are queued but do not abort. */
void pose_sleep(int32_t ms);

/* Wait one step (frame_delay_ms). If a different command arrives, the
 * robot takes the stand pose and false is returned.
 */
bool pose_step(void);

/* true as long as no command other than the running one has been requested. */
bool pose_active(void);

void pose_face(enum face_id face, enum face_mode mode);
void pose_idle(void);

/* Provided by poses.c. */
void pose_stand(bool with_face);
void pose_run(enum motion_action action);

#endif /* SESAME_POSE_API_H_ */
