/*
 * Sesame – motion control.
 *
 * Own thread. Receives commands via motion_cmd_chan, plays the movement
 * sequences from poses.c and reports the state on motion_state_chan.
 * Face requests from the sequences go to face_chan – the display module
 * does not know this module.
 *
 * Instead of the Arduino tricks (servicing the web server and animation
 * in the middle of delay()), this thread simply waits on its zbus mailbox:
 * a pause ends either when the time is up or, for walking movements,
 * as soon as a different command arrives.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "pose_api.h"
#include "servo.h"

LOG_MODULE_REGISTER(motion, LOG_LEVEL_INF);

ZBUS_MSG_SUBSCRIBER_DEFINE(motion_sub);
ZBUS_CHAN_ADD_OBS(motion_cmd_chan, motion_sub, 3);

/* Only used by the motion thread, hence no locking. */
static enum motion_action running; /* action currently being executed */
static enum motion_action latest;  /* most recently requested action */
static struct motion_msg pending;  /* next command after the running action */
static bool has_pending;
static struct settings_msg settings;

/* Sets single servos right away, also in the middle of a movement. As in
 * the original this neither interrupts the movement nor counts as one.
 */
static void apply_servo(const struct motion_msg *msg)
{
	zbus_chan_read(&settings_chan, &settings, K_MSEC(50));
	servo_set_subtrim(settings.subtrim);

	if (msg->servo != SERVO_ALL) {
		servo_set(msg->servo, msg->angle);
		return;
	}
	for (int i = 0; i < SERVO_COUNT; i++) {
		servo_set(i, msg->angle);
		k_msleep(settings.motor_delay_ms);
	}
}

static void take(const struct motion_msg *msg)
{
	if (msg->action == MOTION_SERVO) {
		apply_servo(msg);
		return;
	}
	/* Ignore repeats of the running command (e.g. key held down). */
	if (msg->action == running && latest == running) {
		return;
	}
	pending = *msg;
	has_pending = true;
	latest = msg->action;
}

/* Waits ms milliseconds while accepting new commands.
 * abortable: return early as soon as a different command is pending.
 */
static void wait_ms(int32_t ms, bool abortable)
{
	int64_t end = k_uptime_get() + ms;
	const struct zbus_channel *chan;
	struct motion_msg msg;

	for (;;) {
		int64_t left = end - k_uptime_get();

		if (left <= 0 || (abortable && latest != running)) {
			return;
		}
		if (zbus_sub_wait_msg(&motion_sub, &chan, &msg, K_MSEC(left)) == 0) {
			take(&msg);
		}
	}
}

static void publish_state(enum motion_action action)
{
	struct motion_state_msg state = {.action = action};

	zbus_chan_pub(&motion_state_chan, &state, K_MSEC(50));
}

/* ---- pose_api.h ------------------------------------------------------ */

void pose_servo(enum servo_id id, int angle)
{
	servo_set(id, angle);
	wait_ms(settings.motor_delay_ms, false);
}

void pose_sleep(int32_t ms)
{
	wait_ms(ms, false);
}

bool pose_active(void)
{
	return latest == running;
}

bool pose_step(void)
{
	wait_ms(settings.frame_delay_ms, true);
	if (!pose_active()) {
		pose_stand(true);
		return false;
	}
	return true;
}

void pose_face(enum face_id face, enum face_mode mode)
{
	struct face_msg msg = {.face = face, .mode = mode};

	zbus_chan_pub(&face_chan, &msg, K_MSEC(50));
}

void pose_idle(void)
{
	pose_face(FACE_IDLE, FACE_MODE_BOOMERANG);
}

/* ---- Thread ---------------------------------------------------------- */

static void execute(const struct motion_msg *msg)
{
	/* Settings are global state: read them fresh at the start of each action. */
	zbus_chan_read(&settings_chan, &settings, K_MSEC(50));
	servo_set_subtrim(settings.subtrim);

	running = msg->action;
	publish_state(running);
	LOG_INF("Start: %s", motion_action_name(running));

	switch (msg->action) {
	case MOTION_NONE:
	case MOTION_STOP:
		/* Stop ends running movements via pose_step(). Nothing to do when idle. */
		break;
	case MOTION_OFF:
		/* Sit down first, so the robot does not drop. */
		pose_run(MOTION_REST);
		servo_off();
		break;
	default:
		pose_run(msg->action);
		break;
	}

	running = MOTION_NONE;
	if (!has_pending) {
		latest = MOTION_NONE;
	}
	publish_state(MOTION_NONE);
}

static void motion_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	const struct zbus_channel *chan;
	struct motion_msg msg;

	/* Keep running on errors: commands are still processed
	 * (faces, state), only the servos stay silent.
	 */
	if (servo_init() != 0) {
		LOG_ERR("Servos not available");
	}

	for (;;) {
		if (has_pending) {
			msg = pending;
			has_pending = false;
		} else if (zbus_sub_wait_msg(&motion_sub, &chan, &msg, K_FOREVER) == 0) {
			if (msg.action == MOTION_SERVO) {
				apply_servo(&msg);
				continue;
			}
			latest = msg.action;
		} else {
			continue;
		}
		execute(&msg);
	}
}

K_THREAD_DEFINE(motion_tid, 2048, motion_thread, NULL, NULL, NULL, 5, 0, 0);
