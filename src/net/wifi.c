/*
 * Sesame – network: Wi-Fi.
 *
 * Own thread. Opens the robot's own network (access point with DHCP
 * server) and, next to it, joins an existing network: the one from
 * CONFIG_SESAME_WIFI_SSID at startup, or the one requested through
 * wifi_cmd_chan by the web interface. It also runs the scans for the web
 * interface. Addresses and link state go to net_state_chan, scan results
 * to wifi_scan_chan – nobody has to ask this module.
 *
 * Joining a network from the web interface behaves like the original:
 * the attempt starts 300 ms after the request (the HTTP response has to
 * leave first, the access point may change its channel), has 15 seconds,
 * and the result is the "connecting" flag and "last_error" in
 * net_state_chan. With CONFIG_SESAME_PERSIST_WIFI such a network is stored
 * and joined again after a restart; it then takes precedence over
 * CONFIG_SESAME_WIFI_SSID.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "wifi_store.h"

LOG_MODULE_REGISTER(wifi, LOG_LEVEL_INF);

#define JOIN_START_DELAY_MS 300
#define JOIN_RETRY_MS       500
#define JOIN_TIMEOUT_MS     15000
#define SCAN_TIMEOUT_MS     10000
#define LINK_CHECK_MS       5000
#define RSSI_STEP           4 /* report changes of the signal strength from this size on */
#define AP_CHANNEL          1 /* default of the original */

enum event_type {
	EV_COMMAND,        /* .cmd */
	EV_CONNECT_RESULT, /* .value = enum wifi_conn_status */
	EV_DISCONNECTED,
	EV_ADDRESS, /* .ip */
	EV_SCAN_DONE,
};

struct event {
	enum event_type type;
	int value;
	uint8_t ip[4];
	struct wifi_cmd_msg cmd;
};

K_MSGQ_DEFINE(events, sizeof(struct event), 6, 4);

enum join_state {
	JOIN_IDLE,
	JOIN_QUEUED,  /* waiting for the start time */
	JOIN_RUNNING, /* waiting for the result */
};

static struct net_if *ap_iface;
static struct net_if *sta_iface;
static struct net_mgmt_event_callback wifi_cb;
static struct net_mgmt_event_callback ipv4_cb;

/* Only used by the thread. */
static struct net_state_msg net;
static enum join_state join;
static bool join_from_web; /* the web interface waits for the result */
static bool joined;        /* join_ssid is the network we are linked to */
static int64_t scan_deadline_ms;
static int64_t join_next_ms;
static int64_t join_deadline_ms;
static char join_ssid[WIFI_SSID_MAX + 1];
static char join_psk[WIFI_PSK_MAX + 1];

/* Filled by the network stack while a scan runs, published when it is done. */
static K_MUTEX_DEFINE(scan_lock);
static struct wifi_scan_msg scan;

static void post(const struct event *ev)
{
	if (k_msgq_put(&events, ev, K_MSEC(50)) != 0) {
		LOG_WRN("Event %d lost", ev->type);
	}
}

static void publish_net(void)
{
	zbus_chan_pub(&net_state_chan, &net, K_MSEC(100));
}

static void publish_scan(void)
{
	k_mutex_lock(&scan_lock, K_FOREVER);
	zbus_chan_pub(&wifi_scan_chan, &scan, K_MSEC(100));
	k_mutex_unlock(&scan_lock);
}

/* ---- Events of the network stack (not in our thread) ------------------ */

static void add_scan_result(const struct wifi_scan_result *res)
{
	size_t len = MIN(res->ssid_length, WIFI_SSID_MAX);
	int slot;

	if (len == 0) {
		return; /* hidden network */
	}

	k_mutex_lock(&scan_lock, K_FOREVER);

	slot = scan.count;
	if (slot >= WIFI_SCAN_MAX) {
		/* Full: replace the weakest one if this one is stronger. */
		slot = 0;
		for (int i = 1; i < WIFI_SCAN_MAX; i++) {
			if (scan.ap[i].rssi < scan.ap[slot].rssi) {
				slot = i;
			}
		}
		if (res->rssi <= scan.ap[slot].rssi) {
			slot = -1;
		}
	} else {
		scan.count++;
	}

	if (slot >= 0) {
		memcpy(scan.ap[slot].ssid, res->ssid, len);
		scan.ap[slot].ssid[len] = 0;
		scan.ap[slot].rssi = res->rssi;
		scan.ap[slot].secure = res->security != WIFI_SECURITY_TYPE_NONE;
	}

	k_mutex_unlock(&scan_lock);
}

static void on_wifi_event(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			  struct net_if *iface)
{
	struct event ev = {0};

	switch (mgmt_event) {
	case NET_EVENT_WIFI_SCAN_RESULT:
		add_scan_result(cb->info);
		return;
	case NET_EVENT_WIFI_SCAN_DONE:
		ev.type = EV_SCAN_DONE;
		break;
	case NET_EVENT_WIFI_CONNECT_RESULT:
		ev.type = EV_CONNECT_RESULT;
		ev.value = ((const struct wifi_status *)cb->info)->conn_status;
		break;
	case NET_EVENT_WIFI_DISCONNECT_RESULT:
		ev.type = EV_DISCONNECTED;
		break;
	case NET_EVENT_WIFI_AP_ENABLE_RESULT:
		LOG_INF("Access point \"" CONFIG_SESAME_AP_SSID "\" is up");
		return;
	default:
		return;
	}
	post(&ev);
}

static void on_ipv4_event(struct net_mgmt_event_callback *cb, uint64_t mgmt_event,
			  struct net_if *iface)
{
	struct event ev = {.type = EV_ADDRESS};

	if (iface != sta_iface || mgmt_event != NET_EVENT_IPV4_DHCP_BOUND) {
		return;
	}
	memcpy(ev.ip, &iface->config.dhcpv4.requested_ip, sizeof(ev.ip));
	post(&ev);
}

/* wifi_cmd_chan: runs in the thread of the sender, so only hand it over. */
static void on_command(const struct zbus_channel *chan)
{
	struct event ev = {.type = EV_COMMAND};

	ev.cmd = *(const struct wifi_cmd_msg *)zbus_chan_const_msg(chan);
	post(&ev);
}

ZBUS_LISTENER_DEFINE(wifi_cmd_listener, on_command);
ZBUS_CHAN_ADD_OBS(wifi_cmd_chan, wifi_cmd_listener, 3);

/* ---- Access point ---------------------------------------------------- */

static void start_ap(void)
{
	static struct wifi_connect_req_params params = {
		.ssid = (const uint8_t *)CONFIG_SESAME_AP_SSID,
		.ssid_length = sizeof(CONFIG_SESAME_AP_SSID) - 1,
		.psk = (const uint8_t *)CONFIG_SESAME_AP_PSK,
		.psk_length = sizeof(CONFIG_SESAME_AP_PSK) - 1,
		.security = sizeof(CONFIG_SESAME_AP_PSK) > 1 ? WIFI_SECURITY_TYPE_PSK
							     : WIFI_SECURITY_TYPE_NONE,
		.channel = AP_CHANNEL,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
	};
	struct net_in_addr addr;
	struct net_in_addr mask;
	int err;

	if (net_addr_pton(NET_AF_INET, CONFIG_SESAME_AP_IP, &addr) != 0 ||
	    net_addr_pton(NET_AF_INET, "255.255.255.0", &mask) != 0) {
		LOG_ERR("Invalid address: " CONFIG_SESAME_AP_IP);
		return;
	}

	net_if_ipv4_set_gw(ap_iface, &addr);
	if (net_if_ipv4_addr_add(ap_iface, &addr, NET_ADDR_MANUAL, 0) == NULL ||
	    !net_if_ipv4_set_netmask_by_addr(ap_iface, &addr, &mask)) {
		LOG_ERR("Address of the access point not set");
	}
	memcpy(net.ap_ip, &addr, sizeof(net.ap_ip));

	err = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, ap_iface, &params, sizeof(params));
	if (err) {
		LOG_ERR("Access point: %d", err);
	}

	/* Clients get the addresses after ours. */
	addr.s4_addr[3] += 1;
	err = net_dhcpv4_server_start(ap_iface, &addr);
	if (err) {
		LOG_ERR("DHCP server: %d", err);
	}
}

/* ---- Joining a network ----------------------------------------------- */

static void join_request(const char *ssid, const char *psk, bool from_web)
{
	/* The current link, or an attempt that is still running, ends here –
	 * as with WiFi.begin() in the original. From now on addresses and
	 * results of the old network are not ours.
	 */
	if (joined || join != JOIN_IDLE) {
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, sta_iface, NULL, 0);
	}
	joined = false;
	net.sta_connected = false;
	memset(net.sta_ip, 0, sizeof(net.sta_ip));

	memset(join_ssid, 0, sizeof(join_ssid));
	memset(join_psk, 0, sizeof(join_psk));
	strncpy(join_ssid, ssid, sizeof(join_ssid) - 1);
	strncpy(join_psk, psk, sizeof(join_psk) - 1);
	join_from_web = from_web;
	join = JOIN_QUEUED;
	join_next_ms = k_uptime_get() + JOIN_START_DELAY_MS;
	join_deadline_ms = join_next_ms + JOIN_TIMEOUT_MS;

	net.connecting = from_web;
	net.last_error = WIFI_ERR_NONE;
	publish_net();
}

/* A failed attempt at startup is not repeated: like the original, the
 * robot then stays with its own network until the next restart.
 */
static void join_end(enum wifi_error error)
{
	if (error != WIFI_ERR_NONE) {
		LOG_WRN("Joining \"%s\" failed (%d)", join_ssid, error);
		/* Stops the driver from trying again on its own. */
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, sta_iface, NULL, 0);
		net.sta_connected = false;
		memset(net.sta_ip, 0, sizeof(net.sta_ip));
	}
	joined = error == WIFI_ERR_NONE;
	if (join_from_web) {
		net.last_error = error;
		if (joined) {
			wifi_store_save(join_ssid, join_psk);
		}
	}
	net.connecting = false;
	join = JOIN_IDLE;
	memset(join_psk, 0, sizeof(join_psk)); /* no longer needed */
	publish_net();
}

static void join_start(void)
{
	struct wifi_connect_req_params params = {
		.ssid = (const uint8_t *)join_ssid,
		.ssid_length = strlen(join_ssid),
		.psk = (const uint8_t *)join_psk,
		.psk_length = strlen(join_psk),
		.security = join_psk[0] != 0 ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE,
		.channel = WIFI_CHANNEL_ANY,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
		.mfp = WIFI_MFP_OPTIONAL,
		.timeout = JOIN_TIMEOUT_MS / MSEC_PER_SEC,
	};
	int err = net_mgmt(NET_REQUEST_WIFI_CONNECT, sta_iface, &params, sizeof(params));

	if (err == 0) {
		LOG_INF("Joining \"%s\"", join_ssid);
		join = JOIN_RUNNING;
		return;
	}

	if (err != -EALREADY && err != -EBUSY && err != -EAGAIN) {
		/* The driver does not take the request at all, e.g. a
		 * password of the wrong length. Trying again will not help.
		 */
		LOG_WRN("Connect: %d", err);
		join_end(WIFI_ERR_REJECTED);
		return;
	}

	/* Still connected to (or busy with) another network: leave it and
	 * try again. Results that arrive in the meantime are not ours.
	 */
	LOG_DBG("Connect: %d, trying again", err);
	if (err == -EALREADY) {
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, sta_iface, NULL, 0);
	}
	join_next_ms = k_uptime_get() + JOIN_RETRY_MS;
}

static void on_connect_result(int status)
{
	if (join != JOIN_RUNNING) {
		/* Driver reconnecting on its own; the address event follows. */
		return;
	}

	switch (status) {
	case WIFI_STATUS_CONN_SUCCESS:
		break; /* wait for the address */
	case WIFI_STATUS_CONN_AP_NOT_FOUND:
		join_end(WIFI_ERR_NOT_FOUND);
		break;
	case WIFI_STATUS_CONN_TIMEOUT:
		join_end(WIFI_ERR_TIMEOUT);
		break;
	default:
		join_end(WIFI_ERR_REJECTED);
		break;
	}
}

static int read_rssi(void)
{
	struct wifi_iface_status status = {0};

	if (net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, sta_iface, &status, sizeof(status)) != 0) {
		return net.rssi;
	}
	return CLAMP(status.rssi, INT8_MIN, 0);
}

static void on_address(const uint8_t ip[4])
{
	/* Addresses also arrive when a lease is renewed, and late ones from a
	 * network we have left or given up. Only two cases are ours: the
	 * attempt that is running, and the network we are linked to (the
	 * driver reconnected by itself).
	 */
	if (join == JOIN_QUEUED || (join == JOIN_IDLE && !joined)) {
		return;
	}

	LOG_INF("Joined \"%s\": %u.%u.%u.%u", join_ssid, ip[0], ip[1], ip[2], ip[3]);

	net.sta_connected = true;
	memcpy(net.sta_ip, ip, sizeof(net.sta_ip));
	strcpy(net.ssid, join_ssid);
	net.rssi = read_rssi();

	if (join == JOIN_RUNNING) {
		join_end(WIFI_ERR_NONE); /* publishes */
	} else {
		publish_net();
	}
}

static void on_disconnected(void)
{
	if (!net.sta_connected) {
		return;
	}
	LOG_INF("Link to \"%s\" lost", net.ssid);
	net.sta_connected = false;
	memset(net.sta_ip, 0, sizeof(net.sta_ip));
	publish_net();
}

/* ---- Scan ------------------------------------------------------------ */

static void set_scan_state(enum wifi_scan_state state)
{
	k_mutex_lock(&scan_lock, K_FOREVER);
	scan.state = state;
	if (state != WIFI_SCAN_DONE) {
		scan.count = 0;
	}
	k_mutex_unlock(&scan_lock);
	publish_scan();
}

static void start_scan(void)
{
	/* Not while joining: the radio is busy with that. */
	if (scan.state == WIFI_SCAN_RUNNING || join != JOIN_IDLE) {
		return;
	}

	set_scan_state(WIFI_SCAN_RUNNING);
	scan_deadline_ms = k_uptime_get() + SCAN_TIMEOUT_MS;

	int err = net_mgmt(NET_REQUEST_WIFI_SCAN, sta_iface, NULL, 0);

	if (err) {
		LOG_WRN("Scan: %d", err);
		set_scan_state(WIFI_SCAN_IDLE);
	}
}

/* ---- Thread ---------------------------------------------------------- */

static void on_event(const struct event *ev)
{
	switch (ev->type) {
	case EV_COMMAND:
		if (ev->cmd.type == WIFI_CMD_SCAN) {
			start_scan();
		} else if (ev->cmd.type == WIFI_CMD_SCAN_RELEASE) {
			if (scan.state == WIFI_SCAN_DONE) {
				set_scan_state(WIFI_SCAN_IDLE);
			}
		} else if (ev->cmd.type == WIFI_CMD_FORGET) {
			wifi_store_forget();
		} else if (ev->cmd.type == WIFI_CMD_CONNECT &&
			   (join == JOIN_IDLE || !join_from_web)) {
			/* Also replaces the attempt from startup, which the
			 * web interface does not know about.
			 */
			join_request(ev->cmd.ssid, ev->cmd.psk, true);
		}
		break;
	case EV_CONNECT_RESULT:
		on_connect_result(ev->value);
		break;
	case EV_DISCONNECTED:
		on_disconnected();
		break;
	case EV_ADDRESS:
		on_address(ev->ip);
		break;
	case EV_SCAN_DONE:
		if (scan.state == WIFI_SCAN_RUNNING) {
			set_scan_state(WIFI_SCAN_DONE);
		}
		break;
	}
}

static void on_time(int64_t now)
{
	static int64_t next_check_ms;

	/* The end of a scan may get lost (full queue, driver): do not wait
	 * for it forever, later scans would all be refused.
	 */
	if (scan.state == WIFI_SCAN_RUNNING && now >= scan_deadline_ms) {
		LOG_WRN("Scan did not finish");
		set_scan_state(WIFI_SCAN_DONE);
	}

	if (join == JOIN_QUEUED && now >= join_next_ms) {
		if (scan.state == WIFI_SCAN_RUNNING) {
			/* Connecting would abort the scan in the driver. */
			join_next_ms = now + JOIN_RETRY_MS;
		} else {
			join_start();
		}
	}
	if (join != JOIN_IDLE && now >= join_deadline_ms) {
		join_end(WIFI_ERR_TIMEOUT);
	}

	/* Keep an eye on the signal strength of the joined network. */
	if (now >= next_check_ms) {
		next_check_ms = now + LINK_CHECK_MS;
		if (net.sta_connected && join == JOIN_IDLE) {
			int rssi = read_rssi();

			if (abs(rssi - net.rssi) >= RSSI_STEP) {
				net.rssi = rssi;
				publish_net();
			}
		}
	}
}

static k_timeout_t next_timeout(int64_t now)
{
	int64_t wait = LINK_CHECK_MS;

	if (join == JOIN_QUEUED) {
		wait = MIN(wait, join_next_ms - now);
	}
	if (join != JOIN_IDLE) {
		wait = MIN(wait, join_deadline_ms - now);
	}
	if (scan.state == WIFI_SCAN_RUNNING) {
		wait = MIN(wait, scan_deadline_ms - now);
	}
	return K_MSEC(MAX(wait, 0));
}

static void wifi_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	struct event ev;

	ap_iface = net_if_get_wifi_sap();
	sta_iface = net_if_get_wifi_sta();
	if (ap_iface == NULL || sta_iface == NULL) {
		LOG_ERR("No Wi-Fi interface");
		return;
	}

	net_mgmt_init_event_callback(&wifi_cb, on_wifi_event,
				     NET_EVENT_WIFI_SCAN_RESULT | NET_EVENT_WIFI_SCAN_DONE |
					     NET_EVENT_WIFI_CONNECT_RESULT |
					     NET_EVENT_WIFI_DISCONNECT_RESULT |
					     NET_EVENT_WIFI_AP_ENABLE_RESULT);
	net_mgmt_add_event_callback(&wifi_cb);
	net_mgmt_init_event_callback(&ipv4_cb, on_ipv4_event, NET_EVENT_IPV4_DHCP_BOUND);
	net_mgmt_add_event_callback(&ipv4_cb);

	net.mdns = IS_ENABLED(CONFIG_MDNS_RESPONDER);
	start_ap();
	publish_net();

	/* The network chosen on the web page, else the one built in. */
	static char ssid[WIFI_SSID_MAX + 1];
	static char psk[WIFI_PSK_MAX + 1];

	if (wifi_store_load(ssid, psk)) {
		join_request(ssid, psk, false);
		memset(psk, 0, sizeof(psk));
	} else if (sizeof(CONFIG_SESAME_WIFI_SSID) > 1) {
		join_request(CONFIG_SESAME_WIFI_SSID, CONFIG_SESAME_WIFI_PSK, false);
	}

	for (;;) {
		if (k_msgq_get(&events, &ev, next_timeout(k_uptime_get())) == 0) {
			on_event(&ev);
			memset(&ev, 0, sizeof(ev)); /* may hold a password */
		}
		on_time(k_uptime_get());
	}
}

K_THREAD_DEFINE(wifi_tid, 4096, wifi_thread, NULL, NULL, NULL, 8, 0, 500);
