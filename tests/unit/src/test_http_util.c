/*
 * Sesame – tests of the text helpers of the HTTP module.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/ztest.h>

#include "http_util.h"

ZTEST_SUITE(http_util, NULL, NULL, NULL, NULL, NULL);

/* ---- http_find_param ------------------------------------------------- */

ZTEST(http_util, test_param_values)
{
	char out[16];

	zassert_true(http_find_param("go=forward", "go", out, sizeof(out)));
	zassert_str_equal(out, "forward");

	zassert_true(http_find_param("motor=3&value=120", "value", out, sizeof(out)));
	zassert_str_equal(out, "120");

	zassert_true(http_find_param("motor=3&value=120", "motor", out, sizeof(out)));
	zassert_str_equal(out, "3");
}

ZTEST(http_util, test_param_without_value_is_present)
{
	char out[16] = "x";

	/* "/cmd?stop" and "/cmd?stop=1" both stop in the original. */
	zassert_true(http_find_param("stop", "stop", out, sizeof(out)));
	zassert_str_equal(out, "");

	strcpy(out, "x");
	zassert_true(http_find_param("a=1&stop=&b=2", "stop", out, sizeof(out)));
	zassert_str_equal(out, "");
}

ZTEST(http_util, test_param_missing)
{
	char out[16] = "untouched";

	zassert_false(http_find_param("", "go", out, sizeof(out)));
	zassert_false(http_find_param("pose=wave", "go", out, sizeof(out)));
	zassert_str_equal(out, "untouched");
}

ZTEST(http_util, test_param_name_must_match_completely)
{
	char out[16];

	/* "motor" must not be found in "motorSpeed" or as part of a value. */
	zassert_false(http_find_param("motorSpeed=fast", "motor", out, sizeof(out)));
	zassert_false(http_find_param("x=motor", "motor", out, sizeof(out)));
	zassert_false(http_find_param("xmotor=1", "motor", out, sizeof(out)));

	zassert_true(http_find_param("motorSpeed=fast&motor=2", "motor", out, sizeof(out)));
	zassert_str_equal(out, "2");
}

ZTEST(http_util, test_param_url_decoding)
{
	char out[32];

	zassert_true(http_find_param("ssid=My+Home%20Net%21", "ssid", out, sizeof(out)));
	zassert_str_equal(out, "My Home Net!");

	/* '&' and '=' inside a value arrive encoded. */
	zassert_true(http_find_param("password=a%26b%3Dc&x=1", "password", out, sizeof(out)));
	zassert_str_equal(out, "a&b=c");

	zassert_true(http_find_param("v=%4a%4B", "v", out, sizeof(out)));
	zassert_str_equal(out, "JK");
}

ZTEST(http_util, test_param_broken_escapes_are_kept)
{
	char out[16];

	zassert_true(http_find_param("v=100%", "v", out, sizeof(out)));
	zassert_str_equal(out, "100%");

	zassert_true(http_find_param("v=%zz&w=1", "v", out, sizeof(out)));
	zassert_str_equal(out, "%zz");

	/* An escape must not reach into the next parameter. */
	zassert_true(http_find_param("v=%4&w=1", "v", out, sizeof(out)));
	zassert_str_equal(out, "%4");
}

ZTEST(http_util, test_param_is_cut_to_the_buffer)
{
	char out[5];

	memset(out, 'x', sizeof(out));
	zassert_true(http_find_param("v=123456789", "v", out, sizeof(out)));
	zassert_str_equal(out, "1234");
}

/* ---- http_to_int ----------------------------------------------------- */

ZTEST(http_util, test_to_int)
{
	zassert_equal(http_to_int("90"), 90);
	zassert_equal(http_to_int("-45"), -45);
	zassert_equal(http_to_int(" 12"), 12);
	zassert_equal(http_to_int("12abc"), 12);
	/* Not a number is 0, like String::toInt(). */
	zassert_equal(http_to_int(""), 0);
	zassert_equal(http_to_int("R1"), 0);
}

/* ---- http_json_string ------------------------------------------------ */

ZTEST(http_util, test_json_as_the_clients_send_it)
{
	char out[16];

	/* JavaScript: JSON.stringify() */
	zassert_true(http_json_string("{\"command\":\"wave\",\"face\":\"happy\"}", "command", out,
				      sizeof(out)));
	zassert_str_equal(out, "wave");
	zassert_true(http_json_string("{\"command\":\"wave\",\"face\":\"happy\"}", "face", out,
				      sizeof(out)));
	zassert_str_equal(out, "happy");

	/* Python: json.dumps(), as used by the companion app */
	zassert_true(http_json_string("{\"command\": \"dance\", \"face\": \"excited\"}", "face",
				      out, sizeof(out)));
	zassert_str_equal(out, "excited");

	/* Pretty-printed */
	zassert_true(http_json_string("{\n  \"face\" :\n    \"sad\"\n}", "face", out,
				      sizeof(out)));
	zassert_str_equal(out, "sad");
}

ZTEST(http_util, test_json_missing_key)
{
	char out[16];

	zassert_false(http_json_string("{}", "command", out, sizeof(out)));
	zassert_false(http_json_string("", "command", out, sizeof(out)));
	zassert_false(http_json_string("{\"face\":\"happy\"}", "command", out, sizeof(out)));
}

ZTEST(http_util, test_json_key_as_a_value_is_no_key)
{
	char out[16];

	/* The word "face" as a value must not be taken for the key. */
	zassert_false(http_json_string("{\"command\":\"face\"}", "face", out, sizeof(out)));

	zassert_true(http_json_string("{\"command\":\"face\",\"face\":\"love\"}", "face", out,
				      sizeof(out)));
	zassert_str_equal(out, "love");
}

ZTEST(http_util, test_json_value_must_be_a_complete_string)
{
	char out[16];

	zassert_false(http_json_string("{\"command\":42}", "command", out, sizeof(out)));
	zassert_false(http_json_string("{\"command\":null}", "command", out, sizeof(out)));
	zassert_false(http_json_string("{\"command\":\"wav", "command", out, sizeof(out)));
	zassert_false(http_json_string("{\"command\"", "command", out, sizeof(out)));
}

ZTEST(http_util, test_json_empty_and_long_values)
{
	char out[6];

	zassert_true(http_json_string("{\"face\":\"\"}", "face", out, sizeof(out)));
	zassert_str_equal(out, "");

	zassert_true(http_json_string("{\"face\":\"talk_surprised\"}", "face", out, sizeof(out)));
	zassert_str_equal(out, "talk_");
}

/* ---- http_json_escape ------------------------------------------------ */

ZTEST(http_util, test_escape)
{
	char out[64];

	zassert_equal(http_json_escape(out, sizeof(out), "HomeNet"), 7);
	zassert_str_equal(out, "HomeNet");

	http_json_escape(out, sizeof(out), "Far \"Away\"");
	zassert_str_equal(out, "Far \\\"Away\\\"");

	http_json_escape(out, sizeof(out), "back\\slash");
	zassert_str_equal(out, "back\\\\slash");

	/* A network name may contain anything, e.g. a line break. */
	http_json_escape(out, sizeof(out), "a\nb\x01");
	zassert_str_equal(out, "a\\u000ab\\u0001");

	http_json_escape(out, sizeof(out), "");
	zassert_str_equal(out, "");
}

ZTEST(http_util, test_escape_never_overflows)
{
	char out[16];
	const char *all_escapes = "\n\n\n\n\n\n\n\n";

	for (size_t size = 0; size <= 12; size++) {
		memset(out, 'x', sizeof(out));

		size_t n = http_json_escape(out, size, all_escapes);

		if (size == 0) {
			zassert_equal(n, 0);
			zassert_equal(out[0], 'x');
			continue;
		}
		zassert_true(n < size, "size %zu: %zu characters", size, n);
		zassert_equal(out[n], 0);
		zassert_equal(out[size], 'x', "size %zu: wrote behind the buffer", size);
		/* Only complete escapes. */
		zassert_equal(n % 6, 0);
	}
}

/* ---- http_append ----------------------------------------------------- */

ZTEST(http_util, test_append_chains)
{
	char out[32];
	size_t n;

	n = http_append(out, sizeof(out), 0, "{\"a\":%d", 1);
	n = http_append(out, sizeof(out), n, ",\"b\":\"%s\"", "x");
	n = http_append(out, sizeof(out), n, "}");

	zassert_str_equal(out, "{\"a\":1,\"b\":\"x\"}");
	zassert_equal(n, strlen(out));
}

ZTEST(http_util, test_append_cuts_instead_of_overflowing)
{
	char out[12];
	size_t n = 0;

	memset(out, 'x', sizeof(out));

	/* Much more than fits, in several steps – as a status response with
	 * a long network name would be.
	 */
	for (int i = 0; i < 10; i++) {
		n = http_append(out, 8, n, "%s", "abcde");
		zassert_true(n <= 7, "step %d: %zu characters", i, n);
		zassert_equal(out[n], 0, "step %d: not terminated", i);
		zassert_equal(strlen(out), n);
	}
	zassert_str_equal(out, "abcdeab");
	zassert_equal(out[8], 'x', "wrote behind the buffer");
}

ZTEST(http_util, test_append_with_no_room)
{
	char out[4] = "abc";

	zassert_equal(http_append(out, sizeof(out), 3, "%d", 12345), 3);
	zassert_str_equal(out, "abc");

	zassert_equal(http_append(out, 0, 0, "x"), 0, "no buffer at all");
	zassert_equal(http_append(out, 1, 0, "x"), 0, "room for the terminator only");
}
