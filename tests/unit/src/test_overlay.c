/*
 * Sesame – tests of the text bar over the face.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/ztest.h>

#include "face_bitmaps.h"
#include "font5x7.h"
#include "overlay.h"

/* One guard page before and after the frame. */
static uint8_t memory[FACE_WIDTH + FACE_FRAME_BYTES + FACE_WIDTH];
static uint8_t *const fb = &memory[FACE_WIDTH];

ZTEST_SUITE(overlay, NULL, NULL, NULL, NULL, NULL);

static void fill(uint8_t value)
{
	memset(memory, 0x5a, sizeof(memory));
	memset(fb, value, FACE_FRAME_BYTES);
}

static bool pixel(int x, int y)
{
	return (fb[(y / 8) * FACE_WIDTH + x] >> (y % 8)) & 1;
}

/* Column col of character c as it has to appear in page 0. */
static uint8_t column(char c, int col)
{
	return font5x7[c - FONT_FIRST][col] << OVERLAY_TEXT_ROW;
}

ZTEST(overlay, test_bar_covers_ten_rows_and_nothing_else)
{
	fill(0xff); /* a completely white face */
	overlay_compose(fb, "", 0, 0);

	for (int x = 0; x < FACE_WIDTH; x++) {
		for (int y = 0; y < FACE_HEIGHT; y++) {
			zassert_equal(pixel(x, y), y >= OVERLAY_ROWS, "pixel %d,%d", x, y);
		}
	}
	for (int i = 0; i < FACE_WIDTH; i++) {
		zassert_equal(memory[i], 0x5a, "wrote before the frame");
		zassert_equal(memory[FACE_WIDTH + FACE_FRAME_BYTES + i], 0x5a,
			      "wrote behind the frame");
	}
}

ZTEST(overlay, test_text_is_in_rows_one_to_seven)
{
	fill(0x00);
	/* Characters that use the full height. */
	overlay_compose(fb, "Hg|", 3, 0);

	for (int x = 0; x < FACE_WIDTH; x++) {
		zassert_false(pixel(x, 0), "row 0 stays empty");
		zassert_false(pixel(x, 8), "row 8 stays empty");
		zassert_false(pixel(x, 9), "row 9 stays empty");
	}
	zassert_true(pixel(0, 1), "'H' starts in row 1");
	zassert_true(pixel(0, 7), "'H' ends in row 7");
}

ZTEST(overlay, test_characters_are_six_pixels_apart)
{
	const char *text = "AB";

	fill(0xff);
	overlay_compose(fb, text, 2, 0);

	for (int col = 0; col < FONT_WIDTH; col++) {
		zassert_equal(fb[col], column('A', col), "A column %d", col);
		zassert_equal(fb[OVERLAY_ADVANCE + col], column('B', col), "B column %d", col);
	}
	zassert_equal(fb[5], 0, "gap after A");
	zassert_equal(fb[11], 0, "gap after B");
	zassert_equal(fb[12], 0, "nothing after the text");
}

ZTEST(overlay, test_scrolling_moves_the_text_left)
{
	fill(0x00);
	overlay_compose(fb, "AB", 2, 2);

	/* A has lost its first two columns. */
	zassert_equal(fb[0], column('A', 2));
	zassert_equal(fb[1], column('A', 3));
	zassert_equal(fb[2], column('A', 4));
	zassert_equal(fb[3], 0);
	zassert_equal(fb[4], column('B', 0));

	/* A is gone, B is cut. */
	fill(0x00);
	overlay_compose(fb, "AB", 2, 8);
	zassert_equal(fb[0], column('B', 2));
	zassert_equal(fb[2], column('B', 4));
	zassert_equal(fb[3], 0);

	/* Everything has left the screen. */
	fill(0x00);
	overlay_compose(fb, "AB", 2, 12);
	for (int x = 0; x < FACE_WIDTH; x++) {
		zassert_equal(fb[x], 0);
	}
}

ZTEST(overlay, test_text_is_cut_at_the_right_edge)
{
	char text[40];

	memset(text, 'M', sizeof(text));
	fill(0x00);
	overlay_compose(fb, text, sizeof(text), 0);

	/* 21 complete characters fit, the 22nd shows its first two columns. */
	zassert_equal(fb[20 * OVERLAY_ADVANCE], column('M', 0));
	zassert_equal(fb[126], column('M', 0));
	zassert_equal(fb[127], column('M', 1));
	/* Page 1 belongs to the face. */
	zassert_equal(fb[FACE_WIDTH], 0);
	for (int i = 0; i < FACE_WIDTH; i++) {
		zassert_equal(memory[i], 0x5a, "wrote before the frame");
	}
}

ZTEST(overlay, test_only_len_characters_are_drawn)
{
	fill(0x00);
	overlay_compose(fb, "ABCD", 1, 0);

	zassert_equal(fb[0], column('A', 0));
	for (int x = OVERLAY_ADVANCE; x < FACE_WIDTH; x++) {
		zassert_equal(fb[x], 0, "column %d", x);
	}
}

ZTEST(overlay, test_unknown_characters_become_a_question_mark)
{
	const char text[] = {'\t', (char)0xe4, 0x7f};

	fill(0x00);
	overlay_compose(fb, text, sizeof(text), 0);

	for (int i = 0; i < 3; i++) {
		for (int col = 0; col < FONT_WIDTH; col++) {
			zassert_equal(fb[i * OVERLAY_ADVANCE + col], column('?', col),
				      "character %d column %d", i, col);
		}
	}
}

ZTEST(overlay, test_face_below_the_bar_is_kept)
{
	fill(0x00);
	fb[FACE_WIDTH + 3] = 0xff;             /* rows 8..15 */
	fb[5 * FACE_WIDTH + 100] = 0xa5;       /* somewhere in the middle */
	fb[FACE_FRAME_BYTES - 1] = 0x81;       /* last byte */
	overlay_compose(fb, "Sesame", 6, 0);

	zassert_equal(fb[FACE_WIDTH + 3], 0xfc, "rows 8 and 9 cleared, 10..15 kept");
	zassert_equal(fb[5 * FACE_WIDTH + 100], 0xa5);
	zassert_equal(fb[FACE_FRAME_BYTES - 1], 0x81);
}
