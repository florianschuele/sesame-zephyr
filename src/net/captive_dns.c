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

#include "dns_reply.h"

LOG_MODULE_REGISTER(captive_dns, LOG_LEVEL_INF);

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

		size_t out = captive_dns_reply(buf, len, sizeof(buf), (const uint8_t *)&ip.s_addr);

		if (out > 0) {
			zsock_sendto(sock, buf, out, 0, (struct sockaddr *)&peer, peer_len);
		}
	}
}

K_THREAD_DEFINE(captive_dns_tid, 2048, captive_dns_thread, NULL, NULL, NULL, 8, 0, 100);
