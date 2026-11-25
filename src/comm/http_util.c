/*
 * Sesame – text helpers of the HTTP module.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_util.h"

static int hex_value(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	c = tolower((unsigned char)c);
	return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
}

bool http_find_param(const char *params, const char *name, char *out, size_t out_size)
{
	size_t name_len = strlen(name);

	for (const char *p = params; *p != 0;) {
		const char *end = p + strcspn(p, "&");

		if (strncmp(p, name, name_len) == 0 &&
		    (p + name_len == end || p[name_len] == '=')) {
			const char *v = p + name_len + (p[name_len] == '=' ? 1 : 0);
			size_t n = 0;

			while (v < end && n + 1 < out_size) {
				if (*v == '%' && end - v >= 3 && hex_value(v[1]) >= 0 &&
				    hex_value(v[2]) >= 0) {
					out[n++] = (char)(hex_value(v[1]) << 4 | hex_value(v[2]));
					v += 3;
				} else {
					out[n++] = (*v == '+') ? ' ' : *v;
					v++;
				}
			}
			out[n] = 0;
			return true;
		}
		p = (*end == '&') ? end + 1 : end;
	}
	return false;
}

long http_to_int(const char *text)
{
	return strtol(text, NULL, 10);
}

bool http_json_string(const char *json, const char *key, char *out, size_t out_size)
{
	char pattern[24];
	const char *p = json;

	snprintf(pattern, sizeof(pattern), "\"%s\"", key);

	while ((p = strstr(p, pattern)) != NULL) {
		p += strlen(pattern);
		while (isspace((unsigned char)*p)) {
			p++;
		}
		if (*p != ':') {
			continue;
		}
		p++;
		while (isspace((unsigned char)*p)) {
			p++;
		}
		if (*p != '"') {
			continue;
		}
		p++;

		const char *end = strchr(p, '"');

		if (end == NULL) {
			return false;
		}

		size_t n = (size_t)(end - p);

		if (n > out_size - 1) {
			n = out_size - 1;
		}
		memcpy(out, p, n);
		out[n] = 0;
		return true;
	}
	return false;
}

size_t http_json_escape(char *out, size_t out_size, const char *text)
{
	size_t n = 0;

	/* The longest escape is 6 characters, plus the terminator. */
	for (; *text != 0 && n + 7 <= out_size; text++) {
		unsigned char c = *text;

		if (c == '\\' || c == '"') {
			out[n++] = '\\';
			out[n++] = c;
		} else if (c < 0x20) {
			n += snprintf(&out[n], out_size - n, "\\u%04x", c);
		} else {
			out[n++] = c;
		}
	}
	if (out_size > 0) {
		out[n] = 0;
	}
	return n;
}

size_t http_append(char *out, size_t size, size_t n, const char *fmt, ...)
{
	va_list args;
	int written;

	if (size == 0 || n >= size - 1) {
		return n;
	}

	va_start(args, fmt);
	written = vsnprintf(&out[n], size - n, fmt, args);
	va_end(args);

	if (written < 0) {
		out[n] = 0;
		return n;
	}
	/* vsnprintf() returns what it would have written without the limit. */
	return (size_t)written < size - n ? n + written : size - 1;
}
