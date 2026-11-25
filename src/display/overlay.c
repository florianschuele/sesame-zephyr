/*
 * Sesame – text bar over the face.
 *
 * The frames are in page format (one byte = 8 pixels vertically, bit 0 at
 * the top), just like the font. A column of a character is therefore a
 * single shifted byte in page 0.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/sys/util.h>

#include "face_bitmaps.h"
#include "font5x7.h"
#include "overlay.h"

BUILD_ASSERT(OVERLAY_ROWS > 8 && OVERLAY_ROWS < 16 && OVERLAY_TEXT_ROW + 7 <= 8);
BUILD_ASSERT(OVERLAY_ADVANCE == FONT_ADVANCE);

void overlay_compose(uint8_t *fb, const char *text, size_t len, int pos)
{
	memset(fb, 0, FACE_WIDTH);
	for (int x = 0; x < FACE_WIDTH; x++) {
		fb[FACE_WIDTH + x] &= (uint8_t)~BIT_MASK(OVERLAY_ROWS - 8);
	}

	if (pos < 0) {
		pos = 0;
	}

	/* Only the characters that are at least partly visible. */
	for (size_t i = pos / FONT_ADVANCE; i < len; i++) {
		int x0 = (int)i * FONT_ADVANCE - pos;
		uint8_t c = text[i];

		if (x0 >= FACE_WIDTH) {
			break;
		}
		if (c < FONT_FIRST || c > FONT_LAST) {
			c = '?';
		}
		for (int col = 0; col < FONT_WIDTH; col++) {
			int x = x0 + col;

			if (x >= 0 && x < FACE_WIDTH) {
				fb[x] = font5x7[c - FONT_FIRST][col] << OVERLAY_TEXT_ROW;
			}
		}
	}
}
