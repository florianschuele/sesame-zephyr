/*
 * Sesame – when the network information scrolls over the face.
 *
 * As in the original: 30 seconds after startup if nothing was sent to the
 * robot, until the first input arrives, and again right after a network
 * was joined through the web page.
 *
 * This suite has to run first (hence the name): it is about the time
 * before the first input. Everything is one test because each step
 * builds on the one before.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "helpers.h"

ZTEST_SUITE(s1_info, NULL, NULL, NULL, NULL, NULL);

static struct net_state_msg net = {.ap_ip = {192, 168, 4, 1}, .mdns = true};

static void publish_net(void)
{
	zassert_ok(zbus_chan_pub(&net_state_chan, &net, K_MSEC(100)));
	k_sleep(SETTLE);
}

static const char *info_text(void)
{
	static struct info_text_msg info;

	zassert_ok(zbus_chan_read(&info_text_chan, &info, K_MSEC(100)));
	return info.text;
}

ZTEST(s1_info, test_network_info)
{
	zassert_true(k_uptime_get() < 5000, "this suite has to run first");
	k_sleep(SETTLE); /* the modules start */
	zassert_equal(face_now(), FACE_REST, "rest face at startup");
	zassert_false(overlay_now());

	/* The access point comes up. */
	publish_net();
	zassert_false(overlay_now(), "not before 30 s have passed");
	zassert_str_equal(info_text(),
			  "Connect to WiFi: Sesame-Controller  |  Pass: 12345678  |  "
			  "IP: 192.168.4.1  |  Captive Portal will auto-open!  |  ");

	k_sleep(K_TIMEOUT_ABS_MS(29500));
	zassert_false(overlay_now(), "not before 30 s have passed");

	k_sleep(K_TIMEOUT_ABS_MS(30500));
	zassert_true(overlay_now(), "30 s without input");

	/* Changing a setting is not an input in the original. */
	zassert_ok(send_setting(SETTING_FRAME_DELAY, 0, 100));
	k_sleep(SETTLE);
	zassert_true(overlay_now(), "settings do not hide the info");

	/* The first input hides it for good. */
	zassert_ok(send_face(FACE_HAPPY));
	k_sleep(SETTLE);
	zassert_false(overlay_now(), "hidden by the first input");
	zassert_equal(face_now(), FACE_HAPPY);

	k_sleep(K_SECONDS(120));
	zassert_false(overlay_now(), "does not come back by itself");

	/* A network is joined through the web page: show the new address. */
	net.connecting = true;
	publish_net();
	zassert_false(overlay_now(), "not while joining");

	net.connecting = false;
	net.sta_connected = true;
	net.rssi = -48;
	memcpy(net.sta_ip, (uint8_t[]){192, 168, 1, 50}, 4);
	strcpy(net.ssid, "HomeNet");
	publish_net();
	zassert_true(overlay_now(), "shown right after joining");
	zassert_str_equal(info_text(),
			  "AP: Sesame-Controller (192.168.4.1)  |  "
			  "Network: HomeNet (192.168.1.50) or sesame-robot.local  |  ");

	/* The signal strength changes now and then: no reason to hide it. */
	net.rssi = -60;
	publish_net();
	zassert_true(overlay_now());

	zassert_ok(send_motion(MOTION_REST));
	k_sleep(SETTLE);
	zassert_false(overlay_now(), "hidden by the next input");

	/* The link is lost and comes back by itself: nobody asked for that. */
	net.sta_connected = false;
	memset(net.sta_ip, 0, sizeof(net.sta_ip));
	publish_net();
	zassert_str_equal(info_text(),
			  "Connect to WiFi: Sesame-Controller  |  Pass: 12345678  |  "
			  "IP: 192.168.4.1  |  Captive Portal will auto-open!  |  ");
	net.sta_connected = true;
	memcpy(net.sta_ip, (uint8_t[]){192, 168, 1, 50}, 4);
	publish_net();
	zassert_false(overlay_now(), "a reconnect does not show the info");

	/* A failed attempt does not show it either. */
	net.connecting = true;
	net.sta_connected = false;
	publish_net();
	net.connecting = false;
	net.last_error = WIFI_ERR_REJECTED;
	publish_net();
	zassert_false(overlay_now(), "a failed attempt does not show the info");

	settle_robot();
}
