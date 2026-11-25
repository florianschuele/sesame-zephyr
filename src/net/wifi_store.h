/*
 * Sesame – the network to join after a restart (only within network).
 *
 * Kept in the settings storage of Zephyr. Without
 * CONFIG_SESAME_PERSIST_WIFI nothing is stored and nothing is found.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_WIFI_STORE_H_
#define SESAME_WIFI_STORE_H_

#include <stdbool.h>
#include <zephyr/sys/util.h>
#include <sesame/protocol.h>

#ifdef CONFIG_SESAME_PERSIST_WIFI

/* True if a network is stored; ssid and psk are then filled and terminated. */
bool wifi_store_load(char ssid[WIFI_SSID_MAX + 1], char psk[WIFI_PSK_MAX + 1]);

/* The password is stored as it is, not encrypted. */
void wifi_store_save(const char *ssid, const char *psk);

void wifi_store_forget(void);

#else

static inline bool wifi_store_load(char ssid[WIFI_SSID_MAX + 1], char psk[WIFI_PSK_MAX + 1])
{
	ARG_UNUSED(ssid);
	ARG_UNUSED(psk);
	return false;
}

static inline void wifi_store_save(const char *ssid, const char *psk)
{
	ARG_UNUSED(ssid);
	ARG_UNUSED(psk);
}

static inline void wifi_store_forget(void)
{
}

#endif /* CONFIG_SESAME_PERSIST_WIFI */

#endif /* SESAME_WIFI_STORE_H_ */
