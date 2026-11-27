/*
 * Sesame – communication: shell.
 *
 * First input source. Translates shell commands into input_msg and
 * publishes them on input_chan. Nothing more: no logic, no access
 * to other modules. A future web server works the same way.
 *
 *   sesame do <action>          e.g. sesame do forward / wave / dance
 *   sesame stop
 *   sesame face <face>
 *   sesame servo <0-7|all> <degrees>
 *   sesame set frame_delay <ms>
 *   sesame set motor_delay <ms>
 *   sesame set subtrim <0-7> <degrees>
 *   sesame set walk_cycles <n>
 *   sesame set face_fps <fps>
 *   sesame wifi forget          do not join the stored network after a restart
 *   sesame status
 *
 * With CONFIG_SESAME_SHELL_LEGACY the commands of the Arduino serial CLI
 * are available as well, see the end of this file.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>
#include <zephyr/shell/shell.h>
#include <zephyr/zbus/zbus.h>

#include <sesame/channels.h>

static int publish(const struct shell *sh, struct input_msg *in)
{
	in->source = INPUT_SRC_SHELL;

	int err = zbus_chan_pub(&input_chan, in, K_MSEC(100));

	if (err == -ENOMSG) {
		shell_error(sh, "Invalid input");
	} else if (err) {
		shell_error(sh, "Send failed (%d)", err);
	}
	return err;
}

static int parse_int(const struct shell *sh, const char *s, long *out)
{
	char *end;

	*out = strtol(s, &end, 10);
	if (*s == '\0' || *end != '\0') {
		shell_error(sh, "Not a number: %s", s);
		return -EINVAL;
	}
	return 0;
}

static int cmd_do(const struct shell *sh, size_t argc, char **argv)
{
	int action = motion_action_from_name(argv[1]);

	if (action < 0) {
		shell_error(sh, "Unknown action: %s", argv[1]);
		return -EINVAL;
	}

	struct input_msg in = {.type = INPUT_MOTION, .action = action};

	return publish(sh, &in);
}

static int cmd_stop(const struct shell *sh, size_t argc, char **argv)
{
	struct input_msg in = {.type = INPUT_MOTION, .action = MOTION_STOP};

	return publish(sh, &in);
}

static int cmd_face(const struct shell *sh, size_t argc, char **argv)
{
	int face = face_from_name(argv[1]);

	if (face < 0) {
		shell_error(sh, "Unknown face: %s", argv[1]);
		return -EINVAL;
	}

	struct input_msg in = {.type = INPUT_FACE, .face = face};

	return publish(sh, &in);
}

static int cmd_servo(const struct shell *sh, size_t argc, char **argv)
{
	long id;
	long angle;

	if (strcmp(argv[1], "all") == 0) {
		id = SERVO_ALL;
	} else if (parse_int(sh, argv[1], &id) != 0) {
		return -EINVAL;
	}
	if (parse_int(sh, argv[2], &angle) != 0) {
		return -EINVAL;
	}

	struct input_msg in = {.type = INPUT_SERVO, .servo = {.id = id, .angle = angle}};

	return publish(sh, &in);
}

static int cmd_set(const struct shell *sh, size_t argc, char **argv)
{
	struct input_msg in = {.type = INPUT_SETTING};
	long value;

	if (strcmp(argv[1], "frame_delay") == 0 && argc == 3) {
		in.setting.id = SETTING_FRAME_DELAY;
	} else if (strcmp(argv[1], "motor_delay") == 0 && argc == 3) {
		in.setting.id = SETTING_MOTOR_DELAY;
	} else if (strcmp(argv[1], "walk_cycles") == 0 && argc == 3) {
		in.setting.id = SETTING_WALK_CYCLES;
	} else if (strcmp(argv[1], "face_fps") == 0 && argc == 3) {
		in.setting.id = SETTING_FACE_FPS;
	} else if (strcmp(argv[1], "subtrim") == 0 && argc == 4) {
		long index;

		if (parse_int(sh, argv[2], &index) != 0) {
			return -EINVAL;
		}
		in.setting.id = SETTING_SUBTRIM;
		in.setting.index = index;
	} else {
		shell_error(sh, "Usage: set frame_delay <ms> | motor_delay <ms> | "
				"subtrim <0-7> <degrees> | walk_cycles <n> | face_fps <fps>");
		return -EINVAL;
	}

	if (parse_int(sh, argv[argc - 1], &value) != 0) {
		return -EINVAL;
	}
	in.setting.value = value;

	return publish(sh, &in);
}

static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
	struct motion_state_msg state;
	struct face_state_msg face;
	struct net_state_msg net;
	struct settings_msg s;
	struct battery_msg battery;

	/* Read the state directly from the channels – no module has to be asked. */
	zbus_chan_read(&motion_state_chan, &state, K_MSEC(100));
	zbus_chan_read(&face_state_chan, &face, K_MSEC(100));
	zbus_chan_read(&net_state_chan, &net, K_MSEC(100));
	zbus_chan_read(&settings_chan, &s, K_MSEC(100));
	zbus_chan_read(&battery_chan, &battery, K_MSEC(100));

	shell_print(sh, "motion:      %s", motion_action_name(state.action));
	shell_print(sh, "face:        %s", face_name(face.face));
	shell_print(sh, "ap:          %u.%u.%u.%u", net.ap_ip[0], net.ap_ip[1], net.ap_ip[2],
		    net.ap_ip[3]);
	if (net.sta_connected) {
		shell_print(sh, "network:     %s %u.%u.%u.%u (%d dBm)", net.ssid, net.sta_ip[0],
			    net.sta_ip[1], net.sta_ip[2], net.sta_ip[3], net.rssi);
	} else {
		shell_print(sh, "network:     %s", net.connecting ? "connecting" : "-");
	}
	if (battery.millivolts != 0) {
		shell_print(sh, "battery:     %u.%02u V (%s)", battery.millivolts / 1000,
			    battery.millivolts % 1000 / 10, battery_level_name(battery.level));
	} else {
		shell_print(sh, "battery:     -");
	}
	shell_print(sh, "frame_delay: %u ms", s.frame_delay_ms);
	shell_print(sh, "motor_delay: %u ms", s.motor_delay_ms);
	shell_print(sh, "walk_cycles: %u", s.walk_cycles);
	shell_print(sh, "face_fps:    %u", s.face_fps);
	shell_print(sh, "subtrim:     %d %d %d %d %d %d %d %d", s.subtrim[0], s.subtrim[1],
		    s.subtrim[2], s.subtrim[3], s.subtrim[4], s.subtrim[5], s.subtrim[6],
		    s.subtrim[7]);
	return 0;
}

static int cmd_wifi_forget(const struct shell *sh, size_t argc, char **argv)
{
	static struct wifi_cmd_msg cmd; /* too large for the stack of the shell */

	memset(&cmd, 0, sizeof(cmd));
	cmd.type = WIFI_CMD_FORGET;

	int err = zbus_chan_pub(&wifi_cmd_chan, &cmd, K_MSEC(100));

	if (err) {
		shell_error(sh, "Send failed (%d)", err);
	}
	return err;
}

/* Tab completion for actions and faces. */
static void action_get(size_t idx, struct shell_static_entry *entry)
{
	/* none, stop and servo have their own commands */
	idx += MOTION_SERVO + 1;
	entry->syntax = idx < MOTION_ACTION_COUNT ? motion_action_name(idx) : NULL;
	entry->handler = NULL;
	entry->help = NULL;
	entry->subcmd = NULL;
}
SHELL_DYNAMIC_CMD_CREATE(action_names, action_get);

static void face_get(size_t idx, struct shell_static_entry *entry)
{
	entry->syntax = idx < FACE_COUNT ? face_name(idx) : NULL;
	entry->handler = NULL;
	entry->help = NULL;
	entry->subcmd = NULL;
}
SHELL_DYNAMIC_CMD_CREATE(face_names, face_get);

SHELL_STATIC_SUBCMD_SET_CREATE(
	wifi_cmds,
	SHELL_CMD_ARG(forget, NULL, "Do not join the stored network after a restart",
		      cmd_wifi_forget, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_STATIC_SUBCMD_SET_CREATE(
	sesame_cmds,
	SHELL_CMD_ARG(do, &action_names, "Run an action: do <action>", cmd_do, 2, 0),
	SHELL_CMD_ARG(stop, NULL, "Stop the running movement", cmd_stop, 1, 0),
	SHELL_CMD_ARG(face, &face_names, "Show a face: face <name>", cmd_face, 2, 0),
	SHELL_CMD_ARG(servo, NULL, "Set a servo: servo <0-7|all> <degrees>", cmd_servo, 3, 0),
	SHELL_CMD_ARG(set, NULL, "Change a setting: set <name> [index] <value>", cmd_set, 3, 1),
	SHELL_CMD(wifi, &wifi_cmds, "Network: wifi forget", NULL),
	SHELL_CMD_ARG(status, NULL, "Show the state", cmd_status, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(sesame, &sesame_cmds, "Sesame robot", NULL);

/* ---- Serial commands of the Arduino original --------------------------
 *
 *   run walk | run rest | run stand
 *   rn wf wb tl tr rs st wv dn sw pt pu bw ct fk wm sk sg dd cb
 *   face <name>, fc <name>
 *   <0-7> <degrees>, all <degrees>
 *   subtrim, subtrim <0-7> <degrees>, subtrim reset, subtrim save   (or: st)
 *
 * Differences: the walking movements run until "sesame stop" instead of
 * blocking the console, and values out of range are rejected.
 */
#ifdef CONFIG_SESAME_SHELL_LEGACY

static const struct {
	const char *code;
	enum motion_action action;
} rn_codes[] = {
	{"wf", MOTION_FORWARD}, {"wb", MOTION_BACKWARD}, {"tl", MOTION_LEFT},
	{"tr", MOTION_RIGHT},   {"rs", MOTION_REST},     {"st", MOTION_STAND},
	{"wv", MOTION_WAVE},    {"dn", MOTION_DANCE},    {"sw", MOTION_SWIM},
	{"pt", MOTION_POINT},   {"pu", MOTION_PUSHUP},   {"bw", MOTION_BOW},
	{"ct", MOTION_CUTE},    {"fk", MOTION_FREAKY},   {"wm", MOTION_WORM},
	{"sk", MOTION_SHAKE},   {"sg", MOTION_SHRUG},    {"dd", MOTION_DEAD},
	{"cb", MOTION_CRAB},
};

static int cmd_rn(const struct shell *sh, size_t argc, char **argv)
{
	for (size_t i = 0; i < ARRAY_SIZE(rn_codes); i++) {
		if (strcmp(argv[1], rn_codes[i].code) == 0) {
			struct input_msg in = {.type = INPUT_MOTION,
					       .action = rn_codes[i].action};

			return publish(sh, &in);
		}
	}
	shell_error(sh, "Unknown code: %s", argv[1]);
	return -EINVAL;
}

static int cmd_run(const struct shell *sh, size_t argc, char **argv)
{
	struct input_msg in = {.type = INPUT_MOTION};

	if (strcmp(argv[1], "walk") == 0) {
		in.action = MOTION_FORWARD;
	} else if (strcmp(argv[1], "rest") == 0) {
		in.action = MOTION_REST;
	} else if (strcmp(argv[1], "stand") == 0) {
		in.action = MOTION_STAND;
	} else {
		shell_error(sh, "Usage: run walk | rest | stand");
		return -EINVAL;
	}
	return publish(sh, &in);
}

static int cmd_legacy_face(const struct shell *sh, size_t argc, char **argv)
{
	int err = cmd_face(sh, argc, argv);

	if (err == 0) {
		shell_print(sh, "Face set to %s", argv[1]);
	}
	return err;
}

/* "<0-7> <degrees>": the command name is the servo number. */
static int cmd_motor(const struct shell *sh, size_t argc, char **argv)
{
	long angle;

	if (parse_int(sh, argv[1], &angle) != 0) {
		return -EINVAL;
	}

	struct input_msg in = {.type = INPUT_SERVO,
			       .servo = {.id = argv[0][0] - '0', .angle = angle}};
	int err = publish(sh, &in);

	if (err == 0) {
		shell_print(sh, "Servo %s set to %ld", argv[0], angle);
	}
	return err;
}

static int cmd_all(const struct shell *sh, size_t argc, char **argv)
{
	long angle;

	if (parse_int(sh, argv[1], &angle) != 0) {
		return -EINVAL;
	}

	struct input_msg in = {.type = INPUT_SERVO, .servo = {.id = SERVO_ALL, .angle = angle}};
	int err = publish(sh, &in);

	if (err == 0) {
		shell_print(sh, "All servos set to %ld", angle);
	}
	return err;
}

static int set_subtrim(const struct shell *sh, long motor, long value)
{
	struct input_msg in = {.type = INPUT_SETTING,
			       .setting = {.id = SETTING_SUBTRIM, .index = motor, .value = value}};

	return publish(sh, &in);
}

static int cmd_subtrim(const struct shell *sh, size_t argc, char **argv)
{
	struct settings_msg s;
	long motor;
	long value;

	zbus_chan_read(&settings_chan, &s, K_MSEC(100));

	if (argc == 1) {
		shell_print(sh, "Subtrim values:");
		for (int i = 0; i < SERVO_COUNT; i++) {
			shell_print(sh, "Motor %d: %+d", i, s.subtrim[i]);
		}
		return 0;
	}
	if (strcmp(argv[1], "save") == 0) {
		/* The original prints this line to be pasted into its source
		 * code. Here the values are not stored either: note them and
		 * set them again after a restart.
		 */
		shell_print(sh, "int8_t servoSubtrim[8] = {%d, %d, %d, %d, %d, %d, %d, %d};",
			    s.subtrim[0], s.subtrim[1], s.subtrim[2], s.subtrim[3], s.subtrim[4],
			    s.subtrim[5], s.subtrim[6], s.subtrim[7]);
		return 0;
	}
	if (strcmp(argv[1], "reset") == 0) {
		for (int i = 0; i < SERVO_COUNT; i++) {
			if (set_subtrim(sh, i, 0) != 0) {
				return -EIO;
			}
		}
		shell_print(sh, "All subtrim values reset to 0");
		return 0;
	}
	if (argc != 3 || parse_int(sh, argv[1], &motor) != 0 ||
	    parse_int(sh, argv[2], &value) != 0) {
		shell_error(sh, "Usage: subtrim [<0-7> <degrees> | reset | save]");
		return -EINVAL;
	}
	if (motor < 0 || motor >= SERVO_COUNT) {
		shell_error(sh, "Invalid motor number (0-7)");
		return -EINVAL;
	}
	if (value < -SETTINGS_SUBTRIM_MAX || value > SETTINGS_SUBTRIM_MAX) {
		shell_error(sh, "Subtrim value must be between -90 and +90");
		return -EINVAL;
	}
	if (set_subtrim(sh, motor, value) != 0) {
		return -EIO;
	}
	shell_print(sh, "Motor %ld subtrim set to %+ld", motor, value);
	return 0;
}

SHELL_CMD_ARG_REGISTER(rn, NULL, "Run a movement by its code: rn wf|wb|tl|tr|rs|st|wv|...",
		       cmd_rn, 2, 0);
SHELL_CMD_ARG_REGISTER(run, NULL, "run walk | rest | stand", cmd_run, 2, 0);
SHELL_CMD_ARG_REGISTER(face, &face_names, "Show a face: face <name>", cmd_legacy_face, 2, 0);
SHELL_CMD_ARG_REGISTER(fc, &face_names, "Show a face: fc <name>", cmd_legacy_face, 2, 0);
SHELL_CMD_ARG_REGISTER(all, NULL, "Set all servos: all <degrees>", cmd_all, 2, 0);
SHELL_CMD_ARG_REGISTER(subtrim, NULL, "subtrim [<0-7> <degrees> | reset | save]", cmd_subtrim,
		       1, 2);
SHELL_CMD_ARG_REGISTER(st, NULL, "Short for subtrim", cmd_subtrim, 1, 2);

SHELL_CMD_ARG_REGISTER(0, NULL, "Set servo 0 (R1): 0 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(1, NULL, "Set servo 1 (R2): 1 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(2, NULL, "Set servo 2 (L1): 2 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(3, NULL, "Set servo 3 (L2): 3 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(4, NULL, "Set servo 4 (R4): 4 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(5, NULL, "Set servo 5 (R3): 5 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(6, NULL, "Set servo 6 (L3): 6 <degrees>", cmd_motor, 2, 0);
SHELL_CMD_ARG_REGISTER(7, NULL, "Set servo 7 (L4): 7 <degrees>", cmd_motor, 2, 0);

#endif /* CONFIG_SESAME_SHELL_LEGACY */
