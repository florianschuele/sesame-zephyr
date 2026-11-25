/*
 * Sesame – text bar over the face (only within the display module).
 *
 * Pure function on a frame buffer, so it can be tested on its own
 * (tests/unit).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_OVERLAY_H_
#define SESAME_OVERLAY_H_

#include <stddef.h>
#include <stdint.h>

/* As in the original: a black bar of 10 rows at the top, the text in rows
 * 1..7, every character 6 pixels wide including the gap.
 */
#define OVERLAY_ROWS     10
#define OVERLAY_TEXT_ROW 1
#define OVERLAY_ADVANCE  6

/* Puts the bar and the first len characters of text over the frame fb
 * (page format, see face_bitmaps.h). pos is the number of pixels the text
 * has moved to the left. Characters outside printable ASCII become '?'.
 */
void overlay_compose(uint8_t *fb, const char *text, size_t len, int pos);

#endif /* SESAME_OVERLAY_H_ */
