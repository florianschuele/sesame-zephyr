/*
 * Sesame – text helpers of the HTTP module (only within communication).
 *
 * Pure functions without any dependency on the server, so they can be
 * tested on their own (tests/unit).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_HTTP_UTIL_H_
#define SESAME_HTTP_UTIL_H_

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

/* Looks up name in "a=1&b=2" and stores the URL-decoded value, cut to
 * out_size - 1 characters. A parameter without a value ("stop" or "stop=")
 * is present and empty. Returns false and leaves out alone if it is missing.
 */
bool http_find_param(const char *params, const char *name, char *out, size_t out_size);

/* Like String::toInt() of the original: 0 if the text is not a number. */
long http_to_int(const char *text);

/* Value of "key" in a flat JSON object: {"key": "value"}. The original only
 * looks for the text "key":"value" and does not parse JSON either. Returns
 * false if the key is missing or its value is not a complete string.
 */
bool http_json_string(const char *json, const char *key, char *out, size_t out_size);

/* Writes text as the content of a JSON string, escaped like jsonEscape() of
 * the original. Always terminates out; returns the number of characters.
 */
size_t http_json_escape(char *out, size_t out_size, const char *text);

/* Appends formatted text to out, which holds n characters so far and has
 * room for size bytes. Returns the new number of characters. Text that does
 * not fit is cut; the result is always terminated and never longer than
 * size - 1, so calls can be chained without checks.
 */
size_t http_append(char *out, size_t size, size_t n, const char *fmt, ...)
	__attribute__((format(printf, 4, 5)));

#endif /* SESAME_HTTP_UTIL_H_ */
