/*
 * Sesame – network: simulated Wi-Fi for the PC (native_sim).
 *
 * Stands in for wifi.c where there is no radio. It answers the same
 * requests on wifi_cmd_chan and reports on net_state_chan and
 * wifi_scan_chan, so the web page, the HTTP interface and the network
 * information on the display can be tried without a robot.
 *
 * The simulated surroundings:
 *
 *   SSID            Password      Joining
 *   HomeNet         homepass123   works, address 192.168.1.50
 *   Cafe Open       (none)        works
 *   Far "Away"      faraway123    works (the name needs escaping in JSON)
 *   SlowNet         any           never answers -> times out after 15 s
 *   anything else                 network not found
 *
 * A wrong password is rejected. Timing follows the original: a scan takes
 * a second, joining starts 300 ms after the request. As with the real
 * Wi-Fi, a network joined through the web page is stored and joined again
 * after a restart (the storage is the file flash.bin, see --flash).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "wifi_store.h"

LOG_MODULE_REGISTER(wifi_sim, LOG_LEVEL_INF);

#define SCAN_MS         1000
#define JOIN_MS         (300 + 1500)
#define JOIN_TIMEOUT_MS (300 + 15000)

static const struct {
	const char *ssid;
	const char *psk; /* NULL = any */
	int8_t rssi;
	bool answers;
} networks[] = {
	{"HomeNet", "homepass123", -48, true},
	{"Cafe Open", "", -67, true},
	{"Far \"Away\"", "faraway123", -85, true},
	{"SlowNet", NULL, -70, false},
};

static const uint8_t sta_ip[4] = {192, 168, 1, 50};

static K_MUTEX_DEFINE(lock);
static struct net_state_msg net;
static struct wifi_scan_msg scan;
static struct wifi_cmd_msg join; /* the request being worked on */
static bool join_from_web;

static void publish_net(void)
{
	zbus_chan_pub(&net_state_chan, &net, K_MSEC(100));
}

static void scan_done(struct k_work *work)
{
	ARG_UNUSED(work);

	k_mutex_lock(&lock, K_FOREVER);
	scan.state = WIFI_SCAN_DONE;
	scan.count = ARRAY_SIZE(networks);
	for (size_t i = 0; i < ARRAY_SIZE(networks); i++) {
		strcpy(scan.ap[i].ssid, networks[i].ssid);
		scan.ap[i].rssi = networks[i].rssi;
		scan.ap[i].secure = networks[i].psk == NULL || networks[i].psk[0] != 0;
	}
	zbus_chan_pub(&wifi_scan_chan, &scan, K_MSEC(100));
	k_mutex_unlock(&lock);
}

static void join_done(struct k_work *work)
{
	ARG_UNUSED(work);

	enum wifi_error error = WIFI_ERR_NOT_FOUND;
	int8_t rssi = 0;

	k_mutex_lock(&lock, K_FOREVER);

	for (size_t i = 0; i < ARRAY_SIZE(networks); i++) {
		if (strcmp(join.ssid, networks[i].ssid) != 0) {
			continue;
		}
		if (!networks[i].answers) {
			error = WIFI_ERR_TIMEOUT;
		} else if (strcmp(join.psk, networks[i].psk) != 0) {
			error = WIFI_ERR_REJECTED;
		} else {
			error = WIFI_ERR_NONE;
			rssi = networks[i].rssi;
		}
		break;
	}

	net.connecting = false;
	if (join_from_web) {
		net.last_error = error;
	}
	net.sta_connected = error == WIFI_ERR_NONE;
	if (net.sta_connected) {
		memcpy(net.sta_ip, sta_ip, sizeof(net.sta_ip));
		strcpy(net.ssid, join.ssid);
		net.rssi = rssi;
		LOG_INF("Joined \"%s\"", join.ssid);
		if (join_from_web) {
			wifi_store_save(join.ssid, join.psk);
		}
	} else {
		memset(net.sta_ip, 0, sizeof(net.sta_ip));
		LOG_WRN("Joining \"%s\" failed (%d)", join.ssid, error);
	}
	memset(join.psk, 0, sizeof(join.psk));
	publish_net();

	k_mutex_unlock(&lock);
}

static K_WORK_DELAYABLE_DEFINE(scan_work, scan_done);
static K_WORK_DELAYABLE_DEFINE(join_work, join_done);

/* The work items publish, which is not allowed from within a listener. */
static void handle_command(struct k_work *work);
static K_WORK_DEFINE(command_work, handle_command);
K_MSGQ_DEFINE(commands, sizeof(struct wifi_cmd_msg), 4, 4);

static void handle_command(struct k_work *work)
{
	struct wifi_cmd_msg cmd;

	ARG_UNUSED(work);

	while (k_msgq_get(&commands, &cmd, K_NO_WAIT) == 0) {
		k_mutex_lock(&lock, K_FOREVER);

		switch (cmd.type) {
		case WIFI_CMD_SCAN:
			if (scan.state != WIFI_SCAN_RUNNING && !net.connecting) {
				scan.state = WIFI_SCAN_RUNNING;
				scan.count = 0;
				zbus_chan_pub(&wifi_scan_chan, &scan, K_MSEC(100));
				k_work_schedule(&scan_work, K_MSEC(SCAN_MS));
			}
			break;
		case WIFI_CMD_SCAN_RELEASE:
			if (scan.state == WIFI_SCAN_DONE) {
				scan.state = WIFI_SCAN_IDLE;
				scan.count = 0;
				zbus_chan_pub(&wifi_scan_chan, &scan, K_MSEC(100));
			}
			break;
		case WIFI_CMD_CONNECT:
			if (!net.connecting) {
				bool slow = strcmp(cmd.ssid, "SlowNet") == 0;

				join = cmd;
				join_from_web = true;
				/* Joining another network ends the current link. */
				net.sta_connected = false;
				memset(net.sta_ip, 0, sizeof(net.sta_ip));
				net.connecting = true;
				net.last_error = WIFI_ERR_NONE;
				publish_net();
				k_work_schedule(&join_work,
						K_MSEC(slow ? JOIN_TIMEOUT_MS : JOIN_MS));
			}
			break;
		case WIFI_CMD_FORGET:
			wifi_store_forget();
			break;
		default:
			break;
		}

		k_mutex_unlock(&lock);
	}
}

static void on_command(const struct zbus_channel *chan)
{
	if (k_msgq_put(&commands, zbus_chan_const_msg(chan), K_NO_WAIT) == 0) {
		k_work_submit(&command_work);
	}
}

ZBUS_LISTENER_DEFINE(wifi_sim_listener, on_command);
ZBUS_CHAN_ADD_OBS(wifi_cmd_chan, wifi_sim_listener, 3);

static void announce(struct k_work *work)
{
	struct net_in_addr addr;

	ARG_UNUSED(work);

	k_mutex_lock(&lock, K_FOREVER);
	if (net_addr_pton(NET_AF_INET, CONFIG_SESAME_AP_IP, &addr) == 0) {
		memcpy(net.ap_ip, &addr, sizeof(net.ap_ip));
	}
	net.mdns = true;
	publish_net();

	/* The stored network is joined without the web interface knowing. */
	if (wifi_store_load(join.ssid, join.psk)) {
		join.type = WIFI_CMD_CONNECT;
		join_from_web = false;
		k_work_schedule(&join_work, K_MSEC(JOIN_MS));
	}
	k_mutex_unlock(&lock);
	LOG_INF("Simulated Wi-Fi: access point \"" CONFIG_SESAME_AP_SSID "\"");
}

static K_WORK_DELAYABLE_DEFINE(announce_work, announce);

static int wifi_sim_init(void)
{
	/* Like the real access point: there shortly after startup. */
	k_work_schedule(&announce_work, K_MSEC(500));
	return 0;
}

SYS_INIT(wifi_sim_init, APPLICATION, 91);
