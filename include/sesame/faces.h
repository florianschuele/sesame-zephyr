/*
 * Sesame – list of all faces.
 *
 * One line per face: X(ID, "name", fps)
 * The enum, the name table and the FPS table are generated from it.
 * tools/convert_faces.py reads this list as well.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_FACES_H_
#define SESAME_FACES_H_

#define FACE_LIST                                                                                  \
	X(DEFAULT, "default", 1)                                                                   \
	X(WALK, "walk", 1)                                                                         \
	X(REST, "rest", 1)                                                                         \
	X(SWIM, "swim", 1)                                                                         \
	X(DANCE, "dance", 1)                                                                       \
	X(WAVE, "wave", 1)                                                                         \
	X(POINT, "point", 5)                                                                       \
	X(STAND, "stand", 1)                                                                       \
	X(CUTE, "cute", 1)                                                                         \
	X(PUSHUP, "pushup", 1)                                                                     \
	X(FREAKY, "freaky", 1)                                                                     \
	X(BOW, "bow", 1)                                                                           \
	X(WORM, "worm", 1)                                                                         \
	X(SHAKE, "shake", 1)                                                                       \
	X(SHRUG, "shrug", 1)                                                                       \
	X(DEAD, "dead", 2)                                                                         \
	X(CRAB, "crab", 1)                                                                         \
	X(IDLE, "idle", 1)                                                                         \
	X(IDLE_BLINK, "idle_blink", 7)                                                             \
	X(HAPPY, "happy", 1)                                                                       \
	X(TALK_HAPPY, "talk_happy", 1)                                                             \
	X(SAD, "sad", 1)                                                                           \
	X(TALK_SAD, "talk_sad", 1)                                                                 \
	X(ANGRY, "angry", 1)                                                                       \
	X(TALK_ANGRY, "talk_angry", 1)                                                             \
	X(SURPRISED, "surprised", 1)                                                               \
	X(TALK_SURPRISED, "talk_surprised", 1)                                                     \
	X(SLEEPY, "sleepy", 1)                                                                     \
	X(TALK_SLEEPY, "talk_sleepy", 1)                                                           \
	X(LOVE, "love", 1)                                                                         \
	X(TALK_LOVE, "talk_love", 1)                                                               \
	X(EXCITED, "excited", 1)                                                                   \
	X(TALK_EXCITED, "talk_excited", 1)                                                         \
	X(CONFUSED, "confused", 1)                                                                 \
	X(TALK_CONFUSED, "talk_confused", 1)                                                       \
	X(THINKING, "thinking", 1)                                                                 \
	X(TALK_THINKING, "talk_thinking", 1)

enum face_id {
#define X(id, name, fps) FACE_##id,
	FACE_LIST
#undef X
	FACE_COUNT
};

/* How the frames of a face are played back. */
enum face_mode {
	FACE_MODE_LOOP,      /* 0,1,2,0,1,2,... */
	FACE_MODE_ONCE,      /* 0,1,2 and hold */
	FACE_MODE_BOOMERANG, /* 0,1,2,1,0,1,... */
};

#endif /* SESAME_FACES_H_ */
