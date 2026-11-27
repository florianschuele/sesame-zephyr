/*
 * Sesame – servo driver.
 *
 * If the devicetree has a "servos" node (compatible "sesame,servos"),
 * real PWM pulses are generated. Without the node (e.g. on native_sim)
 * the commands are only logged. This way all the logic also runs on the PC.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "servo.h"

LOG_MODULE_REGISTER(servo, LOG_LEVEL_INF);

static int8_t trim[SERVO_COUNT];
static bool ready;

#if DT_HAS_COMPAT_STATUS_OKAY(sesame_servos)

#include <zephyr/drivers/pwm.h>

#define SERVOS_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(sesame_servos)

#define SERVO_PWM(node_id, prop, idx) PWM_DT_SPEC_GET_BY_IDX(node_id, idx)

static const struct pwm_dt_spec pwms[] = {
	DT_FOREACH_PROP_ELEM_SEP(SERVOS_NODE, pwms, SERVO_PWM, (,))
};

BUILD_ASSERT(ARRAY_SIZE(pwms) == SERVO_COUNT, "Devicetree must define exactly 8 servos");

static const uint32_t min_pulse = DT_PROP(SERVOS_NODE, min_pulse);
static const uint32_t max_pulse = DT_PROP(SERVOS_NODE, max_pulse);

int servo_init(void)
{
	for (int i = 0; i < SERVO_COUNT; i++) {
		if (!pwm_is_ready_dt(&pwms[i])) {
			LOG_ERR("PWM for servo %d not ready", i);
			return -ENODEV;
		}
	}
	/* Deliberately no start position: servos stay unpowered until the first command. */
	ready = true;
	LOG_INF("%d servos ready (%u..%u ns)", SERVO_COUNT, min_pulse, max_pulse);
	return 0;
}

void servo_set(enum servo_id id, int angle)
{
	if (!ready || (unsigned int)id >= SERVO_COUNT) {
		return;
	}

	angle = CLAMP(angle + trim[id], 0, 180);
	uint32_t pulse = min_pulse + (uint32_t)((uint64_t)(max_pulse - min_pulse) * angle / 180);

	int err = pwm_set_pulse_dt(&pwms[id], pulse);

	if (err) {
		LOG_WRN("Servo %d: pwm_set failed (%d)", id, err);
	}
}

void servo_off(void)
{
	if (!ready) {
		return;
	}
	for (int i = 0; i < SERVO_COUNT; i++) {
		int err = pwm_set_pulse_dt(&pwms[i], 0);

		if (err) {
			LOG_WRN("Servo %d: pwm_set failed (%d)", i, err);
		}
	}
	LOG_INF("Servos off");
}

#else /* no "servos" node: simulation */

int servo_init(void)
{
	LOG_WRN("No devicetree node \"sesame,servos\" – servos are only simulated");
	ready = true;
	return 0;
}

void servo_set(enum servo_id id, int angle)
{
	if (ready && (unsigned int)id < SERVO_COUNT) {
		LOG_DBG("Servo %d -> %d°", id, CLAMP(angle + trim[id], 0, 180));
	}
}

void servo_off(void)
{
	LOG_DBG("Servos off");
}

#endif

void servo_set_subtrim(const int8_t subtrim[SERVO_COUNT])
{
	memcpy(trim, subtrim, sizeof(trim));
}
