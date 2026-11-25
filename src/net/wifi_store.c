/*
 * Sesame – the network to join after a restart.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include "wifi_store.h"

LOG_MODULE_REGISTER(wifi_store, LOG_LEVEL_INF);

#define KEY      "sesame/wifi"
#define KEY_SSID KEY "/ssid"
#define KEY_PSK  KEY "/psk"

struct stored {
	char ssid[WIFI_SSID_MAX + 1];
	char psk[WIFI_PSK_MAX + 1];
	bool has_ssid;
};

/* Called for every entry below "sesame/wifi"; key is "ssid" or "psk". */
static int on_entry(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
		    void *param)
{
	struct stored *out = param;
	char *dst;
	size_t max;

	if (strcmp(key, "ssid") == 0) {
		dst = out->ssid;
		max = WIFI_SSID_MAX;
	} else if (strcmp(key, "psk") == 0) {
		dst = out->psk;
		max = WIFI_PSK_MAX;
	} else {
		return 0;
	}

	/* Stored without the terminator; anything longer is not ours. */
	if (len > max || read_cb(cb_arg, dst, len) != (ssize_t)len) {
		return 0;
	}
	dst[len] = 0;
	if (dst == out->ssid) {
		out->has_ssid = len > 0;
	}
	return 0;
}

bool wifi_store_load(char ssid[WIFI_SSID_MAX + 1], char psk[WIFI_PSK_MAX + 1])
{
	static struct stored found; /* too large for small stacks */
	bool ok;

	memset(&found, 0, sizeof(found));
	if (settings_subsys_init() != 0 ||
	    settings_load_subtree_direct(KEY, on_entry, &found) != 0) {
		LOG_WRN("Settings storage not available");
		return false;
	}

	ok = found.has_ssid;
	if (ok) {
		strcpy(ssid, found.ssid);
		strcpy(psk, found.psk);
	}
	memset(&found, 0, sizeof(found));
	return ok;
}

void wifi_store_save(const char *ssid, const char *psk)
{
	int err = settings_subsys_init();

	if (err == 0) {
		err = settings_save_one(KEY_SSID, ssid, strlen(ssid));
	}
	if (err == 0) {
		err = settings_save_one(KEY_PSK, psk, strlen(psk));
	}
	if (err) {
		LOG_WRN("Network not stored (%d)", err);
	} else {
		LOG_INF("\"%s\" will be joined again after a restart", ssid);
	}
}

void wifi_store_forget(void)
{
	if (settings_subsys_init() == 0) {
		(void)settings_delete(KEY_SSID);
		(void)settings_delete(KEY_PSK);
		LOG_INF("Stored network forgotten");
	}
}
