/*
 * Sesame – all zbus channels.
 *
 *   input_chan         Communication -> System      (commands from shell, later HTTP)
 *   motion_cmd_chan    System -> Motion control     (what should move)
 *   motion_state_chan  Motion control -> everyone   (what is moving right now)
 *   face_chan          System/Motion control -> Display
 *   settings_chan      System -> everyone           (settings, read-only)
 *
 * Whoever subscribes to a channel registers itself in its own module with
 * ZBUS_CHAN_ADD_OBS(). channels.c therefore does not know a single module.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_CHANNELS_H_
#define SESAME_CHANNELS_H_

#include <zephyr/zbus/zbus.h>
#include <sesame/protocol.h>

ZBUS_CHAN_DECLARE(input_chan, motion_cmd_chan, motion_state_chan, face_chan, settings_chan);

/* Limits checked by the settings_chan validator. */
#define SETTINGS_FRAME_DELAY_MIN 20
#define SETTINGS_FRAME_DELAY_MAX 2000
#define SETTINGS_MOTOR_DELAY_MAX 200
#define SETTINGS_SUBTRIM_MAX     45

#endif /* SESAME_CHANNELS_H_ */
