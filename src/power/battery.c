/*
 * Sesame – battery monitor.
 *
 * Own thread. Measures the battery voltage through the voltage divider of
 * the devicetree (compatible "voltage-divider") and reports voltage and
 * level on battery_chan. What follows from a low battery is decided by the
 * system, not here.
 *
 * Under load the voltage is lower than at rest and it drops with every
 * step, so the measurements are smoothed before they are judged.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>
#include "battery_level.h"

LOG_MODULE_REGISTER(battery, LOG_LEVEL_INF);

#define VBAT_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(voltage_divider)

#define FULL_OHMS   DT_PROP(VBAT_NODE, full_ohms)
#define OUTPUT_OHMS DT_PROP(VBAT_NODE, output_ohms)

BUILD_ASSERT(FULL_OHMS >= OUTPUT_OHMS && OUTPUT_OHMS > 0,
	     "voltage-divider: full-ohms and output-ohms are needed");

#define PERIOD_MS 200
/* Readings averaged per measurement, against the noise of the converter. */
#define READINGS 4
/* Share of a new measurement in the smoothed value: 1/8, so a change has
 * arrived after about two seconds.
 */
#define FILTER 8
/* Measurements before the first report. */
#define WARMUP 5
/* The voltage is reported again when it has changed by this much. */
#define REPORT_STEP_MV 50
/* 3 seconds below the limit before the servos are switched off. */
#define CRITICAL_SAMPLES (3000 / PERIOD_MS)

static const struct adc_dt_spec adc = ADC_DT_SPEC_GET(VBAT_NODE);

static const struct battery_limits limits = {
	.absent_mv = CONFIG_SESAME_BATTERY_ABSENT_MV,
	.critical_mv = CONFIG_SESAME_BATTERY_CRITICAL_MV,
	.low_mv = CONFIG_SESAME_BATTERY_LOW_MV,
	.hysteresis_mv = 200,
	.critical_samples = CRITICAL_SAMPLES,
};

/* Battery voltage in millivolts. */
static int measure(int32_t *millivolts)
{
	uint16_t raw;
	struct adc_sequence seq = {.buffer = &raw, .buffer_size = sizeof(raw)};
	int32_t sum = 0;
	int err = adc_sequence_init_dt(&adc, &seq);

	for (int i = 0; err == 0 && i < READINGS; i++) {
		int32_t mv;

		err = adc_read_dt(&adc, &seq);
		if (err == 0) {
			mv = raw;
			err = adc_raw_to_millivolts_dt(&adc, &mv);
			sum += mv;
		}
	}
	if (err) {
		return err;
	}

	int64_t pin_mv = sum / READINGS;

	*millivolts = (int32_t)(pin_mv * FULL_OHMS / OUTPUT_OHMS *
				CONFIG_SESAME_BATTERY_CAL_PERMILLE / 1000);
	return 0;
}

static void publish(int32_t millivolts, enum battery_level level)
{
	struct battery_msg msg = {.millivolts = CLAMP(millivolts, 0, UINT16_MAX), .level = level};

	zbus_chan_pub(&battery_chan, &msg, K_MSEC(100));
}

static void battery_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	struct battery_state state = {.level = BATTERY_UNKNOWN};
	enum battery_level reported = BATTERY_UNKNOWN;
	int32_t reported_mv = 0;
	int32_t smooth = 0;
	int count = 0;
	bool failed = false;

	if (!adc_is_ready_dt(&adc) || adc_channel_setup_dt(&adc) != 0) {
		LOG_ERR("Converter for the battery voltage not available");
		return;
	}

	for (;; k_msleep(PERIOD_MS)) {
		int32_t mv;
		int err = measure(&mv);

		if (err) {
			if (!failed) {
				LOG_WRN("Battery voltage not measured (%d)", err);
			}
			failed = true;
			continue;
		}
		failed = false;

		/* No battery (any more): there is nothing to smooth, and the
		 * way down must not look like an empty battery.
		 */
		if (count == 0 || mv < limits.absent_mv) {
			smooth = mv;
		} else {
			smooth += (mv - smooth) / FILTER;
		}
		if (count < WARMUP) {
			count++;
			continue;
		}

		enum battery_level level = battery_level_update(&state, smooth, &limits);

		if (level != reported) {
			LOG_INF("Battery: %d mV, %s", smooth, battery_level_name(level));
		}
		if (level != reported || abs(smooth - reported_mv) >= REPORT_STEP_MV) {
			publish(smooth, level);
			reported = level;
			reported_mv = smooth;
		}
	}
}

K_THREAD_DEFINE(battery_tid, 1536, battery_thread, NULL, NULL, NULL, 9, 0, 0);
