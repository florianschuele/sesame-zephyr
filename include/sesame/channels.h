/*
 * Sesame – all zbus channels.
 *
 *   input_chan         Communication -> System      (commands from shell and HTTP)
 *   motion_cmd_chan    System -> Motion control     (what should move)
 *   motion_state_chan  Motion control -> everyone   (what is moving right now)
 *   face_chan          System/Motion control -> Display
 *   face_state_chan    Display -> everyone          (what is on screen right now)
 *   settings_chan      System -> everyone           (settings, read-only)
 *   wifi_cmd_chan      Communication -> Network     (scan, join a network)
 *   net_state_chan     Network -> everyone          (addresses, link state)
 *   wifi_scan_chan     Network -> everyone          (scan results, read-only)
 *   info_text_chan     System -> Display            (text of the overlay, read-only)
 *   overlay_chan       System -> Display            (show/hide the overlay)
 *   battery_chan       Battery monitor -> everyone  (voltage and level)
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

ZBUS_CHAN_DECLARE(input_chan, motion_cmd_chan, motion_state_chan, face_chan, face_state_chan,
		  settings_chan, wifi_cmd_chan, net_state_chan, wifi_scan_chan, info_text_chan,
		  overlay_chan, battery_chan);

/* Limits checked by the settings_chan validator. They cover everything the
 * web interface of the original offers (frameDelay 1..1000, motorCurrentDelay
 * 0..500, walkCycles 1..50) and its serial subtrim range (-90..90). The
 * system clamps incoming values to these limits instead of rejecting them,
 * because the original accepts any number.
 */
#define SETTINGS_FRAME_DELAY_MIN 1
#define SETTINGS_FRAME_DELAY_MAX 2000
#define SETTINGS_MOTOR_DELAY_MAX 500
#define SETTINGS_WALK_CYCLES_MAX 1000
#define SETTINGS_FACE_FPS_MIN    1
#define SETTINGS_FACE_FPS_MAX    60
#define SETTINGS_SUBTRIM_MAX     90

#endif /* SESAME_CHANNELS_H_ */
