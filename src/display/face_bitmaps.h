/*
 * Sesame – face bitmaps (only within the display module).
 *
 * The bitmaps are already in the native format of the SSD1306/SSD1315:
 * 8 pages of 128 bytes each, one byte = 8 pixels vertically, bit 0 at the top.
 * Generated with tools/convert_faces.py from the Arduino file face-bitmaps.h.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_FACE_BITMAPS_H_
#define SESAME_FACE_BITMAPS_H_

#include <stdint.h>
#include <sesame/faces.h>

#define FACE_WIDTH       128
#define FACE_HEIGHT      64
#define FACE_FRAME_BYTES (FACE_WIDTH * FACE_HEIGHT / 8)
#define FACE_MAX_FRAMES  6

struct face_frames {
	uint8_t count; /* 0 = no bitmap available, display uses FACE_DEFAULT */
	const uint8_t *frames[FACE_MAX_FRAMES];
};

extern const struct face_frames face_frames[FACE_COUNT];

#endif /* SESAME_FACE_BITMAPS_H_ */
