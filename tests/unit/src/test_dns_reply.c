/*
 * Sesame – tests of the DNS responses of the captive portal.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/ztest.h>

#include "dns_reply.h"

#define TYPE_A    1
#define TYPE_AAAA 28
#define HEADER    12

static const uint8_t robot[4] = {192, 168, 4, 1};
static uint8_t buf[512];

ZTEST_SUITE(dns_reply, NULL, NULL, NULL, NULL, NULL);

/* Writes a query for name ("a.b.c") into buf, returns its length. */
static size_t make_query(const char *name, uint16_t type, uint16_t flags)
{
	size_t n = HEADER;

	memset(buf, 0xee, sizeof(buf));
	sys_put_be16(0x1234, &buf[0]); /* id */
	sys_put_be16(flags, &buf[2]);
	sys_put_be16(1, &buf[4]); /* questions */
	sys_put_be16(0, &buf[6]);
	sys_put_be16(0, &buf[8]);
	sys_put_be16(0, &buf[10]);

	while (*name != 0) {
		size_t len = strcspn(name, ".");

		buf[n++] = len;
		memcpy(&buf[n], name, len);
		n += len;
		name += len + (name[len] == '.' ? 1 : 0);
	}
	buf[n++] = 0;
	sys_put_be16(type, &buf[n]);
	sys_put_be16(1, &buf[n + 2]); /* class IN */
	return n + 4;
}

static uint16_t flags(void)
{
	return sys_get_be16(&buf[2]);
}

static uint16_t answers(void)
{
	return sys_get_be16(&buf[6]);
}

ZTEST(dns_reply, test_every_name_is_the_robot)
{
	static const char *const names[] = {
		"connectivitycheck.gstatic.com",
		"captive.apple.com",
		"www.msftconnecttest.com",
		"x",
	};

	for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
		size_t qlen = make_query(names[i], TYPE_A, 0x0100);
		size_t len = captive_dns_reply(buf, qlen, sizeof(buf), robot);
		const uint8_t *a = &buf[qlen];

		zassert_equal(len, qlen + 16, "%s", names[i]);
		zassert_equal(sys_get_be16(&buf[0]), 0x1234, "id is kept");
		zassert_equal(flags(), 0x8580, "response, authoritative, RD and RA, no error");
		zassert_equal(sys_get_be16(&buf[4]), 1, "question is repeated");
		zassert_equal(answers(), 1);

		zassert_equal(sys_get_be16(&a[0]), 0xc00c, "name points to the question");
		zassert_equal(sys_get_be16(&a[2]), TYPE_A);
		zassert_equal(sys_get_be16(&a[4]), 1, "class IN");
		zassert_true(sys_get_be32(&a[6]) > 0, "TTL");
		zassert_equal(sys_get_be16(&a[10]), 4, "address length");
		zassert_mem_equal(&a[12], robot, 4);
	}
}

ZTEST(dns_reply, test_recursion_flag_is_copied)
{
	size_t qlen = make_query("example.org", TYPE_A, 0x0000);

	zassert_equal(captive_dns_reply(buf, qlen, sizeof(buf), robot), qlen + 16);
	zassert_equal(flags(), 0x8480, "RD not set in the query, not set in the response");
}

ZTEST(dns_reply, test_other_types_get_an_empty_answer)
{
	/* An error here would make phones give up instead of using the A record. */
	size_t qlen = make_query("captive.apple.com", TYPE_AAAA, 0x0100);

	zassert_equal(captive_dns_reply(buf, qlen, sizeof(buf), robot), qlen);
	zassert_equal(flags() & 0x000f, 0, "no error");
	zassert_equal(answers(), 0);
	zassert_equal(sys_get_be16(&buf[4]), 1);
}

ZTEST(dns_reply, test_additional_records_are_dropped)
{
	/* Resolvers add an OPT record (EDNS) behind the question. */
	static const uint8_t opt[] = {0, 0, 41, 0x04, 0xd0, 0, 0, 0, 0, 0, 0};
	size_t qlen = make_query("example.org", TYPE_A, 0x0100);

	memcpy(&buf[qlen], opt, sizeof(opt));
	sys_put_be16(1, &buf[10]);

	zassert_equal(captive_dns_reply(buf, qlen + sizeof(opt), sizeof(buf), robot), qlen + 16);
	zassert_equal(answers(), 1);
	zassert_equal(sys_get_be16(&buf[8]), 0);
	zassert_equal(sys_get_be16(&buf[10]), 0, "no additional records");
	zassert_mem_equal(&buf[qlen + 12], robot, 4);
}

ZTEST(dns_reply, test_responses_and_fragments_are_ignored)
{
	size_t qlen = make_query("example.org", TYPE_A, 0x8180);

	zassert_equal(captive_dns_reply(buf, qlen, sizeof(buf), robot), 0, "a response");

	make_query("example.org", TYPE_A, 0x0100);
	zassert_equal(captive_dns_reply(buf, HEADER - 1, sizeof(buf), robot), 0, "too short");
	zassert_equal(captive_dns_reply(buf, 0, sizeof(buf), robot), 0, "empty");
}

ZTEST(dns_reply, test_unusual_queries_are_refused)
{
	size_t qlen;
	size_t len;

	/* Two questions */
	qlen = make_query("example.org", TYPE_A, 0x0100);
	sys_put_be16(2, &buf[4]);
	len = captive_dns_reply(buf, qlen, sizeof(buf), robot);
	zassert_equal(len, HEADER);
	zassert_equal(flags() & 0x000f, 4, "not implemented");
	zassert_equal(sys_get_be16(&buf[4]), 0);
	zassert_equal(answers(), 0);

	/* Not a standard query (opcode 2 = status) */
	qlen = make_query("example.org", TYPE_A, 0x1000);
	len = captive_dns_reply(buf, qlen, sizeof(buf), robot);
	zassert_equal(len, HEADER);
	zassert_equal(flags() & 0x000f, 4);

	/* Question cut off in the middle of the name */
	qlen = make_query("example.org", TYPE_A, 0x0100);
	len = captive_dns_reply(buf, qlen - 6, sizeof(buf), robot);
	zassert_equal(len, HEADER);
	zassert_equal(flags() & 0x000f, 4);

	/* A compressed name (pointer) in the question */
	qlen = make_query("example.org", TYPE_A, 0x0100);
	buf[HEADER] = 0xc0;
	len = captive_dns_reply(buf, qlen, sizeof(buf), robot);
	zassert_equal(len, HEADER);
	zassert_equal(flags() & 0x000f, 4);
}

ZTEST(dns_reply, test_nothing_is_written_behind_the_buffer)
{
	size_t qlen = make_query("example.org", TYPE_A, 0x0100);

	/* No room for the answer: the question alone comes back. */
	for (size_t size = qlen; size < qlen + 16; size++) {
		make_query("example.org", TYPE_A, 0x0100);
		zassert_equal(captive_dns_reply(buf, qlen, size, robot), qlen, "size %zu", size);
		zassert_equal(answers(), 0);
		zassert_equal(buf[qlen], 0xee, "size %zu: wrote behind the question", size);
	}

	make_query("example.org", TYPE_A, 0x0100);
	zassert_equal(captive_dns_reply(buf, qlen, qlen + 16, robot), qlen + 16);
	zassert_equal(buf[qlen + 16], 0xee);

	/* A packet longer than its buffer cannot be. */
	zassert_equal(captive_dns_reply(buf, qlen, qlen - 1, robot), 0);
}
