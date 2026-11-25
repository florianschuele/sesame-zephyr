/*
 * Sesame – DNS responses of the captive portal (only within network).
 *
 * Pure function without sockets, so it can be tested on its own (tests/unit).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SESAME_DNS_REPLY_H_
#define SESAME_DNS_REPLY_H_

#include <stddef.h>
#include <stdint.h>

/* Turns the DNS query in buf (len bytes, buffer of size bytes) into the
 * response and returns its length; 0 means: send nothing.
 *
 * Every A query is answered with ip. Other record types get an empty
 * answer, anything but a plain query with one question "not implemented".
 */
size_t captive_dns_reply(uint8_t *buf, size_t len, size_t size, const uint8_t ip[4]);

#endif /* SESAME_DNS_REPLY_H_ */
