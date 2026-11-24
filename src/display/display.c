/*
 * Sesame – Display.
 *
 * Own thread. Receives face requests via face_chan and plays the
 * animations (loop, once, boomerang). FACE_IDLE enables idle mode:
 * the face then blinks on its own at random intervals, sometimes
 * twice – as in the original.
 *
 * The thread always sleeps until the next event (next frame,
 * next blink or new message). No polling.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "face_bitmaps.h"

LOG_MODULE_REGISTER(display, LOG_LEVEL_INF);

ZBUS_MSG_SUBSCRIBER_DEFINE(display_sub);
ZBUS_CHAN_ADD_OBS(face_chan, display_sub, 3);

#define NEVER INT64_MAX

static const struct device *const dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
static bool dev_ok;

static struct {
	enum face_id face;
	enum face_mode mode;
	const struct face_frames *ff; /* NULL = nothing shown yet */
	uint8_t index;
	int8_t dir;
	bool finished;
	int64_t next_frame;
} anim;

static struct {
	bool active;
	bool blinking;
	uint8_t repeats;
	int64_t next_blink;
} idle;

/* Small random number generator for the blink intervals, needs no hardware. */
static uint32_t rnd_state;

static uint32_t rnd_range(uint32_t min, uint32_t max)
{
	rnd_state ^= rnd_state << 13;
	rnd_state ^= rnd_state >> 17;
	rnd_state ^= rnd_state << 5;
	return min + rnd_state % (max - min);
}

static void show(const uint8_t *frame)
{
	const struct display_buffer_descriptor desc = {
		.buf_size = FACE_FRAME_BYTES,
		.width = FACE_WIDTH,
		.height = FACE_HEIGHT,
		.pitch = FACE_WIDTH,
	};

	if (dev_ok) {
		display_write(dev, 0, 0, &desc, frame);
	}
}

static int64_t frame_interval(void)
{
	return 1000 / face_fps(anim.face);
}

static void set_face(enum face_id face, enum face_mode mode, int64_t now)
{
	anim.mode = mode;
	anim.dir = 1;
	anim.finished = false;

	/* Same face: only the mode changes, the animation keeps running. */
	if (face == anim.face && anim.ff != NULL) {
		return;
	}

	const struct face_frames *ff = &face_frames[face];

	if (ff->count == 0) {
		face = FACE_DEFAULT;
		ff = &face_frames[FACE_DEFAULT];
	}

	anim.face = face;
	anim.ff = ff;
	anim.index = 0;
	anim.next_frame = now + frame_interval();

	/* Without a bitmap (e.g. "stand" in the original) the last frame stays. */
	if (ff->count > 0) {
		show(ff->frames[0]);
	}
}

static bool anim_running(void)
{
	return anim.ff != NULL && anim.ff->count > 1 &&
	       !(anim.mode == FACE_MODE_ONCE && anim.finished);
}

static void anim_tick(int64_t now)
{
	if (!anim_running() || now < anim.next_frame) {
		return;
	}
	anim.next_frame = now + frame_interval();

	uint8_t last = anim.ff->count - 1;

	switch (anim.mode) {
	case FACE_MODE_LOOP:
		anim.index = (anim.index + 1) % anim.ff->count;
		break;
	case FACE_MODE_ONCE:
		if (anim.index >= last) {
			anim.finished = true;
		} else {
			anim.index++;
		}
		break;
	case FACE_MODE_BOOMERANG:
		if (anim.dir > 0 && anim.index >= last) {
			anim.dir = -1;
		} else if (anim.dir < 0 && anim.index == 0) {
			anim.dir = 1;
		}
		anim.index += anim.dir;
		break;
	}

	show(anim.ff->frames[anim.index]);
}

static void idle_enter(int64_t now)
{
	idle.active = true;
	idle.blinking = false;
	idle.repeats = 0;
	set_face(FACE_IDLE, FACE_MODE_BOOMERANG, now);
	idle.next_blink = now + rnd_range(3000, 7000);
}

static void idle_tick(int64_t now)
{
	if (!idle.active) {
		return;
	}

	if (!idle.blinking) {
		if (now >= idle.next_blink) {
			idle.blinking = true;
			if (idle.repeats == 0 && rnd_range(0, 100) < 30) {
				idle.repeats = 1; /* double blink */
			}
			set_face(FACE_IDLE_BLINK, FACE_MODE_ONCE, now);
		}
		return;
	}

	if (anim.finished || !anim_running()) {
		idle.blinking = false;
		set_face(FACE_IDLE, FACE_MODE_BOOMERANG, now);
		if (idle.repeats > 0) {
			idle.repeats--;
			idle.next_blink = now + rnd_range(120, 220);
		} else {
			idle.next_blink = now + rnd_range(3000, 7000);
		}
	}
}

static int64_t next_event(void)
{
	int64_t t = anim_running() ? anim.next_frame : NEVER;

	if (idle.active && !idle.blinking) {
		t = MIN(t, idle.next_blink);
	}
	return t;
}

static void display_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	const struct zbus_channel *chan;
	struct face_msg msg;

	rnd_state = k_cycle_get_32() | 1;

	dev_ok = device_is_ready(dev);
	if (dev_ok) {
		display_blanking_off(dev);
		LOG_INF("Display ready: %s", dev->name);
	} else {
		/* Keep running so that face_chan gets drained. */
		LOG_ERR("Display %s not ready", dev->name);
	}

	for (;;) {
		int64_t t = next_event();
		k_timeout_t timeout = (t == NEVER) ? K_FOREVER
						   : K_MSEC(MAX(t - k_uptime_get(), 0));

		if (zbus_sub_wait_msg(&display_sub, &chan, &msg, timeout) == 0 &&
		    (unsigned int)msg.face < FACE_COUNT) {
			int64_t now = k_uptime_get();

			if (msg.face == FACE_IDLE) {
				idle_enter(now);
			} else {
				idle.active = false;
				set_face(msg.face, msg.mode, now);
			}
		}

		int64_t now = k_uptime_get();

		anim_tick(now);
		idle_tick(now);
	}
}

K_THREAD_DEFINE(display_tid, 2048, display_thread, NULL, NULL, NULL, 7, 0, 0);
