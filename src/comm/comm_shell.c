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
 *   sesame status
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
	} else if (strcmp(argv[1], "subtrim") == 0 && argc == 4) {
		long index;

		if (parse_int(sh, argv[2], &index) != 0) {
			return -EINVAL;
		}
		in.setting.id = SETTING_SUBTRIM;
		in.setting.index = index;
	} else {
		shell_error(sh, "Usage: set frame_delay <ms> | motor_delay <ms> | "
				"subtrim <0-7> <degrees>");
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
	struct settings_msg s;

	/* Read the state directly from the channels – no module has to be asked. */
	zbus_chan_read(&motion_state_chan, &state, K_MSEC(100));
	zbus_chan_read(&settings_chan, &s, K_MSEC(100));

	shell_print(sh, "motion:      %s", motion_action_name(state.action));
	shell_print(sh, "frame_delay: %u ms", s.frame_delay_ms);
	shell_print(sh, "motor_delay: %u ms", s.motor_delay_ms);
	shell_print(sh, "subtrim:     %d %d %d %d %d %d %d %d", s.subtrim[0], s.subtrim[1],
		    s.subtrim[2], s.subtrim[3], s.subtrim[4], s.subtrim[5], s.subtrim[6],
		    s.subtrim[7]);
	return 0;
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
	sesame_cmds,
	SHELL_CMD_ARG(do, &action_names, "Run an action: do <action>", cmd_do, 2, 0),
	SHELL_CMD_ARG(stop, NULL, "Stop the running movement", cmd_stop, 1, 0),
	SHELL_CMD_ARG(face, &face_names, "Show a face: face <name>", cmd_face, 2, 0),
	SHELL_CMD_ARG(servo, NULL, "Set a servo: servo <0-7|all> <degrees>", cmd_servo, 3, 0),
	SHELL_CMD_ARG(set, NULL, "Change a setting: set <name> [index] <value>", cmd_set, 3, 1),
	SHELL_CMD_ARG(status, NULL, "Show the state", cmd_status, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(sesame, &sesame_cmds, "Sesame robot", NULL);
