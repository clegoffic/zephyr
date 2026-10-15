/*
 * Copyright The Zephyr Project Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>
#include <zephyr/drivers/firmware/scmi/pinctrl.h>
#include <zephyr/drivers/firmware/scmi/protocol.h>
#include <zephyr/shell/shell.h>

#define SCMI_PROTOCOL_DECLARE(id) extern struct scmi_protocol SCMI_PROTOCOL_NAME(id);

#define PINCTRL_SHELL_MAX_CONFIGS 32U

SCMI_PROTOCOL_DECLARE(SCMI_PROTOCOL_PINCTRL);
static struct scmi_protocol *_proto = &SCMI_PROTOCOL_NAME(SCMI_PROTOCOL_PINCTRL);

/* SCMI 4.0, Table 27 */
static const char *const config_names[] = {
	"default",
	"bias-bus-hold",
	"bias-disable",
	"bias-high-impedance",
	"bias-pull-up",
	"bias-pull-default",
	"bias-pull-down",
	"drive-open-drain",
	"drive-open-source",
	"drive-push-pull",
	"drive-strength",
	"input-debounce",
	"input-mode",
	"pull-mode",
	"input-value",
	"input-schmitt",
	"low-power-mode",
	"output-mode",
	"output-value",
	"power-source",
	"slew-rate",
};

static const char *config_name(uint32_t type)
{
	if (type < ARRAY_SIZE(config_names)) {
		return config_names[type];
	}

	return (type >= SCMI_PINCTRL_VENDOR_START) ? "oem" : "reserved";
}

static int cmd_pinctrl_version(const struct shell *sh, size_t argc, char **argv)
{
	uint32_t version;
	int ret;

	ret = scmi_protocol_get_version(_proto, &version);
	if (ret != 0) {
		shell_error(sh, "failed to query protocol version: %d", ret);
		return ret;
	}

	shell_print(sh, "Pin control protocol version: 0x%x", version);

	return 0;
}

static int cmd_pinctrl_attrs(const struct shell *sh, size_t argc, char **argv)
{
	struct scmi_pinctrl_protocol_attributes attributes;
	int ret;

	ret = scmi_pinctrl_protocol_attributes(&attributes);
	if (ret != 0) {
		shell_error(sh, "failed to query protocol attributes: %d", ret);
		return ret;
	}

	shell_print(sh, "pins: %u, groups: %u, functions: %u", attributes.num_pins,
		    attributes.num_groups, attributes.num_functions);

	return 0;
}

static int cmd_pinctrl_get(const struct shell *sh, size_t argc, char **argv)
{
	struct scmi_pinctrl_config_pair configs[PINCTRL_SHELL_MAX_CONFIGS];
	uint32_t num_configs = ARRAY_SIZE(configs);
	uint32_t selector = SCMI_PINCTRL_SELECTOR_PIN;
	uint32_t function, id;
	char *endptr;
	int ret;

	id = strtoul(argv[1], &endptr, 0);
	if (*endptr != '\0') {
		shell_error(sh, "invalid id: %s", argv[1]);
		return -EINVAL;
	}

	if (argc > 2) {
		if (strcmp(argv[2], "group") == 0) {
			selector = SCMI_PINCTRL_SELECTOR_GROUP;
		} else if (strcmp(argv[2], "pin") != 0) {
			shell_error(sh, "invalid selector: %s", argv[2]);
			return -EINVAL;
		}
	}

	ret = scmi_pinctrl_settings_get(selector, id, &function, configs, &num_configs);
	if (ret != 0) {
		shell_error(sh, "failed to get settings: %d", ret);
		return ret;
	}

	if (function == SCMI_PINCTRL_NO_FUNCTION) {
		shell_print(sh, "function: none");
	} else {
		shell_print(sh, "function: %u", function);
	}

	for (uint32_t i = 0; i < num_configs; i++) {
		shell_print(sh, "%s (%u): %u", config_name(configs[i].type), configs[i].type,
			    configs[i].value);
	}

	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(pinctrl_cmds,
	SHELL_CMD(version, NULL,
		  SHELL_HELP("get protocol version", ""),
		  cmd_pinctrl_version),
	SHELL_CMD(attrs, NULL,
		  SHELL_HELP("get the number of pins, groups and functions", ""),
		  cmd_pinctrl_attrs),
	SHELL_CMD_ARG(get, NULL,
		      SHELL_HELP("get the function and configurations of a pin or group",
				 "<id> [pin|group]"),
		      cmd_pinctrl_get, 2, 1),
	SHELL_SUBCMD_SET_END
);

SHELL_SUBCMD_ADD((scmi), pinctrl, &pinctrl_cmds, "Pin control protocol commands", NULL, 0, 0);
