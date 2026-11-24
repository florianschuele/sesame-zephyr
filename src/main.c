/*
 * Sesame – entry point.
 *
 * Intentionally empty: each module starts its own thread via
 * K_THREAD_DEFINE and talks to the others only via zbus.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

int main(void)
{
	return 0;
}
