/*
 * Sesame – network: DNS server for the captive portal.
 *
 * Answers every name with the address of the robot, like the DNSServer
 * with the "*" entry in the original. A phone that joins the robot's
 * network looks up a test address, ends up at the web server and offers
 * the controller page as the login page of the network.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/socket.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(captive_dns, LOG_LEVEL_INF);

#define DNS_HEADER_LEN  12
#define DNS_FLAG_QR     0x8000 /* response */
#define DNS_FLAG_OPCODE 0x7800
#define DNS_FLAG_AA     0x0400 /* authoritative */
#define DNS_FLAG_RD     0x0100 /* recursion desired, copied from the query */
#define DNS_FLAG_RA     0x0080 /* recursion available */
#define DNS_RCODE_NOTIMP 4
#define DNS_TYPE_A      1
#define DNS_CLASS_IN    1
#define DNS_TTL_S       60
#define DNS_ANSWER_LEN  16

/* Returns the length of the first question (name, type, class), 0 if the
 * packet is malformed. Compressed names do not occur in questions.
 */
static size_t question_len(const uint8_t *q, size_t len, uint16_t *type)
{
	size_t i = 0;

	while (i < len && q[i] != 0) {
		if (q[i] > 63) {
			return 0;
		}
		i += q[i] + 1;
	}
	if (i + 5 > len) {
		return 0;
	}
	*type = sys_get_be16(&q[i + 1]);
	return i + 5;
}

/* Turns the query in buf into the response, returns its length (0 = drop). */
static size_t build_response(uint8_t *buf, size_t len, size_t size, const uint8_t ip[4])
{
	if (len < DNS_HEADER_LEN) {
		return 0;
	}

	uint16_t flags = sys_get_be16(&buf[2]);
	uint16_t questions = sys_get_be16(&buf[4]);
	uint16_t type = 0;
	uint16_t answers = 0;

	if (flags & DNS_FLAG_QR) {
		return 0; /* not a query */
	}

	flags = DNS_FLAG_QR | DNS_FLAG_AA | DNS_FLAG_RA | (flags & (DNS_FLAG_OPCODE | DNS_FLAG_RD));

	size_t qlen = (questions == 1) ? question_len(&buf[DNS_HEADER_LEN],
						      len - DNS_HEADER_LEN, &type)
				       : 0;

	if ((flags & DNS_FLAG_OPCODE) != 0 || qlen == 0) {
		/* Only plain queries with one question are answered. */
		flags |= DNS_RCODE_NOTIMP;
		len = DNS_HEADER_LEN;
		questions = 0;
	} else {
		len = DNS_HEADER_LEN + qlen; /* drop additional records (EDNS) */

		/* Other record types (AAAA, HTTPS, ...) exist but are empty. */
		if (type == DNS_TYPE_A && len + DNS_ANSWER_LEN <= size) {
			uint8_t *a = &buf[len];

			sys_put_be16(0xc000 | DNS_HEADER_LEN, &a[0]); /* name: see question */
			sys_put_be16(DNS_TYPE_A, &a[2]);
			sys_put_be16(DNS_CLASS_IN, &a[4]);
			sys_put_be32(DNS_TTL_S, &a[6]);
			sys_put_be16(4, &a[10]);
			memcpy(&a[12], ip, 4);
			len += DNS_ANSWER_LEN;
			answers = 1;
		}
	}

	sys_put_be16(flags, &buf[2]);
	sys_put_be16(questions, &buf[4]);
	sys_put_be16(answers, &buf[6]);
	sys_put_be16(0, &buf[8]);
	sys_put_be16(0, &buf[10]);
	return len;
}

static void captive_dns_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	static uint8_t buf[512];
	struct sockaddr_in local = {
		.sin_family = AF_INET,
		.sin_port = htons(CONFIG_SESAME_CAPTIVE_DNS_PORT),
		.sin_addr = {.s_addr = htonl(INADDR_ANY)},
	};
	struct in_addr ip;
	int sock;

	if (zsock_inet_pton(AF_INET, CONFIG_SESAME_AP_IP, &ip) != 1) {
		LOG_ERR("Invalid address: " CONFIG_SESAME_AP_IP);
		return;
	}

	sock = zsock_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (sock < 0 || zsock_bind(sock, (struct sockaddr *)&local, sizeof(local)) < 0) {
		LOG_ERR("Socket on port %d: %d", CONFIG_SESAME_CAPTIVE_DNS_PORT, errno);
		return;
	}
	LOG_INF("Captive portal DNS on port %d -> " CONFIG_SESAME_AP_IP,
		CONFIG_SESAME_CAPTIVE_DNS_PORT);

	for (;;) {
		struct sockaddr_in peer;
		socklen_t peer_len = sizeof(peer);
		ssize_t len = zsock_recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&peer,
					     &peer_len);

		if (len < 0) {
			k_msleep(100); /* e.g. interface down */
			continue;
		}

		size_t out = build_response(buf, len, sizeof(buf), (const uint8_t *)&ip.s_addr);

		if (out > 0) {
			zsock_sendto(sock, buf, out, 0, (struct sockaddr *)&peer, peer_len);
		}
	}
}

K_THREAD_DEFINE(captive_dns_tid, 2048, captive_dns_thread, NULL, NULL, NULL, 8, 0, 100);
